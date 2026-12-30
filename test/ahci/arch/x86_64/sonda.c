/*
 * AHCI probe (Spec SB, 4.3 to 4.5; D-354): a standalone root task, without
 * servers, that records on COM2 whether an AHCI controller can be used from
 * seL4, and at what cost. It is not a driver. Its steps are those of the spec:
 *
 *   1. Find: the controller, its BAR5, its interrupt and its capabilities.
 *   2. Prepare: handoff from the BIOS, every port idle, the port with a disk
 *      started, and IDENTIFY DEVICE twice.
 *   3. Transfer: reads, writes and FLUSH CACHE EXT of four sizes, by polling.
 *   4. Interrupt: the same with one MSI message.
 *   5. Processor: what a thread of lower priority can count while this one
 *      reads and writes 65 536 bytes again and again.
 *   6. Copy: between the DMA buffer and normal memory.
 *   7. Error: a read past the end, its record, the recovery and a good read.
 *   8. Stop and reset: late writes after stopping the port or resetting the
 *      controller with a large read in progress.
 *   9. Close: port, MSI and bus master off.
 *
 * Safety (Spec SB, 4.4): there is no IOMMU, so a wrong address could overwrite
 * any memory. All the memory given to the device is one contiguous pool of
 * this task, with a guard frame on each side. issue() is the only function that
 * starts a command, and only after check(), which calls dma_check() and refuses
 * a write outside the range of write_allowed().
 *
 * Attribution of the interrupt (D-326): before every command nothing may be
 * pending; with the interrupt enabled in the port, the notification must arrive
 * with its badge; the cause is read and cleared, and the handler acknowledged;
 * with it disabled (negative control, every command by polling) no
 * notification may arrive. The counters are in «AHCI irq resumen».
 *
 * Every line starts with «AHCI ». Times are of the time stamp counter, in ns.
 * The pages of every value are in docs/fuentes.md, «AHCI probe».
 */

#include <sel4/sel4.h>
#include <sel4runtime.h>
#include <stdint.h>

#include "ahci.h"
#include "kal42_boot.h"
#include "sel4arch.h"

#define DEPTH seL4_WordBits

/* Virtual addresses of the probe, above the root task. */
#define REGS_VADDR 0x10100000ul
#define POOL_VADDR 0x10200000ul

/* PCI configuration by ports. */
#define PCI_ADDRESS 0xCF8u
#define PCI_DATA 0xCFCu
#define PCI_ENABLE (1u << 31)
#define PCI_ID 0x00u
#define PCI_COMMAND 0x04u /* status in 31:16 */
#define PCI_CLASS 0x08u   /* class code in 31:8 */
#define PCI_HEADER 0x0Cu  /* header type in 23:16 */
#define PCI_BAR5 0x24u
#define PCI_CAP_PTR 0x34u
#define PCI_INTERRUPT 0x3Cu
#define COMMAND_MEMORY (1u << 1)
#define COMMAND_MASTER (1u << 2)
#define COMMAND_NO_INTX (1u << 10)
#define STATUS_CAP_LIST (1u << 20)
#define CLASS_AHCI 0x010601u
#define CAP_ID_MSI 0x05u
#define MSI_ENABLE (1u << 16)          /* message control is in 31:16 */
#define MSI_ENABLED_MESSAGES (7u << 20)
#define MSI_WIDE (1u << 23)
#define MSI_ADDRESS 0xFEE00000u        /* destination in 19:12 */

/* seL4 numbers the interrupts of the user from 0; number n is the vector
 * n + 30h of the processor (docs/fuentes.md). */
#define MSI_IRQ 16u
#define MSI_VECTOR (MSI_IRQ + 0x30u)
#define MSI_BADGE 0xA5u

/* ------------------------------------------------------------------ */
/* Output */

static void puts_(const char *s)
{
    kal42_puts(s);
}

static void field_hex(const char *name, uint64_t v)
{
    puts_(" ");
    puts_(name);
    puts_("=");
    kal42_put_hex(v);
}

static void field_dec(const char *name, uint64_t v)
{
    puts_(" ");
    puts_(name);
    puts_("=");
    kal42_put_dec(v);
}

static void hex4(uint16_t v)
{
    static const char d[] = "0123456789abcdef";
    int i;

    for (i = 12; i >= 0; i -= 4)
        seL4_DebugPutChar(d[(v >> i) & 0xF]);
}

/* Bus master off if the controller has it on, whatever the state of the port. */
static void master_off(void);

static void stop(const char *reason) __attribute__((noreturn));
static void stop(const char *reason)
{
    master_off();
    puts_("AHCI detenida motivo=");
    puts_(reason);
    puts_("\n");
    for (;;)
        seL4_TCB_Suspend(seL4_CapInitThreadTCB);
}

/* ------------------------------------------------------------------ */
/* Time, only for the limits of the waits */

static seL4_BootInfo *bi;
static uint32_t tsc_mhz;

static uint64_t tsc(void)
{
    uint32_t lo, hi;

    __asm__ volatile("lfence\n\trdtsc" : "=a"(lo), "=d"(hi) : : "memory");
    return ((uint64_t)hi << 32) | lo;
}

static void tsc_init(void)
{
    const uint8_t *p = (const uint8_t *)bi + (1ul << seL4_PageBits);
    seL4_Word off = 0;

    while (off + sizeof(seL4_BootInfoHeader) <= bi->extraLen) {
        const seL4_BootInfoHeader *h = (const seL4_BootInfoHeader *)(p + off);

        if (h->len < sizeof *h || off + h->len > bi->extraLen)
            break;
        if (h->id == SEL4_BOOTINFO_HEADER_X86_TSC_FREQ && h->len >= sizeof *h + sizeof(uint32_t))
            tsc_mhz = *(const uint32_t *)(h + 1);
        off += h->len;
    }
    if (tsc_mhz == 0)
        stop("sin frecuencia del TSC: no hay limite para las esperas");
}

static uint64_t ns(uint64_t cycles)
{
    return cycles * 1000u / tsc_mhz;
}

static uint64_t deadline(uint32_t ms)
{
    return tsc() + (uint64_t)tsc_mhz * 1000u * ms;
}

static void sleep_ms(uint32_t ms)
{
    uint64_t end = deadline(ms);

    while (tsc() < end)
        ;
}

/* ------------------------------------------------------------------ */
/* Objects and mappings */

static seL4_CPtr free_slot;

static seL4_CPtr new_slots(seL4_Word n)
{
    seL4_CPtr s = free_slot;

    if (n > bi->empty.end - free_slot)
        stop("sin ranuras libres");
    free_slot += n;
    return s;
}

static seL4_CPtr ram_ut;

static void ram_init(void)
{
    seL4_Word i, n = bi->untyped.end - bi->untyped.start;
    uint8_t best = 0;

    for (i = 0; i < n; i++) {
        const seL4_UntypedDesc *d = &bi->untypedList[i];

        if (!d->isDevice && d->sizeBits >= 16 && d->sizeBits > best) {
            best = d->sizeBits;
            ram_ut = bi->untyped.start + i;
        }
    }
    if (best == 0)
        stop("sin untyped de RAM");
}

/* n consecutive objects: seL4 places them one after another in the Untyped. */
static seL4_CPtr ram_objects(seL4_Word type, seL4_Word n)
{
    seL4_CPtr s = new_slots(n);

    if (seL4_Untyped_Retype(ram_ut, type, 0, seL4_CapInitThreadCNode, 0, 0, s, n) != seL4_NoError)
        stop("retype de RAM");
    return s;
}

