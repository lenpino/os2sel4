/*
 * AHCI probe (Spec SB, 4.3; D-354): a standalone root task, without servers,
 * that records on COM2 whether an AHCI controller can be used from seL4. It
 * is not a driver. This version has the two steps of SB1:
 *
 *   1. Find: the controller by its class code on the PCI bus, its BAR5, the
 *      device Untyped that covers it, the interrupt line and pin, the
 *      capabilities (MSI included) and the global registers.
 *   2. Prepare: the state left by the boot, the handoff from the BIOS if it
 *      applies, AHCI enabled, every port idle, the port with a disk started,
 *      and IDENTIFY DEVICE twice, by polling, over DMA. At the end the port
 *      and the bus master are off again.
 *
 * Safety (Spec SB, 4.4): there is no IOMMU, so a wrong address could overwrite
 * any memory. All the memory given to the device is one contiguous pool of
 * this task, with a guard frame on each side. issue() is the only function
 * that starts a command, and it calls dma_check() first. The only command is
 * IDENTIFY DEVICE: nothing of the disk is read as data nor written.
 *
 * Every line starts with «AHCI ». No time is printed: SB1 in QEMU without
 * acceleration is functional only. The pages of every value are in
 * docs/fuentes.md, «AHCI probe».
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
/* The pool: guard, control, table, data, guard */

#define FRAME 0x1000ul
#define POOL_FRAMES 5u
#define OFF_CONTROL (1u * FRAME)
#define OFF_FIS (OFF_CONTROL + LIST_SIZE)
#define OFF_TABLE (2u * FRAME)
#define OFF_DATA (3u * FRAME)
#define OFF_GUARD2 (4u * FRAME)
#define GUARD_BYTE 0xC3u
#define DATA_BYTE 0xA5u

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
    fill(OFF_DATA, FRAME, DATA_BYTE);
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
    /* Access to the registers, and no interrupt by the line: SB1 polls. */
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

/* Stops the two DMA engines of the port, in the order of 10.1.2 and 10.3. */
static int port_stop(unsigned n)
{
    uint32_t reg = px(n, PX_CMD);

    wr(reg, rd(reg) & ~CMD_ST);
    if (wait_reg(reg, CMD_CR, 0, 500) != 0)
        return -1;
    wr(reg, rd(reg) & ~CMD_FRE);
    return wait_reg(reg, CMD_FR, 0, 500);
}

static void port_start(unsigned n)
{
    uint32_t cmd = px(n, PX_CMD);
    uint64_t list = pool_p + OFF_CONTROL, area = pool_p + OFF_FIS;

    if (!pool.wide && area + FIS_AREA_SIZE - 1 > 0xFFFFFFFFull)
        stop("el pool esta sobre 4 GB y el controlador es de 32 bits");
    wr(px(n, PX_IE), 0);
    wr(px(n, PX_CLB), (uint32_t)list);
    wr(px(n, PX_FB), (uint32_t)area);
    if (pool.wide) {
        wr(px(n, PX_CLBU), (uint32_t)(list >> 32));
        wr(px(n, PX_FBU), (uint32_t)(area >> 32));
    }
    wr(cmd, rd(cmd) | CMD_FRE);
    if (wait_reg(cmd, CMD_FR, CMD_FR, 500) != 0)
        stop("la recepcion de FIS no arranco");
    wr(px(n, PX_SERR), 0xFFFFFFFFu);
    wr(px(n, PX_IS), 0xFFFFFFFFu);
    wr(HBA_IS, 1u << n);
    if (wait_reg(px(n, PX_TFD), TFD_BSY | TFD_DRQ, 0, 2000) != 0)
        stop("el disco sigue ocupado");
    if (SSTS_DET(rd(px(n, PX_SSTS))) != DET_READY || (rd(cmd) & CMD_CR))
        stop("el puerto no esta listo para arrancar");
    wr(cmd, rd(cmd) | CMD_ST);
    if (wait_reg(cmd, CMD_CR, CMD_CR, 500) != 0)
        stop("la lista de comandos no arranco");
    print_port("arrancado", n);
}

/* Issues the command already built in slot 0 and waits for its end by
 * polling. It is the only function that writes PxCI, and it checks before
 * every address and length that the device will use, as the port has them. */
static int issue(unsigned n)
{
    volatile struct ahci_header *hv = (volatile struct ahci_header *)(POOL_VADDR + OFF_CONTROL);
    volatile struct ahci_prd *pv = (volatile struct ahci_prd *)(POOL_VADDR + OFF_TABLE + TABLE_PRDT);
    struct ahci_header h = {.dw0 = hv->dw0, .table = hv->table, .table_hi = hv->table_hi};
    struct ahci_prd prd = {pv->addr, pv->addr_hi, pv->reserved, pv->count};
    uint64_t list = (uint64_t)(pool.wide ? rd(px(n, PX_CLBU)) : 0) << 32 | rd(px(n, PX_CLB));
    uint64_t area = (uint64_t)(pool.wide ? rd(px(n, PX_FBU)) : 0) << 32 | rd(px(n, PX_FB));
    enum dma_result r = dma_check(&pool, list, area, &h, &prd, 1);
    uint64_t end;
    uint32_t is;

    puts_("AHCI comprobacion_dma");
    field_dec("resultado", (uint64_t)r);
    field_hex("lista", list);
    field_hex("fis", area);
    field_hex("tabla", (uint64_t)h.table_hi << 32 | h.table);
    field_hex("datos", (uint64_t)prd.addr_hi << 32 | prd.addr);
    field_dec("bytes", (uint64_t)(prd.count & (PRD_MAX_BYTES - 1u)) + 1u);
    puts_("\n");
    if (r != DMA_OK)
        stop("direccion de DMA fuera del pool: el comando no se emitio");
    if ((rd(px(n, PX_CI)) | rd(px(n, PX_SACT))) & 1u)
        stop("la ranura 0 esta ocupada");
    __asm__ volatile("mfence" : : : "memory");
    wr(px(n, PX_CI), 1u);
    end = deadline(5000);
    for (;;) {
        is = rd(px(n, PX_IS));
        if (is & (IS_FATAL | IS_OVERFLOW))
            break;
        if (!(rd(px(n, PX_CI)) & 1u))
            break;
        if (tsc() > end) {
            print_port("sin_respuesta", n);
            return -1;
        }
    }
    is = rd(px(n, PX_IS));
    print_port("comando", n);
    wr(px(n, PX_IS), is);
    wr(HBA_IS, 1u << n);
    return (is & (IS_FATAL | IS_OVERFLOW)) || (rd(px(n, PX_CI)) & 1u) || (rd(px(n, PX_TFD)) & (TFD_BSY | TFD_DRQ | TFD_ERR))
               ? -1
               : 0;
}

static void identify(unsigned n, uint16_t *words)
{
    volatile struct ahci_header *h = (volatile struct ahci_header *)(POOL_VADDR + OFF_CONTROL);
    volatile uint32_t *fis = (volatile uint32_t *)(POOL_VADDR + OFF_TABLE);
    volatile struct ahci_prd *prd = (volatile struct ahci_prd *)(POOL_VADDR + OFF_TABLE + TABLE_PRDT);
    uint64_t table = pool_p + OFF_TABLE, data = pool_p + OFF_DATA;
    unsigned i;

    fill(OFF_DATA, FRAME, DATA_BYTE);
    fill(OFF_TABLE, FRAME, 0);
    fis[0] = FIS_H2D | FIS_C << 8 | ATA_IDENTIFY << 16;
    prd->addr = (uint32_t)data;
    prd->addr_hi = (uint32_t)(data >> 32);
    prd->count = SECTOR_BYTES - 1u;
    h->dw0 = 1u << 16 | FIS_H2D_DWORDS;
    h->bytes = 0;
    h->table = (uint32_t)table;
    h->table_hi = (uint32_t)(table >> 32);
    if (issue(n) != 0)
        stop("IDENTIFY fallo");
    __asm__ volatile("lfence" : : : "memory");
    for (i = 0; i < SECTOR_BYTES / 2; i++)
        words[i] = (uint16_t)(pool_v[OFF_DATA + 2 * i] | pool_v[OFF_DATA + 2 * i + 1] << 8);
    puts_("AHCI identify");
    field_dec("bytes_transferidos", h->bytes);
    field_dec("bytes_distintos_tras_512", different(OFF_DATA + SECTOR_BYTES, FRAME - SECTOR_BYTES, DATA_BYTE));
    puts_("\n");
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
    port_start((unsigned)disk);
    guards("arranque");
    identify((unsigned)disk, first);
    guards("identify_1");
    identify((unsigned)disk, second);
    guards("identify_2");
    for (i = 0; i < SECTOR_BYTES / 2; i++)
        diff += first[i] != second[i];
    puts_("AHCI identify iguales=");
    kal42_put_dec(diff == 0);
    field_dec("palabras_distintas", diff);
    puts_("\n");
    print_words(first);
    if (port_stop((unsigned)disk) != 0)
        stop("el puerto no se detuvo al cerrar");
    print_port("cierre", (unsigned)disk);
}

int main(void)
{
    struct pci_fn f = {0, 0, 0};

    bi = sel4runtime_bootinfo();
    free_slot = bi->empty.start;
    puts_("AHCI inicio config=" OS2SEL4_CONFIG " seL4=" OS2SEL4_KERNEL_VERSION " ronda=SB1\n");
    tsc_init();
    ram_init();
    pci_io = new_slots(1);
    if (seL4_X86_IOPortControl_Issue(seL4_CapIOPortControl, PCI_ADDRESS, PCI_DATA + 3u, seL4_CapInitThreadCNode, pci_io,
                                     DEPTH) != seL4_NoError)
        stop("puertos de PCI");
    find(&f);
    pool_init();
    prepare(f);
    master_off();
    puts_("AHCI cierre");
    field_hex("comando", pci_read(f, PCI_COMMAND) & 0xFFFFu);
    puts_("\n");
    sleep_ms(10);
    guards("cierre");
    puts_("AHCI fin\n");
    stop("fin");
}