static void map(seL4_CPtr frame, seL4_Word vaddr, int device)
{
    for (;;) {
        seL4_Word type;
        seL4_Error err = device ? sel4arch_page_map_device(frame, seL4_CapInitThreadVSpace, vaddr, seL4_ReadWrite)
                                : sel4arch_page_map(frame, seL4_CapInitThreadVSpace, vaddr, seL4_ReadWrite);

        if (err == seL4_NoError)
            return;
        if (err != seL4_FailedLookup)
            stop("mapeo");
        sel4arch_table_for_lookup(&type);
        if (sel4arch_table_map(type, ram_objects(type, 1), seL4_CapInitThreadVSpace, vaddr) != seL4_NoError)
            stop("mapeo de una tabla");
    }
}

/* The 4 KB frame at paddr of a device Untyped, or 0 if none covers it. What
 * is before the frame in the Untyped is skipped with the largest aligned
 * Untyped objects that fit. Called once, so the Untyped starts empty. */
static seL4_CPtr device_frame(uint64_t paddr)
{
    seL4_Word i, n = bi->untyped.end - bi->untyped.start;

    for (i = 0; i < n; i++) {
        const seL4_UntypedDesc *d = &bi->untypedList[i];
        seL4_CPtr ut = bi->untyped.start + i, s;
        uint64_t off, at = 0;
        seL4_Error err;

        if (paddr < d->paddr || paddr - d->paddr >= (1ull << d->sizeBits))
            continue;
        puts_("AHCI untyped");
        field_hex("paddr", d->paddr);
        field_dec("bits", d->sizeBits);
        field_dec("dispositivo", d->isDevice);
        puts_("\n");
        if (!d->isDevice || d->sizeBits < seL4_PageBits)
            return 0;
        off = paddr - d->paddr;
        while (at < off) {
            seL4_Word bits = seL4_PageBits;

            while (at % (2ull << bits) == 0 && at + (2ull << bits) <= off)
                bits++;
            s = new_slots(1);
            err = seL4_Untyped_Retype(ut, seL4_UntypedObject, bits, seL4_CapInitThreadCNode, 0, 0, s, 1);
            if (err != seL4_NoError)
                stop("retype del untyped del dispositivo");
            at += 1ull << bits;
        }
        s = new_slots(1);
        err = seL4_Untyped_Retype(ut, sel4arch_frame_type(), 0, seL4_CapInitThreadCNode, 0, 0, s, 1);
        if (err != seL4_NoError)
            stop("retype del marco del dispositivo");
        return s;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* PCI configuration */

static seL4_CPtr pci_io;

struct pci_fn {
    uint8_t bus, dev, fn;
};

static uint32_t pci_address(struct pci_fn f, uint8_t reg)
{
    return PCI_ENABLE | (uint32_t)f.bus << 16 | (uint32_t)f.dev << 11 | (uint32_t)f.fn << 8 | (reg & 0xFCu);
}

static uint32_t pci_read(struct pci_fn f, uint8_t reg)
{
    seL4_X86_IOPort_In32_t r;

    if (seL4_X86_IOPort_Out32(pci_io, PCI_ADDRESS, pci_address(f, reg)) != seL4_NoError)
        stop("puerto de PCI");
    r = seL4_X86_IOPort_In32(pci_io, PCI_DATA);
    if (r.error != seL4_NoError)
        stop("puerto de PCI");
    return r.result;
}

static void pci_write(struct pci_fn f, uint8_t reg, uint32_t v)
{
    if (seL4_X86_IOPort_Out32(pci_io, PCI_ADDRESS, pci_address(f, reg)) != seL4_NoError ||
        seL4_X86_IOPort_Out32(pci_io, PCI_DATA, v) != seL4_NoError)
        stop("puerto de PCI");
}

/* Writes the command register. The status register shares the dword, and its
 * bits are cleared by writing 1: it is written as 0, so nothing is cleared. */
static void pci_command(struct pci_fn f, uint32_t set, uint32_t clear)
{
    uint32_t v = pci_read(f, PCI_COMMAND) & 0xFFFFu;

    pci_write(f, PCI_COMMAND, (v | set) & ~clear);
}

static struct pci_fn master;
static int master_is_on;

static void master_on(struct pci_fn f)
{
    master = f;
    master_is_on = 1;
    pci_command(f, COMMAND_MASTER, 0);
}

static void master_off(void)
{
    if (!master_is_on)
        return;
    master_is_on = 0; /* first: pci_command() calls stop() if a port fails */
    pci_command(master, 0, COMMAND_MASTER);
}

/* Prints every function of the bus and leaves in *ahci the first controller.
 * Returns how many AHCI controllers there are. */
static unsigned pci_scan(struct pci_fn *ahci)
{
    unsigned bus, dev, fn, functions = 0, found = 0;

    for (bus = 0; bus < 256; bus++) {
        for (dev = 0; dev < 32; dev++) {
            for (fn = 0; fn < 8; fn++) {
                struct pci_fn f = {(uint8_t)bus, (uint8_t)dev, (uint8_t)fn};
                uint32_t id = pci_read(f, PCI_ID), class;

                if ((id & 0xFFFFu) == 0xFFFFu) {
                    if (fn == 0)
                        break;
                    continue;
                }
                class = pci_read(f, PCI_CLASS) >> 8;
                functions++;
                puts_("AHCI pci");
                field_dec("bus", bus);
                field_dec("dispositivo", dev);
                field_dec("funcion", fn);
                field_hex("id", id);
                field_hex("clase", class);
                puts_("\n");
                if (class == CLASS_AHCI && found++ == 0)
                    *ahci = f;
                if (fn == 0 && !(pci_read(f, PCI_HEADER) & (0x80u << 16)))
                    break;
            }
        }
    }
    puts_("AHCI pci resumen");
    field_dec("funciones", functions);
    field_dec("controladores", found);
    puts_("\n");
    return found;
}

static unsigned msi_cap; /* offset of the MSI capability, or 0 */

static void pci_capabilities(struct pci_fn f)
{
    unsigned ptr, left = 48, msi = 0; /* at most 48 capabilities of 4 bytes above 40h */

    ptr = pci_read(f, PCI_COMMAND) & STATUS_CAP_LIST ? pci_read(f, PCI_CAP_PTR) & 0xFCu : 0;
    while (ptr >= 0x40 && left-- > 0) {
        uint32_t v = pci_read(f, (uint8_t)ptr);

        puts_("AHCI capacidad");
        field_hex("en", ptr);
        field_hex("id", v & 0xFFu);
        if ((v & 0xFFu) == CAP_ID_MSI) {
            uint32_t c = v >> 16;

            msi = 1;
            msi_cap = ptr;
            field_dec("msi_activa", c & 1u);
            field_dec("mensajes", 1u << ((c >> 1) & 7u));
            field_dec("direccion_64", (c >> 7) & 1u);
        }
        puts_("\n");
        ptr = (v >> 8) & 0xFCu;
    }
    puts_("AHCI msi");
    field_dec("presente", msi);
    puts_("\n");
}

/* ------------------------------------------------------------------ */
/* The pool: guard, list and received FIS, command table, data, guard */

#define FRAME 0x1000ul
#define DATA_BYTES 0x10000ul
#define PIECE 0x1000u        /* bytes of each descriptor */
#define PRDS_ROOM 128u       /* the large read of step 8 */
#define TABLE_FRAMES 1ul
#define OFF_CONTROL (1u * FRAME)
#define OFF_FIS (OFF_CONTROL + LIST_SIZE)
#define OFF_TABLE (2u * FRAME)
#define OFF_DATA (OFF_TABLE + TABLE_FRAMES * FRAME)
#define OFF_GUARD2 (OFF_DATA + DATA_BYTES)
#define POOL_FRAMES (OFF_GUARD2 / FRAME + 1u)
#define GUARD_BYTE 0xC3u
#define DATA_BYTE 0xA5u

_Static_assert(TABLE_PRDT + PRDS_ROOM * sizeof(struct ahci_prd) <= TABLE_FRAMES * FRAME, "command table");

static volatile uint8_t *const pool_v = (volatile uint8_t *)POOL_VADDR;
static uint64_t pool_p;
static struct dma_pool pool;

static void fill(unsigned long off, unsigned long n, uint8_t v)
{
    while (n-- > 0)
        pool_v[off++] = v;
}

static unsigned different(unsigned long off, unsigned long n, uint8_t v)
{
    unsigned d = 0;

    while (n-- > 0)
        d += pool_v[off++] != v;
    return d;
}

static void pool_init(void)
{
    seL4_CPtr frames = ram_objects(sel4arch_frame_type(), POOL_FRAMES);
    unsigned i;

    for (i = 0; i < POOL_FRAMES; i++) {
        seL4_X86_Page_GetAddress_t a = seL4_X86_Page_GetAddress(frames + i);

        if (a.error != seL4_NoError)
            stop("direccion fisica de un marco");
        if (i == 0)
            pool_p = a.paddr;
        else if (a.paddr != pool_p + i * FRAME)
            stop("el pool no es contiguo");
        map(frames + i, POOL_VADDR + i * FRAME, 0);
    }
    pool.control = pool_p + OFF_CONTROL;
    pool.control_size = OFF_DATA - OFF_CONTROL;
    pool.data = pool_p + OFF_DATA;
    pool.data_size = OFF_GUARD2 - OFF_DATA;
    fill(0, FRAME, GUARD_BYTE);
    fill(OFF_CONTROL, OFF_DATA - OFF_CONTROL, 0);
    fill(OFF_DATA, DATA_BYTES, DATA_BYTE);
    fill(OFF_GUARD2, FRAME, GUARD_BYTE);
    puts_("AHCI pool");
    field_hex("paddr", pool_p);
    field_dec("marcos", POOL_FRAMES);
    field_dec("contiguo", 1);
    puts_("\n");
}

static void guards(const char *step)
{
    unsigned d = different(0, FRAME, GUARD_BYTE) + different(OFF_GUARD2, FRAME, GUARD_BYTE);

    puts_("AHCI guardas paso=");
    puts_(step);
    field_dec("bytes_distintos", d);
    puts_("\n");
    if (d != 0)
        stop("una guarda cambio");
}

/* ------------------------------------------------------------------ */
/* Registers of the controller */

static uint32_t rd(uint32_t reg)
{
    return *(volatile uint32_t *)(REGS_VADDR + reg);
}

static void wr(uint32_t reg, uint32_t v)
{
    *(volatile uint32_t *)(REGS_VADDR + reg) = v;
}

/* Waits until the bits of mask in reg are equal to value. 0, or -1. */
static int wait_reg(uint32_t reg, uint32_t mask, uint32_t value, uint32_t ms)
{
    uint64_t end = deadline(ms);

    for (;;) {
        if ((rd(reg) & mask) == value)
            return 0;
        if (tsc() > end)
            return (rd(reg) & mask) == value ? 0 : -1;
    }
}

static uint32_t px(unsigned port, uint32_t reg)
{
    return HBA_PORT(port) + reg;
}

static void print_port(const char *when, unsigned n)
{
    puts_("AHCI puerto ");
    puts_(when);
    field_dec("n", n);
    field_hex("cmd", rd(px(n, PX_CMD)));
    field_hex("tfd", rd(px(n, PX_TFD)));
    field_hex("sig", rd(px(n, PX_SIG)));
    field_hex("ssts", rd(px(n, PX_SSTS)));
    field_hex("serr", rd(px(n, PX_SERR)));
    field_hex("is", rd(px(n, PX_IS)));
    field_hex("ci", rd(px(n, PX_CI)));
    puts_("\n");
}

static void find(struct pci_fn *f)
{
    uint32_t bar, irq;
    seL4_CPtr frame;

    if (pci_scan(f) == 0)
        stop("sin controlador AHCI");
    bar = pci_read(*f, PCI_BAR5);
    irq = pci_read(*f, PCI_INTERRUPT);
    puts_("AHCI controlador");
    field_dec("bus", f->bus);
    field_dec("dispositivo", f->dev);
    field_dec("funcion", f->fn);
    field_hex("comando", pci_read(*f, PCI_COMMAND) & 0xFFFFu);
    field_hex("bar5", bar);
    field_dec("linea", irq & 0xFFu);
    field_dec("pin", (irq >> 8) & 0xFFu);
    puts_("\n");
    pci_capabilities(*f);
    if ((bar & 7u) != 0 || (bar & ~0xFFFu) == 0 || (bar & 0xFF0u) != 0)
        stop("BAR5 no es memoria de 32 bits alineada a 4 KB");
    frame = device_frame(bar & ~0xFFFu);
    puts_("AHCI bar5");
    field_dec("cubierto", frame != 0);
    puts_("\n");
    if (frame == 0)
        stop("ningun untyped de dispositivo cubre BAR5");
    map(frame, REGS_VADDR, 1);
    /* Access to the registers, and no interrupt by the line. */
    pci_command(*f, COMMAND_MEMORY | COMMAND_NO_INTX, 0);
}

static void print_global(uint32_t cap, uint32_t pi)
{
    puts_("AHCI global");
    field_hex("cap", cap);
    field_hex("cap2", rd(HBA_CAP2));
    field_hex("ghc", rd(HBA_GHC));
    field_hex("pi", pi);
    field_hex("version", rd(HBA_VS));
    puts_("\n");
    puts_("AHCI capacidades");
    field_dec("ranuras", CAP_NCS(cap));
    field_dec("puertos", CAP_NP(cap));
    field_dec("direcciones_64", (cap & CAP_S64A) != 0);
    field_dec("ncq", (cap & CAP_NCQ) != 0);
    field_dec("solo_ahci", (cap & CAP_SAM) != 0);
    field_dec("arranque_escalonado", (cap & CAP_SSS) != 0);
    puts_("\n");
}

static void bios_handoff(void)
{
    uint32_t v;

    if (!(rd(HBA_CAP2) & CAP2_BOH)) {
        puts_("AHCI traspaso aplica=0\n");
        return;
    }
    v = rd(HBA_BOHC);
    puts_("AHCI traspaso aplica=1");
    field_hex("bohc_antes", v);
    wr(HBA_BOHC, v | BOHC_OOS);
    if (wait_reg(HBA_BOHC, BOHC_BOS, 0, 25) != 0 && (rd(HBA_BOHC) & BOHC_BB))
        (void)wait_reg(HBA_BOHC, BOHC_BOS | BOHC_BB, 0, 2000);
    field_hex("bohc_despues", rd(HBA_BOHC));
    puts_("\n");
}

/* Stops the two DMA engines of the port, in the order of 10.1.2 and 10.3:
 * first the one of the commands, and then the one of the received FISes. */
static int port_stop_commands(unsigned n)
{
    uint32_t reg = px(n, PX_CMD);

    wr(reg, rd(reg) & ~CMD_ST);
    return wait_reg(reg, CMD_CR, 0, 500);
}

static int port_stop_fis(unsigned n)
{
    uint32_t reg = px(n, PX_CMD);

    wr(reg, rd(reg) & ~CMD_FRE);
    return wait_reg(reg, CMD_FR, 0, 500);
}

static int port_stop(unsigned n)
{
    return port_stop_commands(n) != 0 ? -1 : port_stop_fis(n);
}

static unsigned port;         /* the port of the disk */
static uint64_t disk_sectors;
static int in_use;            /* slot 0 has a command that was not seen to end */

/* Starts the port of the disk, which is stopped, over the memory of the pool.
 * The addresses are read back once, here: nothing else writes them. */
static void port_start(void)
{
    uint32_t cmd = px(port, PX_CMD);
    uint64_t list = pool_p + OFF_CONTROL, area = pool_p + OFF_FIS;

    if (!pool.wide && area + FIS_AREA_SIZE - 1 > 0xFFFFFFFFull)
        stop("el pool esta sobre 4 GB y el controlador es de 32 bits");
    wr(px(port, PX_IE), 0);
    wr(px(port, PX_CLB), (uint32_t)list);
    wr(px(port, PX_FB), (uint32_t)area);
    if (pool.wide) {
        wr(px(port, PX_CLBU), (uint32_t)(list >> 32));
        wr(px(port, PX_FBU), (uint32_t)(area >> 32));
    }
    if (((uint64_t)(pool.wide ? rd(px(port, PX_CLBU)) : 0) << 32 | rd(px(port, PX_CLB))) != list ||
        ((uint64_t)(pool.wide ? rd(px(port, PX_FBU)) : 0) << 32 | rd(px(port, PX_FB))) != area)
        stop("el puerto no conserva las direcciones");
    wr(cmd, rd(cmd) | CMD_FRE);
    if (wait_reg(cmd, CMD_FR, CMD_FR, 500) != 0)
        stop("la recepcion de FIS no arranco");
    wr(px(port, PX_SERR), 0xFFFFFFFFu);
    wr(px(port, PX_IS), 0xFFFFFFFFu);
    wr(HBA_IS, 1u << port);
    if (wait_reg(px(port, PX_SSTS), 0xFu, DET_READY, 2000) != 0)
        stop("el puerto no recupero el enlace");
    if (wait_reg(px(port, PX_TFD), TFD_BSY | TFD_DRQ, 0, 2000) != 0)
        stop("el disco sigue ocupado");
    if (rd(cmd) & CMD_CR)
        stop("el puerto no esta listo para arrancar");
    wr(cmd, rd(cmd) | CMD_ST);
    if (wait_reg(cmd, CMD_CR, CMD_CR, 500) != 0)
        stop("la lista de comandos no arranco");
    if ((rd(px(port, PX_CI)) | rd(px(port, PX_SACT))) != 0)
        stop("el puerto arranco con ordenes pendientes");
    in_use = 0;
}

/* ------------------------------------------------------------------ */
/* The interrupt, and the end of a command */

static seL4_CPtr msi_irq, msi_ntfn;

static struct {
    uint64_t with, received, other_badge, early; /* interrupt enabled; early: no command had ended */
    uint64_t without, after;                     /* disabled: a notification arrived (must be 0) */
    uint64_t pending;                            /* before a command (must be 0) */
} irq;

static seL4_Word poll_irq(void)
{
    seL4_Word badge = 0;

    seL4_Poll(msi_ntfn, &badge);
    return badge;
}

/* The command built in slot 0: every address that the device will use, and the
 * range of a write. */
static int checked;

static void check(const struct ahci_request *q)
{
    const struct ahci_header *h = (const struct ahci_header *)(POOL_VADDR + OFF_CONTROL);
    const struct ahci_prd *prds = (const struct ahci_prd *)(POOL_VADDR + OFF_TABLE + TABLE_PRDT);

    if (dma_check(&pool, pool_p + OFF_CONTROL, pool_p + OFF_FIS, h, prds, PRDS_ROOM) != DMA_OK)
        stop("direccion de DMA fuera del pool: el comando no se emitio");
    if (((h->dw0 & HEADER_WRITE) != 0) != (q->command == ATA_WRITE_DMA_EXT) ||
        (q->command == ATA_WRITE_DMA_EXT && !write_allowed(q->lba, q->sectors)))
        stop("escritura fuera del rango de la sonda: el comando no se emitio");
    checked = 1;
}

/* It is the only function that writes PxCI: once for each check(). */
static void issue(void)
{
    if (in_use || !checked)
        stop("la ranura 0 esta ocupada, o su orden no se comprobo");
    in_use = 1;
    checked = 0;
    __asm__ volatile("mfence" : : : "memory");
    wr(px(port, PX_CI), 1u);
}

static void start(const struct ahci_request *q)
{
    check(q);
    issue();
}

static void build(const struct ahci_request *q)
{
    if (ahci_build(q, (struct ahci_header *)(POOL_VADDR + OFF_CONTROL), (uint32_t *)(POOL_VADDR + OFF_TABLE),
                   (struct ahci_prd *)(POOL_VADDR + OFF_TABLE + TABLE_PRDT), PRDS_ROOM, pool_p + OFF_TABLE) != 0)
        stop("orden no valida");
}

/* The parts of the last command, in cycles, and what the counter counted while
 * the probe waited (step 5). */
static volatile uint64_t count;
static uint64_t woke;
static struct {
    uint64_t build, issue, wait, clear, counted;
} last;

/* Waits until the command ends or fails, and clears its cause: PxIS first and
 * IS second. Returns PxIS, or 0 if there was no answer. */
static uint32_t finish(int by_irq)
{
    uint64_t end = deadline(10000);
    uint32_t is;

    for (;;) {
        if (by_irq) {
            seL4_Word badge = 0;

            seL4_Wait(msi_ntfn, &badge);
            woke = tsc();
            if (badge == MSI_BADGE)
                irq.received++;
            else
                irq.other_badge++;
        }
        is = rd(px(port, PX_IS));
        if ((is & IS_FAILED) || (is != 0 && !(rd(px(port, PX_CI)) & 1u)))
            break;
        if (by_irq) {
            irq.early++;
            wr(px(port, PX_IS), is);
            wr(HBA_IS, 1u << port);
            seL4_IRQHandler_Ack(msi_irq);
        } else if (tsc() > end) {
            /* A controller may end a command without any bit of PxIS. */
            print_port("sin_respuesta", port);
            return 0;
        }
    }
    wr(px(port, PX_IS), is);
    wr(HBA_IS, 1u << port);
    if (by_irq)
        seL4_IRQHandler_Ack(msi_irq);
    if (!(is & IS_FAILED))
        in_use = 0;
    __asm__ volatile("lfence" : : : "memory");
    return is;
}

/* One whole command: its construction, its checks, the wait and the clearing
 * of its cause are in *cycles. Returns PxIS, or 0 without an answer. */
static uint32_t run(const struct ahci_request *q, int by_irq, uint64_t *cycles)
{
    uint64_t t0 = tsc(), t1, t2, t3, c0;
    uint32_t is;

    build(q);
    check(q);
    t1 = tsc();
    issue();
    t2 = tsc();
    c0 = count;
    is = finish(by_irq);
    t3 = tsc();
    last.build = t1 - t0;
    last.issue = t2 - t1;
    last.wait = by_irq ? woke - t2 : 0;
    last.clear = by_irq ? t3 - woke : t3 - t2;
    last.counted = count - c0;
    *cycles = t3 - t0;
    return is;
}

/* run() with the checks of the interrupt around it (D-326). */
static uint32_t run_checked(const struct ahci_request *q, int by_irq, uint64_t *cycles)
{
    uint32_t is;

    if (poll_irq() != 0)
        irq.pending++;
    if (by_irq)
        irq.with++;
    is = run(q, by_irq, cycles);
    if (!by_irq) {
        irq.without++;
        sleep_ms(1);
        if (poll_irq() != 0) {
            irq.after++;
            seL4_IRQHandler_Ack(msi_irq);
        }
    }
    return is;
}

static int good(uint32_t is)
{
    return is != 0 && !(is & IS_FAILED) && !(rd(px(port, PX_TFD)) & (TFD_BSY | TFD_DRQ | TFD_ERR));
}

static void interrupts(int on)
{
    wr(px(port, PX_IE), on ? IS_END | IS_FAILED : 0);
}

static void identify(uint16_t *words)
{
    const struct ahci_request q = {ATA_IDENTIFY, 0, 0, 1, pool_p + OFF_DATA, PIECE, 0};
    volatile uint32_t *fis = (volatile uint32_t *)(POOL_VADDR + OFF_TABLE);
    unsigned i;
    uint32_t is;

    fill(OFF_DATA, DATA_BYTES, DATA_BYTE);
    build(&q);
    fis[1] = 0; /* neither address nor count */
    fis[3] = 0;
    start(&q);
    is = finish(0);
    puts_("AHCI identify");
    field_hex("is", is);
    field_dec("bytes_transferidos", *(volatile uint32_t *)(POOL_VADDR + OFF_CONTROL + 4u));
    field_dec("bytes_distintos_tras_512", different(OFF_DATA + SECTOR_BYTES, DATA_BYTES - SECTOR_BYTES, DATA_BYTE));
    puts_("\n");
    if (!good(is))
        stop("IDENTIFY fallo");
    for (i = 0; i < SECTOR_BYTES / 2; i++)
        words[i] = (uint16_t)(pool_v[OFF_DATA + 2 * i] | pool_v[OFF_DATA + 2 * i + 1] << 8);
}

static void print_words(const uint16_t *w)
{
    unsigned i, k;

    for (i = 0; i < SECTOR_BYTES / 2; i += 16) {
        puts_("AHCI identify");
        field_dec("desde", i);
        puts_(" palabras=");
        for (k = 0; k < 16; k++) {
            hex4(w[i + k]);
            if (k != 15)
                seL4_DebugPutChar(' ');
        }
        puts_("\n");
    }
}

static void prepare(struct pci_fn f)
{
    static uint16_t first[SECTOR_BYTES / 2], second[SECTOR_BYTES / 2];
    uint32_t cap, pi, ghc = rd(HBA_GHC);
    unsigned n, i, diff = 0;
    int disk = -1;

    puts_("AHCI arranque");
    field_hex("ghc", ghc);
    puts_("\n");
    if (!(ghc & GHC_AE))
        wr(HBA_GHC, ghc | GHC_AE);
    if (!(rd(HBA_GHC) & GHC_AE))
        stop("AHCI no se habilito");
    cap = rd(HBA_CAP);
    pi = rd(HBA_PI);
    pool.wide = (cap & CAP_S64A) != 0;
    print_global(cap, pi);
    bios_handoff();
    wr(HBA_GHC, rd(HBA_GHC) & ~GHC_IE);
    if (pi >> PORTS_IN_4K)
        puts_("AHCI aviso puertos_30_y_31_sin_mapear=1\n");
    for (n = 0; n < PORTS_IN_4K; n++) {
        uint32_t sig;

        if (!(pi & (1u << n)))
            continue;
        print_port("arranque", n);
        if (port_stop(n) != 0)
            stop("un puerto no se detuvo");
        if (cap & CAP_SSS)
            wr(px(n, PX_CMD), rd(px(n, PX_CMD)) | CMD_SUD);
        sig = rd(px(n, PX_SIG));
        if (SSTS_DET(rd(px(n, PX_SSTS))) == DET_READY && sig == SIG_ATA && disk < 0)
            disk = (int)n;
        puts_("AHCI puerto detenido");
        field_dec("n", n);
        field_hex("cmd", rd(px(n, PX_CMD)));
        field_dec("enlace", SSTS_DET(rd(px(n, PX_SSTS))) == DET_READY);
        puts_(SSTS_DET(rd(px(n, PX_SSTS))) != DET_READY ? " tipo=ninguno"
              : sig == SIG_ATA                         ? " tipo=disco"
              : sig == SIG_ATAPI                       ? " tipo=paquetes"
                                                       : " tipo=otro");
        puts_("\n");
    }
    if (disk < 0)
        stop("ningun puerto tiene un disco");
    master_on(f);
    port = (unsigned)disk;
    port_start();
    print_port("arrancado", port);
    guards("arranque");
    identify(first);
    guards("identify_1");
    identify(second);
    guards("identify_2");
    for (i = 0; i < SECTOR_BYTES / 2; i++)
        diff += first[i] != second[i];
    puts_("AHCI identify iguales=");
    kal42_put_dec(diff == 0);
    field_dec("palabras_distintas", diff);
    puts_("\n");
    print_words(first);
    if ((first[ID_WORD_COMMANDS] & ID_EXT) != ID_EXT)
        stop("el disco no tiene los comandos de 48 bits");
    disk_sectors = first[100] | (uint64_t)first[101] << 16 | (uint64_t)first[102] << 32 | (uint64_t)first[103] << 48;
}

/* The interrupt of the controller: one MSI message, to this processor. */
static void msi_init(struct pci_fn f)
{
    uint32_t a = 1, b, c, d, control;
    seL4_CPtr minted;

    if (msi_cap == 0)
        stop("sin MSI: esta sonda no tiene la linea de interrupcion");
    __asm__ volatile("cpuid" : "+a"(a), "=b"(b), "=c"(c), "=d"(d));
    msi_irq = new_slots(1);
    if (seL4_IRQControl_GetMSI(seL4_CapIRQControl, seL4_CapInitThreadCNode, msi_irq, DEPTH, f.bus, f.dev, f.fn, 0,
                               MSI_IRQ) != seL4_NoError)
        stop("IRQ de MSI");
    msi_ntfn = ram_objects(seL4_NotificationObject, 1);
    minted = new_slots(1);
    if (seL4_CNode_Mint(seL4_CapInitThreadCNode, minted, DEPTH, seL4_CapInitThreadCNode, msi_ntfn, DEPTH,
                        seL4_AllRights, MSI_BADGE) != seL4_NoError ||
        seL4_IRQHandler_SetNotification(msi_irq, minted) != seL4_NoError ||
        seL4_IRQHandler_Ack(msi_irq) != seL4_NoError)
        stop("notificacion de MSI");
    control = pci_read(f, (uint8_t)msi_cap) & ~(MSI_ENABLE | MSI_ENABLED_MESSAGES);
    pci_write(f, (uint8_t)msi_cap, control);
    pci_write(f, (uint8_t)(msi_cap + 4u), MSI_ADDRESS | (b >> 24) << 12);
    if (control & MSI_WIDE)
        pci_write(f, (uint8_t)(msi_cap + 8u), 0);
    pci_write(f, (uint8_t)(msi_cap + (control & MSI_WIDE ? 0xCu : 8u)), MSI_VECTOR);
    pci_write(f, (uint8_t)msi_cap, control | MSI_ENABLE);
    puts_("AHCI msi preparada");
    field_hex("vector", MSI_VECTOR);
    field_dec("destino", b >> 24);
    field_hex("control", pci_read(f, (uint8_t)msi_cap) >> 16);
    field_hex("badge", MSI_BADGE);
    puts_("\n");
    interrupts(0);
    wr(HBA_GHC, rd(HBA_GHC) | GHC_IE);
}

static void print_irq(void)
{
    puts_("AHCI irq resumen");
    field_dec("con_irq", irq.with);
    field_dec("recibidas", irq.received);
    field_dec("badge_otro", irq.other_badge);
    field_dec("sin_fin", irq.early);
    field_dec("sin_irq", irq.without);
    field_dec("negativas_con", irq.after);
    field_dec("pendientes", irq.pending);
    puts_("\n");
}

/* ------------------------------------------------------------------ */
/* 3 and 4. Transfers */

#define REPEAT 64u
#define N_SIZES 4u
static const uint32_t sizes[N_SIZES] = {512, 4096, 16384, 65536};

/* Sources of the pattern of the writes. */
#define SOURCE_POLL 1u
#define SOURCE_IRQ 2u
#define SOURCE_PROCESSOR 3u

/* First sector of the writes of a size; the layout is in scripts/ahci_imagen.py. */
static uint32_t write_base(int by_irq, unsigned size)
{
    uint32_t lba = LBA_WRITE + (by_irq ? 12288u : 0);
    unsigned k;

    for (k = 0; k < size; k++)
        lba += REPEAT * (sizes[k] / SECTOR_BYTES);
    return lba;
}

static void fill_pattern(uint32_t lba, uint32_t bytes, unsigned source)
{
    uint32_t i;

    for (i = 0; i < bytes; i++)
        pool_v[OFF_DATA + i] = pattern(lba + i / SECTOR_BYTES, i % SECTOR_BYTES, source);
}

static unsigned different_pattern(uint32_t lba, uint32_t bytes, unsigned source)
{
    uint32_t i;
    unsigned d = 0;

    for (i = 0; i < bytes; i++)
        d += pool_v[OFF_DATA + i] != pattern(lba + i / SECTOR_BYTES, i % SECTOR_BYTES, source);
    return d;
}

static struct ahci_request transfer(int write, uint32_t lba, uint32_t bytes)
{
    struct ahci_request q = {write ? ATA_WRITE_DMA_EXT : ATA_READ_DMA_EXT, write, lba, bytes / SECTOR_BYTES,
                             pool_p + OFF_DATA, PIECE, 0};
    return q;
}

static const struct ahci_request flush_request = {.command = ATA_FLUSH_CACHE_EXT};

static void print_series(const char *mode, const char *what, uint32_t bytes, const uint64_t *cycles, unsigned failed,
                         unsigned bad)
{
    unsigned i;

    puts_("AHCI serie modo=");
    puts_(mode);
    puts_(" op=");
    puts_(what);
    field_dec("bytes", bytes);
    field_dec("n", REPEAT);
    field_dec("fallos", failed);
    field_dec("bytes_distintos", bad);
    puts_(" ns=");
    for (i = 0; i < REPEAT; i++) {
        kal42_put_dec(ns(cycles[i]));
        if (i != REPEAT - 1)
            seL4_DebugPutChar(',');
    }
    puts_("\n");
}

/* Reads one transfer and checks it, and the rest of the buffer. */
static int read_good(uint32_t lba, uint32_t bytes, unsigned source, int by_irq, uint64_t *cycles, unsigned *bad)
{
    struct ahci_request q = transfer(0, lba, bytes);
    uint32_t is;

    fill(OFF_DATA, DATA_BYTES, DATA_BYTE);
    is = run_checked(&q, by_irq, cycles);
    *bad += different_pattern(lba, bytes, source) + different(OFF_DATA + bytes, DATA_BYTES - bytes, DATA_BYTE);
    return good(is) && *(volatile uint32_t *)(POOL_VADDR + OFF_CONTROL + 4u) == bytes;
}

static void transfers(int by_irq)
{
    static uint64_t w[REPEAT], fl[REPEAT], rd_[REPEAT];
    const char *mode = by_irq ? "irq" : "sondeo";
    unsigned source = by_irq ? SOURCE_IRQ : SOURCE_POLL, k, i;
    uint64_t t;

    interrupts(by_irq);
    for (k = 0; k < N_SIZES; k++) {
        uint32_t bytes = sizes[k], sectors = bytes / SECTOR_BYTES;
        unsigned failed = 0, bad = 0;

        for (i = 0; i < REPEAT; i++)
            failed += !read_good(LBA_HOST + i * sectors, bytes, 0, by_irq, &rd_[i], &bad);
        print_series(mode, "lectura", bytes, rd_, failed, bad);
        failed = 0;
        for (i = 0; i < REPEAT; i++) {
            uint32_t lba = write_base(by_irq, k) + i * sectors;
            struct ahci_request q = transfer(1, lba, bytes);

            fill_pattern(lba, bytes, source);
            failed += !good(run_checked(&q, by_irq, &w[i]));
            failed += !good(run_checked(&flush_request, by_irq, &fl[i]));
        }
        bad = 0;
        for (i = 0; i < REPEAT; i++)
            failed += !read_good(write_base(by_irq, k) + i * sectors, bytes, source, by_irq, &t, &bad);
        print_series(mode, "escritura", bytes, w, failed, bad);
        print_series(mode, "vaciado", bytes, fl, failed, 0);
        if (failed != 0)
            stop("una transferencia fallo");
    }
    interrupts(0);
}

/* ------------------------------------------------------------------ */
/* 5. Processor */

#define COUNTER_PRIORITY 100u
#define LOAD_MS 2000u
#define ALONE_MS 500u

static seL4_CPtr counter_tcb;
static uint8_t counter_stack[4096] __attribute__((aligned(16)));

/* The thread of lower priority. It makes no call to seL4. */
static void counter(void)
{
    for (;;)
        count++;
}

static void counter_init(void)
{
    struct sel4arch_context ctx;

    counter_tcb = ram_objects(seL4_TCBObject, 1);
    /* The stack enters the function as after a call. */
    if (seL4_TCB_Configure(counter_tcb, 0, seL4_CapInitThreadCNode, 0, seL4_CapInitThreadVSpace, 0, 0, 0) !=
            seL4_NoError ||
        seL4_TCB_SetPriority(counter_tcb, seL4_CapInitThreadTCB, COUNTER_PRIORITY) != seL4_NoError ||
        sel4arch_thread_regs(&ctx, (seL4_Word)counter, (seL4_Word)(counter_stack + sizeof counter_stack - 8), 0) !=
            seL4_NoError ||
        sel4arch_thread_write(counter_tcb, &ctx) != seL4_NoError)
        stop("hilo contador");
}

static void own_priority(seL4_Word priority)
{
    if (seL4_TCB_SetPriority(seL4_CapInitThreadTCB, seL4_CapInitThreadTCB, priority) != seL4_NoError)
        stop("prioridad de la sonda");
}

/* Counts per ms with the processor for the counter. The probe takes its
 * priority and yields: it runs only a moment in each round of time slices. */
static uint64_t alone(void)
{
    uint64_t t0, end, c0;

    own_priority(COUNTER_PRIORITY);
    seL4_Yield();
    c0 = count;
    t0 = tsc();
    end = deadline(ALONE_MS);
    while (tsc() < end)
        seL4_Yield();
    c0 = count - c0;
    t0 = tsc() - t0;
    own_priority(seL4_MaxPrio);
    return c0 * 1000u / (ns(t0) / 1000u);
}

/* The sector numbers of the pattern, in every sector of the buffer. */
static unsigned wrong_tags(uint32_t lba, uint32_t sectors)
{
    uint32_t i;
    unsigned d = 0;

    for (i = 0; i < sectors; i++) {
        volatile uint8_t *p = pool_v + OFF_DATA + i * SECTOR_BYTES + 10u;

        d += (p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24) != lba + i;
    }
    return d;
}

static void load(int write, int by_irq)
{
    const uint32_t bytes = 65536, sectors = bytes / SECTOR_BYTES;
    const uint32_t own = LBA_WRITE + 24576u;
    uint64_t before, after, c0, t0, end, t, n = 0, spent;
    uint64_t *cycles = &t;
    unsigned failed = 0, bad = 0;
    uint32_t lba = own;

    fill(OFF_DATA, DATA_BYTES, DATA_BYTE);
    if (write)
        fill_pattern(own, bytes, SOURCE_PROCESSOR);
    if (poll_irq() != 0)
        irq.pending++;
    before = alone();
    interrupts(by_irq);
    c0 = count;
    t0 = tsc();
    end = deadline(LOAD_MS);
    do {
        struct ahci_request q;
        uint32_t is;

        lba = write ? own : LBA_HOST + (uint32_t)(n % REPEAT) * sectors;
        q = transfer(write, lba, bytes);
        is = run(&q, by_irq, cycles);
        failed += is == 0 || (is & IS_FAILED);
        /* Every read is checked by its sector numbers; the last, whole. */
        if (!write)
            bad += wrong_tags(lba, sectors);
        n++;
    } while (failed == 0 && tsc() < end);
    spent = tsc() - t0;
    c0 = count - c0;
    interrupts(0);
    if (by_irq)
        irq.with += n;
    after = alone();
    if (write) {
        failed += !good(run_checked(&flush_request, 0, &t));
        failed += !read_good(own, bytes, SOURCE_PROCESSOR, 0, &t, &bad);
    } else {
        bad += different_pattern(lba, bytes, 0);
    }
    puts_("AHCI procesador modo=");
    puts_(by_irq ? "irq" : "sondeo");
    puts_(write ? " op=escritura" : " op=lectura");
    field_dec("ordenes", n);
    field_dec("ns", ns(spent));
    field_dec("cuenta", c0);
    field_dec("solo_antes_por_ms", before);
    field_dec("solo_despues_por_ms", after);
    field_dec("fallos", failed);
    field_dec("bytes_distintos", bad);
    puts_("\n");
    if (failed != 0)
        stop("la carga fallo");
}

/* Where the time of a command goes: 64 with the interrupt and the counter, and
 * the cost of one read of a register. */
static void parts(int write)
{
    static uint64_t v[5][REPEAT];
    static const char *const name[5] = {"construir", "emitir", "esperar", "cerrar", "registro"};
    const uint32_t bytes = 65536;
    uint64_t t, waited = 0, counted = 0, rate = alone();
    unsigned i, k, failed = 0;

    interrupts(1);
    if (write)
        fill_pattern(LBA_WRITE + 24576u, bytes, SOURCE_PROCESSOR);
    for (i = 0; i < REPEAT; i++) {
        struct ahci_request q =
            transfer(write, write ? LBA_WRITE + 24576u : LBA_HOST + i * (bytes / SECTOR_BYTES), bytes);

        failed += !good(run_checked(&q, 1, &t));
        v[0][i] = last.build;
        v[1][i] = last.issue;
        v[2][i] = last.wait;
        v[3][i] = last.clear;
        waited += last.wait;
        counted += last.counted;
        t = tsc();
        (void)rd(px(port, PX_SSTS));
        v[4][i] = tsc() - t;
    }
    interrupts(0);
    for (k = 0; k < 5; k++)
        print_series(write ? "partes_escritura" : "partes_lectura", name[k], bytes, v[k], failed, 0);
    puts_("AHCI partes op=");
    puts_(write ? "escritura" : "lectura");
    field_dec("espera_ns", ns(waited));
    field_dec("cuenta", counted);
    field_dec("solo_por_ms", rate);
    puts_("\n");
    if (failed != 0)
        stop("una orden medida por partes fallo");
}

static void processor(void)
{
    if (seL4_TCB_Resume(counter_tcb) != seL4_NoError)
        stop("hilo contador");
    own_priority(seL4_MaxPrio);
    load(0, 0);
    load(1, 0);
    load(0, 1);
    load(1, 1);
    parts(0);
    parts(1);
    seL4_TCB_Suspend(counter_tcb);
}

/* ------------------------------------------------------------------ */
/* 6. Copy */

static void copy(void *to, const void *from, uint64_t n)
{
    __asm__ volatile("rep movsb" : "+D"(to), "+S"(from), "+c"(n) : : "memory");
}

static void copies(void)
{
    static uint8_t normal[DATA_BYTES] __attribute__((aligned(4096)));
    static uint64_t cycles[REPEAT];
    unsigned k, i, out;

    for (out = 0; out < 2; out++) {
        for (k = 0; k < N_SIZES; k++) {
            uint32_t j;
            unsigned bad = 0;

            for (i = 0; i < REPEAT; i++) {
                uint64_t t0;

                for (j = 0; j < sizes[k]; j++) {
                    pool_v[OFF_DATA + j] = (uint8_t)(out ? 0 : j + i);
                    normal[j] = (uint8_t)(out ? j + i : 0);
                }
                t0 = tsc();
                if (out)
                    copy((void *)(POOL_VADDR + OFF_DATA), normal, sizes[k]);
                else
                    copy(normal, (void *)(POOL_VADDR + OFF_DATA), sizes[k]);
                cycles[i] = tsc() - t0;
                for (j = 0; j < sizes[k]; j++)
                    bad += (out ? pool_v[OFF_DATA + j] : normal[j]) != (uint8_t)(j + i);
            }
            print_series("copia", out ? "hacia_dma" : "desde_dma", sizes[k], cycles, 0, bad);
        }
    }
}

/* ------------------------------------------------------------------ */
/* 7. Error, and the two resets */

static void port_must_stop(void)
{
    if (port_stop(port) != 0)
        stop("el puerto no se detuvo");
}

/* Port reset (10.4.2). The port is stopped. */
static void port_reset(void)
{
    uint32_t sctl = px(port, PX_SCTL);

    wr(sctl, (rd(sctl) & ~SCTL_DET) | SCTL_DET_RESET);
    sleep_ms(2);
    wr(sctl, rd(sctl) & ~SCTL_DET);
    if (wait_reg(px(port, PX_SSTS), 0xFu, DET_READY, 2000) != 0)
        stop("el puerto no recupero el enlace tras el reinicio");
    wr(px(port, PX_SERR), 0xFFFFFFFFu);
}

/* Controller reset (10.4.3): it clears AHCI enable, and every port is idle.
 * Returns 0, or -1 if it does not end in 1 s. */
static int controller_reset(void)
{
    wr(HBA_GHC, GHC_AE | GHC_HR);
    if (wait_reg(HBA_GHC, GHC_HR, 0, 1000) != 0)
        return -1;
    return 0;
}

static void controller_enable(void)
{
    uint32_t pi, n;

    wr(HBA_GHC, GHC_AE);
    pi = rd(HBA_PI);
    for (n = 0; n < PORTS_IN_4K; n++)
        if ((pi & (1u << n)) && (rd(px(n, PX_CMD)) & (CMD_ST | CMD_CR | CMD_FRE | CMD_FR)) && port_stop(n) != 0)
            stop("un puerto no quedo detenido tras el reinicio");
    if (rd(HBA_CAP) & CAP_SSS)
        wr(px(port, PX_CMD), rd(px(port, PX_CMD)) | CMD_SUD);
    wr(HBA_GHC, GHC_AE | GHC_IE);
}

static int known_read(void)
{
    uint64_t t;
    unsigned bad = 0;

    return read_good(LBA_HOST, 4096, 0, 0, &t, &bad) && bad == 0;
}

static void errors(void)
{
    unsigned by_irq;

    for (by_irq = 0; by_irq < 2; by_irq++) {
        struct ahci_request q = {ATA_READ_DMA_EXT, 0, disk_sectors, 1, pool_p + OFF_DATA, PIECE, 0};
        uint64_t t;
        uint32_t is, busy;

        fill(OFF_DATA, DATA_BYTES, DATA_BYTE);
        interrupts((int)by_irq);
        is = run_checked(&q, (int)by_irq, &t);
        interrupts(0);
        puts_("AHCI error modo=");
        puts_(by_irq ? "irq" : "sondeo");
        field_dec("lba", disk_sectors);
        field_hex("is", is);
        field_hex("tfd", rd(px(port, PX_TFD)));
        field_hex("ci", rd(px(port, PX_CI)));
        field_hex("cmd", rd(px(port, PX_CMD)));
        field_hex("serr", rd(px(port, PX_SERR)));
        field_dec("bytes_transferidos", *(volatile uint32_t *)(POOL_VADDR + OFF_CONTROL + 4u));
        field_dec("bytes_distintos", different(OFF_DATA, DATA_BYTES, DATA_BYTE));
        /* 6.2.2.1: clear ST and wait for CR; clear PxSERR and PxIS; port
         * reset only if the device is still busy; start. */
        port_must_stop();
        busy = rd(px(port, PX_TFD)) & (TFD_BSY | TFD_DRQ);
        if (busy)
            port_reset();
        port_start();
        field_dec("reinicio_de_puerto", busy != 0);
        field_dec("lectura_posterior", known_read());
        puts_("\n");
    }
}

/* ------------------------------------------------------------------ */
/* 8. Stop and reset */

#define LARGE_LBA 65536u
#define LARGE_SECTORS 16384u
#define LARGE_PIECE DATA_BYTES
#define MARK_BYTE 0x5Au
#define ATTEMPTS 100u

enum how { NONE, PORT_STOP, CONTROLLER_RESET };

/* The small buffer of 4.5 is the whole data area, so that few descriptors make
 * a long read: AHCI admits 65 535, but QEMU 10.0.13 failed the command with
 * 4096, and Fusion 26.0.1 with 1024. */

/* The part of the control memory that the device writes. The buffer is marked
 * as soon as the procedure reports its end (PxCMD.CR or GHC.HR at 0); this part,
 * when the reception of FISes is off too. */
static unsigned control_changes(void)
{
    volatile uint32_t *bytes = (volatile uint32_t *)(POOL_VADDR + OFF_CONTROL + 4u);

    return different(OFF_FIS, FIS_AREA_SIZE, MARK_BYTE) + (*bytes != 0x5A5A5A5Au);
}

static void attempt(enum how how, unsigned i, uint64_t whole)
{
    static const char *const name[] = {"ninguno", "puerto", "controlador"};
    const struct ahci_request q = {ATA_READ_DMA_EXT, 0, LARGE_LBA, LARGE_SECTORS, pool_p + OFF_DATA, LARGE_PIECE, 1};
    volatile uint32_t *bytes = (volatile uint32_t *)(POOL_VADDR + OFF_CONTROL + 4u);
    uint64_t wait = whole * (i % 10u) / 10u, t0, t1, t2, seen, size = LARGE_PIECE;
    void *to = (void *)(POOL_VADDR + OFF_DATA);
    uint32_t progress, moved;
    unsigned data, control;
    int ended = 0;

    fill(OFF_DATA, DATA_BYTES, DATA_BYTE);
    build(&q);
    start(&q);
    t0 = tsc();
    while (tsc() - t0 < wait)
        ;
    progress = rd(px(port, PX_CI)) & 1u;
    seen = tsc() - t0;
    t0 = tsc();
    if (how == PORT_STOP)
        ended = port_stop_commands(port);
    else if (how == CONTROLLER_RESET)
        ended = controller_reset();
    t1 = tsc();
    moved = *bytes;
    __asm__ volatile("rep stosb" : "+D"(to), "+c"(size) : "a"(MARK_BYTE) : "memory");
    t2 = tsc();
    if (how == PORT_STOP && ended == 0)
        ended = port_stop_fis(port);
    if (how != NONE && ended == 0) {
        fill(OFF_FIS, FIS_AREA_SIZE, MARK_BYTE);
        *bytes = 0x5A5A5A5Au;
    }
    sleep_ms(100);
    data = different(OFF_DATA, LARGE_PIECE, MARK_BYTE);
    control = how != NONE && ended == 0 ? control_changes() : 0;
    puts_("AHCI parada proc=");
    puts_(name[how]);
    field_dec("i", i);
    field_dec("en_curso", progress);
    field_dec("espera_ns", ns(wait));
    field_dec("vista_ns", ns(seen));
    field_dec("paro", ended == 0);
    field_dec("paro_ns", ns(t1 - t0));
    field_dec("marca_ns", ns(t2 - t1));
    field_dec("prdbc", moved);
    field_dec("datos_cambiados", data);
    field_dec("control_cambiado", control);
    field_dec("guardas_cambiadas", different(0, FRAME, GUARD_BYTE) + different(OFF_GUARD2, FRAME, GUARD_BYTE));
    /* Reset, start again and read a known sector. */
    if (how == PORT_STOP && ended == 0) {
        port_reset();
    } else {
        if (controller_reset() != 0)
            stop("el controlador no termino su reinicio");
        controller_enable();
    }
    port_start();
    field_dec("lectura_posterior", known_read());
    puts_("\n");
}

static void stops(void)
{
    const struct ahci_request q = {ATA_READ_DMA_EXT, 0, LARGE_LBA, LARGE_SECTORS, pool_p + OFF_DATA, LARGE_PIECE, 1};
    uint64_t whole = ~0ull, t;
    unsigned i;

    /* The shortest of 8 whole reads spreads the attempts along the command. */
    for (i = 0; i < 8; i++) {
        uint32_t is = run_checked(&q, 0, &t);

        if (!good(is)) {
            puts_("AHCI parada lectura fallida");
            field_hex("is", is);
            field_dec("bytes_transferidos", *(volatile uint32_t *)(POOL_VADDR + OFF_CONTROL + 4u));
            puts_("\n");
            print_port("lectura_grande", port);
            stop("la lectura grande fallo");
        }
        if (t < whole)
            whole = t;
    }
    puts_("AHCI parada lectura");
    field_dec("bytes", (uint64_t)LARGE_SECTORS * SECTOR_BYTES);
    field_dec("descriptores", LARGE_SECTORS * SECTOR_BYTES / LARGE_PIECE);
    field_dec("ns", ns(whole));
    puts_("\n");
    /* Without any stop: it shows that the test can see a write. */
    for (i = 0; i < 10; i++)
        attempt(NONE, i, whole);
    for (i = 0; i < ATTEMPTS; i++)
        attempt(CONTROLLER_RESET, i, whole);
    for (i = 0; i < ATTEMPTS; i++)
        attempt(PORT_STOP, i, whole);
}

int main(void)
{
    struct pci_fn f = {0, 0, 0};

    bi = sel4runtime_bootinfo();
    free_slot = bi->empty.start;
    puts_("AHCI inicio config=" OS2SEL4_CONFIG " seL4=" OS2SEL4_KERNEL_VERSION " ronda=SB2\n");
    tsc_init();
    ram_init();
    pci_io = new_slots(1);
    if (seL4_X86_IOPortControl_Issue(seL4_CapIOPortControl, PCI_ADDRESS, PCI_DATA + 3u, seL4_CapInitThreadCNode, pci_io,
                                     DEPTH) != seL4_NoError)
        stop("puertos de PCI");
    find(&f);
    pool_init();
    prepare(f);
    msi_init(f);
    counter_init();
    transfers(0);
    guards("transferencia");
    transfers(1);
    guards("interrupcion");
    processor();
    guards("procesador");
    copies();
    guards("copia");
    errors();
    guards("error");
    stops();
    guards("parada");
    print_irq();

    wr(HBA_GHC, rd(HBA_GHC) & ~GHC_IE);
    if (port_stop(port) != 0)
        stop("el puerto no se detuvo al cerrar");
    print_port("cierre", port);
    pci_write(f, (uint8_t)msi_cap, pci_read(f, (uint8_t)msi_cap) & ~MSI_ENABLE);
    master_off();
    puts_("AHCI cierre");
    field_hex("comando", pci_read(f, PCI_COMMAND) & 0xFFFFu);
    puts_("\n");
    sleep_ms(10);
    guards("cierre");
    puts_("AHCI fin\n");
    stop("fin");
}
