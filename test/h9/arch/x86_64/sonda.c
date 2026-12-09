/*
 * H9 R1 probe (Spec H9, R1; D-319, D-324, D-326): a standalone root task
 * that records, on COM2 only, the evidence that the ATA PIO backend of H9a
 * needs before it is written. It never touches COM1.
 *
 *   1. ACPI: RSDP of the extra bootinfo, RSDT and MADT (IOAPICs and every
 *      interrupt source override), and the GSI, IOAPIC, pin, polarity and
 *      trigger of ISA IRQ 14 derived from them.
 *   2. ATA ports 0x1F0-0x1F7 and 0x3F6: status as left by the boot, and
 *      whether a device answers on the primary channel.
 *   3. IRQ 14: the handler is requested with exactly the MADT values and
 *      bound to a badged notification.
 *   4. IDENTIFY DEVICE with the interrupt enabled and with it disabled; the
 *      256 words are printed raw and decoded by the host.
 *   5. Reads (READ SECTORS, 0x20) of the sectors that the host wrote with a
 *      known pattern, checked here, with and without interrupt.
 *   6. Writes (WRITE SECTORS, 0x30, and FLUSH CACHE, 0xE7) of a known
 *      pattern, that the host checks in the image after the machine is
 *      powered off, read back here.
 *   7. Latency of every command, in TSC cycles and ns (D-324).
 *
 * Attribution of the interrupt to the pin (review of the R1 instruction):
 * before every command seL4_Poll checks that nothing is pending; with nIEN =
 * 0 the probe waits for the notification with its badge, reads the status
 * register (which clears INTRQ) and acknowledges the handler; with nIEN = 1
 * (negative control) it waits for BSY to clear on the alternate status and
 * checks with seL4_Poll that no notification arrives. The counters are in
 * the line «H9 irq resumen».
 *
 * Every line starts with «H9 ». The sectors used are fixed: the host pattern
 * in LBA 1024 to 1087, the probe writes in LBA 2048 to 2111, and LBA 0 is
 * only read. Nothing else is written. The pattern formula is the one of
 * scripts/h9_imagen.py.
 */

#include <sel4/sel4.h>
#include <sel4runtime.h>
#include <stdint.h>

#include "kal42_boot.h"
#include "sel4arch.h"

#define DEPTH seL4_WordBits

/* Virtual address of the probe for physical reads, above the root task. */
#define SCRATCH_VADDR 0x10100000ul

/* ATA primary channel (legacy ports). */
#define ATA_DATA 0x1F0u
#define ATA_ERROR 0x1F1u
#define ATA_COUNT 0x1F2u
#define ATA_LBA0 0x1F3u
#define ATA_LBA1 0x1F4u
#define ATA_LBA2 0x1F5u
#define ATA_DRIVE 0x1F6u
#define ATA_STATUS 0x1F7u /* read: status (clears INTRQ); write: command */
#define ATA_CTRL 0x3F6u   /* read: alternate status; write: device control */

#define ST_BSY 0x80u
#define ST_DRDY 0x40u
#define ST_DF 0x20u
#define ST_DRQ 0x08u
#define ST_ERR 0x01u

#define CTL_NIEN 0x02u

#define CMD_READ 0x20u
#define CMD_WRITE 0x30u
#define CMD_FLUSH 0xE7u
#define CMD_IDENTIFY 0xECu

#define SECTOR 512u
#define WORDS (SECTOR / 2u)

/* Sectors of the probe (scripts/h9_imagen.py uses the same values). */
#define LBA_HOST 1024u
#define N_HOST 64u
#define LBA_PROBE 2048u
#define N_PROBE 64u

#define IRQ14_BADGE 0x14u
#define IRQ14_VECTOR 14u

/* Source of the pattern: 0 the host, 1 the probe in A, 2 the probe in B. */
#define SOURCE_A 1u
#define SOURCE_B 2u

/* ------------------------------------------------------------------ */
/* Output */

static void puts_(const char *s)
{
    kal42_puts(s);
}

static void hex2(uint32_t v)
{
    static const char d[] = "0123456789abcdef";

    seL4_DebugPutChar(d[(v >> 4) & 0xF]);
    seL4_DebugPutChar(d[v & 0xF]);
}

static void hex4(uint32_t v)
{
    hex2(v >> 8);
    hex2(v);
}

static void hex(uint64_t v)
{
    kal42_put_hex(v);
}

static void dec(uint64_t v)
{
    kal42_put_dec(v);
}

static void campo_hex(const char *nombre, uint64_t v)
{
    puts_(" ");
    puts_(nombre);
    puts_("=");
    hex(v);
}

static void campo_dec(const char *nombre, uint64_t v)
{
    puts_(" ");
    puts_(nombre);
    puts_("=");
    dec(v);
}

static void detener(const char *motivo) __attribute__((noreturn));
static void detener(const char *motivo)
{
    puts_("H9 detenida motivo=");
    puts_(motivo);
    puts_("\n");
    for (;;)
        seL4_TCB_Suspend(seL4_CapInitThreadTCB);
}

static void error_sel4(const char *que, seL4_Error err)
{
    puts_("H9 error ");
    puts_(que);
    campo_dec("err", (uint64_t)err);
    puts_("\n");
}

/* ------------------------------------------------------------------ */
/* Time */

static uint32_t tsc_mhz;

static uint64_t tsc(void)
{
    uint32_t lo, hi;

    __asm__ volatile("lfence\n\trdtsc" : "=a"(lo), "=d"(hi) : : "memory");
    return ((uint64_t)hi << 32) | lo;
}

static uint64_t ns(uint64_t ciclos)
{
    return tsc_mhz ? ciclos * 1000u / tsc_mhz : 0;
}

/* Limit of every wait on the device: 2 s (or a fixed count of cycles if
 * the boot info has no TSC frequency). */
static uint64_t limite(void)
{
    return tsc() + (tsc_mhz ? (uint64_t)tsc_mhz * 2000000u : 6000000000ull);
}

/* ------------------------------------------------------------------ */
/* Slots and RAM objects */

static seL4_BootInfo *bi;
static seL4_CPtr libre;
static seL4_CPtr ram_ut;

static seL4_CPtr slot_nuevo(void)
{
    if (libre >= bi->empty.end)
        detener("sin ranuras libres");
    return libre++;
}

static void ram_init(void)
{
    seL4_Word i, n = bi->untyped.end - bi->untyped.start;
    uint8_t mejor = 0;

    for (i = 0; i < n; i++) {
        const seL4_UntypedDesc *d = &bi->untypedList[i];

        if (!d->isDevice && d->sizeBits >= 16 && d->sizeBits > mejor) {
            mejor = d->sizeBits;
            ram_ut = bi->untyped.start + i;
        }
    }
    if (mejor == 0)
        detener("sin untyped de RAM");
}

static seL4_CPtr objeto_ram(seL4_Word tipo, seL4_Word bits)
{
    seL4_CPtr s = slot_nuevo();
    seL4_Error err = seL4_Untyped_Retype(ram_ut, tipo, bits, seL4_CapInitThreadCNode, 0, 0, s, 1);

    if (err != seL4_NoError) {
        error_sel4("retype_ram", err);
        detener("retype de RAM");
    }
    return s;
}

/* Maps frame at vaddr in the root VSpace, creating the missing tables. */
static seL4_Error mapear(seL4_CPtr frame, seL4_Word vaddr, seL4_Word attr)
{
    for (;;) {
        seL4_Word tipo;
        seL4_Error err = seL4_X86_Page_Map(frame, seL4_CapInitThreadVSpace, vaddr, seL4_ReadWrite,
                                           (seL4_X86_VMAttributes)attr);

        if (err != seL4_FailedLookup)
            return err;
        sel4arch_table_for_lookup(&tipo);
        err = sel4arch_table_map(tipo, objeto_ram(tipo, 0), seL4_CapInitThreadVSpace, vaddr);
        if (err != seL4_NoError)
            return err;
    }
}

/* ------------------------------------------------------------------ */
/* Frames of device untypeds (for the ACPI tables) */

struct tramo {
    seL4_CPtr ut;
    seL4_Word first;
    seL4_Word count;
    seL4_CPtr slot;
};

#define MAX_TRAMOS 64
#define MAX_FRAMES_UT 4096u
static struct tramo tramos[MAX_TRAMOS];
static unsigned n_tramos;
static seL4_Word marca[CONFIG_MAX_NUM_BOOTINFO_UNTYPED_CAPS];

static long untyped_de(seL4_Word paddr, int *dispositivo)
{
    seL4_Word i, n = bi->untyped.end - bi->untyped.start;

    for (i = 0; i < n; i++) {
        const seL4_UntypedDesc *d = &bi->untypedList[i];

        if (paddr >= d->paddr && paddr - d->paddr < (1ul << d->sizeBits)) {
            *dispositivo = d->isDevice;
            return (long)i;
        }
    }
    return -1;
}

/* Cap of the 4 KB frame at paddr (page aligned) of a device untyped, or 0. */
static seL4_CPtr frame_fisico(seL4_Word paddr)
{
    int disp = 0;
    long i = untyped_de(paddr, &disp);
    seL4_Word idx, first, count, hecho = 0;
    seL4_CPtr base;
    unsigned k;

    if (i < 0 || !disp)
        return 0;
    idx = (paddr - bi->untypedList[i].paddr) >> 12;
    for (k = 0; k < n_tramos; k++) {
        if (tramos[k].ut == bi->untyped.start + (seL4_Word)i && idx >= tramos[k].first &&
            idx < tramos[k].first + tramos[k].count)
            return tramos[k].slot + (idx - tramos[k].first);
    }
    if (idx < marca[i] || idx >= MAX_FRAMES_UT || n_tramos == MAX_TRAMOS)
        return 0;
    /* Retypes every frame from the watermark up to idx, in chunks. */
    first = marca[i];
    count = idx + 1 - marca[i];
    base = libre;
    if (libre + count > bi->empty.end)
        return 0;
    while (hecho < count) {
        seL4_Word c = count - hecho > CONFIG_RETYPE_FAN_OUT_LIMIT ? CONFIG_RETYPE_FAN_OUT_LIMIT : count - hecho;
        seL4_Error err = seL4_Untyped_Retype(bi->untyped.start + (seL4_Word)i, seL4_X86_4K, 0,
                                             seL4_CapInitThreadCNode, 0, 0, base + hecho, c);

        if (err != seL4_NoError) {
            error_sel4("retype_dispositivo", err);
            return 0;
        }
        hecho += c;
    }
    libre += count;
    marca[i] = idx + 1;
    tramos[n_tramos].ut = bi->untyped.start + (seL4_Word)i;
    tramos[n_tramos].first = first;
    tramos[n_tramos].count = count;
    tramos[n_tramos].slot = base;
    n_tramos++;
    return base + count - 1;
}

/* Copies len bytes of physical memory at paddr (device untypeds only).
 * Returns 0, or -1 if a page is not available. */
static int leer_fisica(seL4_Word paddr, void *dst, seL4_Word len)
{
    uint8_t *d = dst;

    while (len > 0) {
        seL4_Word pag = paddr & ~0xFFFul, off = paddr & 0xFFFul;
        seL4_Word n = 0x1000ul - off < len ? 0x1000ul - off : len;
        seL4_CPtr f = frame_fisico(pag);
        const volatile uint8_t *s = (const volatile uint8_t *)(SCRATCH_VADDR + off);
        seL4_Word k;

        if (f == 0 || mapear(f, SCRATCH_VADDR, seL4_X86_Default_VMAttributes) != seL4_NoError)
            return -1;
        for (k = 0; k < n; k++)
            d[k] = s[k];
        seL4_X86_Page_Unmap(f);
        d += n;
        paddr += n;
        len -= n;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* 1. ACPI */

static int sumar(const uint8_t *p, unsigned n)
{
    uint8_t s = 0;

    while (n--)
        s = (uint8_t)(s + *p++);
    return s;
}

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint16_t le16(const uint8_t *p)
{
    return (uint16_t)(p[0] | p[1] << 8);
}

static const uint8_t *rsdp_extra(void)
{
    const uint8_t *p = (const uint8_t *)bi + (1ul << seL4_PageBits);
    seL4_Word off = 0;

    while (off + sizeof(seL4_BootInfoHeader) <= bi->extraLen) {
        const seL4_BootInfoHeader *h = (const seL4_BootInfoHeader *)(p + off);

        if (h->len < sizeof *h || off + h->len > bi->extraLen)
            break;
        if (h->id == SEL4_BOOTINFO_HEADER_X86_ACPI_RSDP && h->len >= sizeof *h + 20)
            return (const uint8_t *)(h + 1);
        off += h->len;
    }
    return 0;
}

static uint32_t tsc_extra(void)
{
    const uint8_t *p = (const uint8_t *)bi + (1ul << seL4_PageBits);
    seL4_Word off = 0;

    while (off + sizeof(seL4_BootInfoHeader) <= bi->extraLen) {
        const seL4_BootInfoHeader *h = (const seL4_BootInfoHeader *)(p + off);

        if (h->len < sizeof *h || off + h->len > bi->extraLen)
            break;
        if (h->id == SEL4_BOOTINFO_HEADER_X86_TSC_FREQ && h->len >= sizeof *h + sizeof(uint32_t))
            return *(const uint32_t *)(h + 1);
        off += h->len;
    }
    return 0;
}

static uint8_t tabla[4096];

static uint32_t leer_tabla(uint32_t paddr)
{
    uint32_t len;

    if (leer_fisica(paddr, tabla, 36) != 0)
        return 0;
    len = le32(tabla + 4);
    if (len < 36 || len > sizeof tabla || leer_fisica(paddr, tabla, len) != 0)
        return 0;
    return len;
}

static void firma(const uint8_t *p)
{
    unsigned i;

    for (i = 0; i < 4; i++)
        seL4_DebugPutChar(p[i] >= 0x20 && p[i] <= 0x7E ? (char)p[i] : '.');
}

/* ISA IRQ 14 as the MADT describes it. Without an override, the GSI is 14
 * and the flags are 0 («conforms to the bus»: ISA is edge, active high). */
static uint32_t irq14_gsi = 14;
static uint16_t irq14_flags;
static int irq14_iso;
static long irq14_ioapic = -1;
static uint32_t irq14_pin;
static seL4_Word irq14_level, irq14_low;

static void madt(const uint8_t *t, uint32_t len)
{
    uint32_t off = 44;
    uint32_t gsib[8];
    unsigned n_ioapic = 0, k;
    uint32_t pol, trig;

    puts_("H9 madt");
    campo_hex("lapic", le32(t + 36));
    campo_hex("flags", le32(t + 40));
    campo_dec("largo", len);
    puts_("\n");
    while (off + 2 <= len) {
        uint8_t tipo = t[off], l = t[off + 1];

        if (l < 2 || off + l > len)
            break;
        if (tipo == 1 && l >= 12) {
            puts_("H9 madt ioapic");
            campo_dec("indice", n_ioapic);
            campo_dec("id", t[off + 2]);
            campo_hex("direccion", le32(t + off + 4));
            campo_dec("gsib", le32(t + off + 8));
            puts_("\n");
            if (n_ioapic < 8)
                gsib[n_ioapic] = le32(t + off + 8);
            n_ioapic++;
        } else if (tipo == 2 && l >= 10) {
            puts_("H9 madt override");
            campo_dec("bus", t[off + 2]);
            campo_dec("fuente", t[off + 3]);
            campo_dec("gsi", le32(t + off + 4));
            campo_hex("flags", le16(t + off + 8));
            puts_("\n");
            if (t[off + 2] == 0 && t[off + 3] == 14) {
                irq14_iso = 1;
                irq14_gsi = le32(t + off + 4);
                irq14_flags = le16(t + off + 8);
            }
        }
        off += l;
    }
    for (k = 0; k < n_ioapic && k < 8; k++) {
        if (gsib[k] <= irq14_gsi && (irq14_ioapic < 0 || gsib[k] >= gsib[irq14_ioapic])) {
            irq14_ioapic = (long)k;
            irq14_pin = irq14_gsi - gsib[k];
        }
    }
    /* MPS INTI flags: bits 1:0 polarity (0 conforms, 1 high, 3 low), bits
     * 3:2 trigger (0 conforms, 1 edge, 3 level). «Conforms» on ISA is
     * active high and edge. Value 2 is reserved: the probe stops. */
    pol = irq14_flags & 3u;
    trig = (irq14_flags >> 2) & 3u;
    puts_("H9 irq14 madt");
    campo_dec("override", (uint64_t)irq14_iso);
    campo_dec("gsi", irq14_gsi);
    campo_hex("flags", irq14_flags);
    campo_dec("ioapic_indice", (uint64_t)irq14_ioapic);
    campo_dec("pin", irq14_pin);
    puts_(pol == 3 ? " polaridad=baja" : pol == 2 ? " polaridad=reservada" : " polaridad=alta");
    puts_(trig == 3 ? " disparo=nivel" : trig == 2 ? " disparo=reservado" : " disparo=flanco");
    puts_("\n");
    if (pol == 2 || trig == 2)
        detener("flags reservados en el override de la IRQ 14");
    irq14_low = pol == 3;
    irq14_level = trig == 3;
}

static void acpi(void)
{
    const uint8_t *r = rsdp_extra();
    uint32_t rsdt, len, i, n;
    static uint32_t entradas[64];

    if (r == 0) {
        puts_("H9 acpi rsdp=ausente\n");
        return;
    }
    rsdt = le32(r + 16);
    puts_("H9 acpi rsdp revision=");
    dec(r[15]);
    campo_hex("rsdt", rsdt);
    campo_dec("suma_ok", sumar(r, 20) == 0);
    puts_("\n");
    len = leer_tabla(rsdt);
    if (len == 0) {
        puts_("H9 acpi rsdt legible=0\n");
        return;
    }
    n = (len - 36) / 4;
    if (n > 64)
        n = 64;
    for (i = 0; i < n; i++)
        entradas[i] = le32(tabla + 36 + 4 * i);
    for (i = 0; i < n; i++) {
        uint32_t l = leer_tabla(entradas[i]);

        if (l == 0)
            continue;
        if (tabla[0] == 'A' && tabla[1] == 'P' && tabla[2] == 'I' && tabla[3] == 'C') {
            puts_("H9 acpi tabla firma=");
            firma(tabla);
            campo_hex("paddr", entradas[i]);
            campo_dec("suma_ok", sumar(tabla, l) == 0);
            puts_("\n");
            madt(tabla, l);
        }
    }
}

/* ------------------------------------------------------------------ */
/* I/O ports */

static seL4_CPtr ata_io, ctl_io;

static seL4_CPtr puertos(seL4_Word first, seL4_Word last)
{
    seL4_CPtr s = slot_nuevo();
    seL4_Error err = seL4_X86_IOPortControl_Issue(seL4_CapIOPortControl, first, last, seL4_CapInitThreadCNode, s,
                                                  DEPTH);

    if (err != seL4_NoError) {
        puts_("H9 error puertos");
        campo_hex("primero", first);
        campo_hex("ultimo", last);
        campo_dec("err", (uint64_t)err);
        puts_("\n");
        return 0;
    }
    return s;
}

static uint8_t in8(seL4_CPtr cap, uint16_t port)
{
    seL4_X86_IOPort_In8_t r = seL4_X86_IOPort_In8(cap, port);

    return r.error == seL4_NoError ? r.result : 0xFF;
}

static void out8(seL4_CPtr cap, uint16_t port, uint8_t v)
{
    seL4_X86_IOPort_Out8(cap, port, v);
}

static uint16_t in16(uint16_t port)
{
    seL4_X86_IOPort_In16_t r = seL4_X86_IOPort_In16(ata_io, port);

    return r.error == seL4_NoError ? r.result : 0xFFFF;
}

static void out16(uint16_t port, uint16_t v)
{
    seL4_X86_IOPort_Out16(ata_io, port, v);
}

static uint8_t alt_status(void)
{
    return in8(ctl_io, ATA_CTRL);
}

static uint8_t status(void)
{
    return in8(ata_io, ATA_STATUS);
}

/* The 400 ns after a write of the drive or command register: four reads of
 * the alternate status (ATA convention; each one takes over 100 ns). */
static void pausa400(void)
{
    unsigned i;

    for (i = 0; i < 4; i++)
        (void)alt_status();
}

/* Waits until BSY is clear (alternate status, which does not clear INTRQ).
 * Returns the status, or -1 on timeout. */
static int esperar_bsy(void)
{
    uint64_t fin = limite();

    for (;;) {
        uint8_t s = alt_status();

        if (!(s & ST_BSY))
            return s;
        if (tsc() > fin)
            return -1;
    }
}

/* Waits until BSY is clear and DRQ is set; returns the status or -1. */
static int esperar_drq(void)
{
    uint64_t fin = limite();

    for (;;) {
        uint8_t s = alt_status();

        if (!(s & ST_BSY) && (s & (ST_DRQ | ST_ERR | ST_DF)))
            return s;
        if (tsc() > fin)
            return -1;
    }
}

/* ------------------------------------------------------------------ */
/* 3. IRQ 14 */

static seL4_CPtr irq14, ntfn;

struct contadores {
    uint64_t con_irq;        /* commands sent with nIEN = 0 */
    uint64_t esperadas;      /* notifications waited for (one per data block or completion) */
    uint64_t recibidas;      /* notifications received with the badge of IRQ 14 */
    uint64_t badge_otro;     /* notifications with another badge */
    uint64_t sin_irq;        /* commands sent with nIEN = 1 (negative control) */
    uint64_t negativas_con;  /* negative commands after which a notification was pending */
    uint64_t pendientes;     /* notifications pending before a command */
};

static struct contadores c;

static void irq14_init(void)
{
    seL4_CPtr base, minted;
    seL4_Error err;

    if (irq14_ioapic < 0) {
        puts_("H9 irq14 sin_ioapic=1\n");
        detener("sin IOAPIC para la IRQ 14");
    }
    irq14 = slot_nuevo();
    err = seL4_IRQControl_GetIOAPIC(seL4_CapIRQControl, seL4_CapInitThreadCNode, irq14, DEPTH,
                                    (seL4_Word)irq14_ioapic, irq14_pin, irq14_level, irq14_low, IRQ14_VECTOR);
    puts_("H9 irq14 get_ioapic");
    campo_dec("ioapic", (uint64_t)irq14_ioapic);
    campo_dec("pin", irq14_pin);
    campo_dec("nivel", irq14_level);
    campo_dec("polaridad_baja", irq14_low);
    campo_dec("vector", IRQ14_VECTOR);
    campo_dec("err", (uint64_t)err);
    puts_("\n");
    if (err != seL4_NoError)
        detener("IRQ 14");
    base = objeto_ram(seL4_NotificationObject, 0);
    minted = slot_nuevo();
    err = seL4_CNode_Mint(seL4_CapInitThreadCNode, minted, DEPTH, seL4_CapInitThreadCNode, base, DEPTH, seL4_AllRights,
                          IRQ14_BADGE);
    if (err == seL4_NoError)
        err = seL4_IRQHandler_SetNotification(irq14, minted);
    if (err == seL4_NoError)
        err = seL4_IRQHandler_Ack(irq14);
    if (err != seL4_NoError) {
        error_sel4("irq14_notificacion", err);
        detener("IRQ 14");
    }
    ntfn = base;
    puts_("H9 irq14 lista");
    campo_hex("badge", IRQ14_BADGE);
    puts_("\n");
}

/* Step 2: nothing may be pending before a command. Returns the badge seen
 * (0 if none). */
static seL4_Word sin_pendientes(const char *antes_de)
{
    seL4_Word badge = 0;

    seL4_Poll(ntfn, &badge);
    if (badge != 0) {
        c.pendientes++;
        puts_("H9 irq pendiente antes_de=");
        puts_(antes_de);
        campo_hex("badge", badge);
        puts_("\n");
    }
    return badge;
}

/* Step 3: waits for the notification of one block or completion, then reads
 * the status register (which clears INTRQ) and acknowledges the handler.
 * Returns the status. */
static uint8_t esperar_irq(void)
{
    seL4_Word badge = 0;
    uint8_t s;

    c.esperadas++;
    seL4_Wait(ntfn, &badge);
    if (badge == IRQ14_BADGE)
        c.recibidas++;
    else
        c.badge_otro++;
    s = status();
    seL4_IRQHandler_Ack(irq14);
    return s;
}

/* Step 4: after a command with nIEN = 1 and BSY clear, a notification must
 * not be pending. The probe waits about 1 ms more before polling. Returns
 * the cycles spent here, which the latency does not include. */
static uint64_t comprobar_negativo(void)
{
    seL4_Word badge = 0;
    uint64_t t0 = tsc();
    uint64_t fin = t0 + (tsc_mhz ? (uint64_t)tsc_mhz * 1000u : 3000000u);

    while (tsc() < fin)
        ;
    seL4_Poll(ntfn, &badge);
    if (badge != 0) {
        c.negativas_con++;
        puts_("H9 irq negativo notificacion=1");
        campo_hex("badge", badge);
        puts_("\n");
        seL4_IRQHandler_Ack(irq14);
    }
    return tsc() - t0;
}

static void interrupcion(int habilitada)
{
    out8(ctl_io, ATA_CTRL, habilitada ? 0x00 : CTL_NIEN);
}

/* ------------------------------------------------------------------ */
/* Commands */

static uint16_t buf[WORDS];

/* Latency of one command, in TSC cycles: the wait for the device (from the
 * write of the command to the interrupt or the status, minus the negative
 * check), the data transfer by the data port, and, for a write, the wait
 * for the completion after the data. */
struct tiempo {
    uint64_t espera;
    uint64_t datos;
    uint64_t fin;
};

static void seleccionar_lba(uint32_t lba, uint8_t count)
{
    out8(ata_io, ATA_DRIVE, (uint8_t)(0xE0u | ((lba >> 24) & 0x0Fu)));
    pausa400();
    out8(ata_io, ATA_COUNT, count);
    out8(ata_io, ATA_LBA0, (uint8_t)lba);
    out8(ata_io, ATA_LBA1, (uint8_t)(lba >> 8));
    out8(ata_io, ATA_LBA2, (uint8_t)(lba >> 16));
}

static void leer_datos(void)
{
    unsigned i;

    for (i = 0; i < WORDS; i++)
        buf[i] = in16(ATA_DATA);
}

static void escribir_datos(void)
{
    unsigned i;

    for (i = 0; i < WORDS; i++)
        out16(ATA_DATA, buf[i]);
}

static void fallo(const char *que, uint32_t lba, int s)
{
    puts_("H9 fallo ");
    puts_(que);
    campo_dec("lba", lba);
    if (s < 0) {
        puts_(" estado=tiempo");
    } else {
        puts_(" estado=");
        hex2((uint32_t)s);
        puts_(" error=");
        hex2(in8(ata_io, ATA_ERROR));
    }
    puts_("\n");
}

/* One command with no data, or one block in. Returns 0 if the status is
 * good and, with data, the block is in buf; the parts of the latency are in
 * *t. */
static int comando(uint8_t cmd, uint32_t lba, int con_irq, int con_datos, struct tiempo *t)
{
    uint64_t t0, t1, neg = 0;
    int s;

    sin_pendientes(con_irq ? "comando_irq" : "comando_sondeo");
    interrupcion(con_irq);
    if (cmd == CMD_IDENTIFY) {
        out8(ata_io, ATA_DRIVE, 0xA0);
        pausa400();
    } else {
        seleccionar_lba(lba, 1);
    }
    t0 = tsc();
    out8(ata_io, ATA_STATUS, cmd);
    pausa400();
    if (con_irq) {
        c.con_irq++;
        s = esperar_irq();
    } else {
        c.sin_irq++;
        s = con_datos ? esperar_drq() : esperar_bsy();
        if (s >= 0)
            neg = comprobar_negativo();
        if (s >= 0)
            s = status(); /* clears the pending interrupt of the device */
    }
    t1 = tsc();
    if (s < 0 || (s & (ST_ERR | ST_DF)) || (con_datos && !(s & ST_DRQ))) {
        fallo(cmd == CMD_IDENTIFY ? "identify" : cmd == CMD_READ ? "lectura" : "flush", lba, s);
        return -1;
    }
    if (con_datos)
        leer_datos();
    t->espera = t1 - t0 - neg;
    t->datos = tsc() - t1;
    t->fin = 0;
    return 0;
}

/* WRITE SECTORS of one sector from buf; the parts of the latency are in *t
 * (espera: command to DRQ; datos: the 256 words; fin: data to completion,
 * by interrupt or BSY clear). */
static int escribir(uint32_t lba, int con_irq, struct tiempo *t)
{
    uint64_t t0, t1, t2, neg = 0;
    int s;

    sin_pendientes(con_irq ? "escritura_irq" : "escritura_sondeo");
    interrupcion(con_irq);
    seleccionar_lba(lba, 1);
    t0 = tsc();
    out8(ata_io, ATA_STATUS, CMD_WRITE);
    pausa400();
    s = esperar_drq();
    t1 = tsc();
    if (s < 0 || (s & (ST_ERR | ST_DF)) || !(s & ST_DRQ)) {
        fallo("escritura_drq", lba, s);
        return -1;
    }
    escribir_datos();
    t2 = tsc();
    if (con_irq) {
        c.con_irq++;
        s = esperar_irq();
    } else {
        c.sin_irq++;
        s = esperar_bsy();
        if (s >= 0)
            neg = comprobar_negativo();
        if (s >= 0)
            s = status();
    }
    if (s < 0 || (s & (ST_ERR | ST_DF | ST_DRQ))) {
        fallo("escritura", lba, s);
        return -1;
    }
    t->espera = t1 - t0;
    t->datos = t2 - t1;
    t->fin = tsc() - t2 - neg;
    return 0;
}

static void medida(const char *que, uint32_t lba, const struct tiempo *t)
{
    uint64_t total = t->espera + t->datos + t->fin;

    puts_("H9 med ");
    puts_(que);
    campo_dec("lba", lba);
    campo_dec("ciclos", total);
    campo_dec("ns", ns(total));
    campo_dec("espera_ns", ns(t->espera));
    campo_dec("datos_ns", ns(t->datos));
    campo_dec("fin_ns", ns(t->fin));
    puts_("\n");
}

/* ------------------------------------------------------------------ */
/* Patterns (scripts/h9_imagen.py) */

static uint8_t patron(uint32_t lba, unsigned j, unsigned fuente)
{
    static const char tag[8] = {'O', 'S', '2', 'S', 'E', 'L', '4', 'H'};

    if (j < 8)
        return (uint8_t)tag[j];
    if (j == 8)
        return '9';
    if (j == 9)
        return (uint8_t)fuente;
    if (j >= 10 && j < 14)
        return (uint8_t)(lba >> (8 * (j - 10)));
    return (uint8_t)(j * 7u + lba * 13u + fuente * 101u);
}

static unsigned distintos(uint32_t lba, unsigned fuente)
{
    const uint8_t *b = (const uint8_t *)buf;
    unsigned j, n = 0;

    for (j = 0; j < SECTOR; j++)
        n += b[j] != patron(lba, j, fuente);
    return n;
}

static void llenar(uint32_t lba, unsigned fuente)
{
    uint8_t *b = (uint8_t *)buf;
    unsigned j;

    for (j = 0; j < SECTOR; j++)
        b[j] = patron(lba, j, fuente);
}

static uint32_t fnv(void)
{
    const uint8_t *b = (const uint8_t *)buf;
    uint32_t h = 2166136261u;
    unsigned j;

    for (j = 0; j < SECTOR; j++)
        h = (h ^ b[j]) * 16777619u;
    return h;
}

/* ------------------------------------------------------------------ */
/* 2. and 4. The device */

static void estado_inicial(void)
{
    uint8_t alt = alt_status();

    puts_("H9 ata arranque alt_estado=");
    hex2(alt);
    puts_(" conteo=");
    hex2(in8(ata_io, ATA_COUNT));
    puts_(" lba0=");
    hex2(in8(ata_io, ATA_LBA0));
    puts_(" lba1=");
    hex2(in8(ata_io, ATA_LBA1));
    puts_(" lba2=");
    hex2(in8(ata_io, ATA_LBA2));
    puts_(" unidad=");
    hex2(in8(ata_io, ATA_DRIVE));
    puts_("\n");
    if (alt == 0xFF)
        detener("canal primario flotante (0xFF): no hay dispositivo IDE");
    /* nIEN = 1 until the handler exists; master selected. */
    interrupcion(0);
    out8(ata_io, ATA_DRIVE, 0xA0);
    pausa400();
    puts_("H9 ata seleccion estado=");
    hex2(status());
    puts_("\n");
}

static void imprimir_identify(const char *modo)
{
    unsigned i, k;

    for (i = 0; i < WORDS; i += 16) {
        puts_("H9 identify ");
        puts_(modo);
        campo_dec("desde", i);
        puts_(" palabras=");
        for (k = 0; k < 16; k++) {
            hex4(buf[i + k]);
            if (k != 15)
                seL4_DebugPutChar(' ');
        }
        puts_("\n");
    }
}

static int identify(void)
{
    static uint16_t primero[WORDS];
    struct tiempo t;
    unsigned i, distintas = 0;

    if (comando(CMD_IDENTIFY, 0, 1, 1, &t) != 0)
        return -1;
    medida("identify irq", 0, &t);
    imprimir_identify("irq");
    for (i = 0; i < WORDS; i++)
        primero[i] = buf[i];
    if (comando(CMD_IDENTIFY, 0, 0, 1, &t) != 0)
        return -1;
    medida("identify sondeo", 0, &t);
    for (i = 0; i < WORDS; i++)
        distintas += primero[i] != buf[i];
    puts_("H9 identify iguales=");
    dec(distintas == 0);
    campo_dec("palabras_distintas", distintas);
    puts_("\n");
    return 0;
}

/* 5. Reads of the host pattern. */
static void lecturas(void)
{
    unsigned i, malos = 0, modo;
    struct tiempo t;

    for (modo = 0; modo < 2; modo++) {
        for (i = 0; i < N_HOST; i++) {
            uint32_t lba = LBA_HOST + i;

            if (comando(CMD_READ, lba, modo == 0, 1, &t) != 0)
                detener("lectura");
            medida(modo == 0 ? "lectura irq" : "lectura sondeo", lba, &t);
            if (distintos(lba, 0) != 0) {
                malos++;
                puts_("H9 lectura patron_distinto");
                campo_dec("lba", lba);
                campo_dec("bytes", distintos(lba, 0));
                puts_("\n");
            }
        }
    }
    puts_("H9 lectura anfitrion sectores=");
    dec(2 * N_HOST);
    campo_dec("distintos", malos);
    puts_("\n");
    if (comando(CMD_READ, 0, 0, 1, &t) != 0)
        detener("lectura del sector 0");
    puts_("H9 lectura lba=0");
    campo_hex("fnv", fnv());
    puts_(" firma55aa=");
    dec(((const uint8_t *)buf)[510] == 0x55 && ((const uint8_t *)buf)[511] == 0xAA);
    puts_("\n");
}

/* 6. Writes: 2048-2079 with interrupt, 2080-2095 polling, 2096-2111 with
 * interrupt and a FLUSH CACHE after each one; a final FLUSH CACHE; then
 * every written sector is read back. */
static void escrituras(unsigned fuente)
{
    unsigned i, malos = 0;
    struct tiempo t;

    for (i = 0; i < N_PROBE; i++) {
        uint32_t lba = LBA_PROBE + i;
        int con_irq = i < 32 || i >= 48;

        llenar(lba, fuente);
        if (escribir(lba, con_irq, &t) != 0)
            detener("escritura");
        medida(con_irq ? "escritura irq" : "escritura sondeo", lba, &t);
        if (i >= 48) {
            struct tiempo tf, suma;

            if (comando(CMD_FLUSH, 0, 1, 0, &tf) != 0)
                detener("flush");
            medida("flush irq", lba, &tf);
            suma.espera = t.espera;
            suma.datos = t.datos;
            suma.fin = t.fin + tf.espera;
            medida("escritura_y_flush irq", lba, &suma);
        }
    }
    if (comando(CMD_FLUSH, 0, 1, 0, &t) != 0)
        detener("flush final");
    medida("flush final", 0, &t);
    for (i = 0; i < N_PROBE; i++) {
        uint32_t lba = LBA_PROBE + i;

        if (comando(CMD_READ, lba, 0, 1, &t) != 0)
            detener("relectura");
        if (distintos(lba, fuente) != 0)
            malos++;
    }
    puts_("H9 escritura sectores=");
    dec(N_PROBE);
    campo_dec("fuente", fuente);
    campo_dec("relectura_distintos", malos);
    puts_("\n");
}

/* ------------------------------------------------------------------ */

int main(void)
{
    unsigned fuente;

    bi = sel4runtime_bootinfo();
    libre = bi->empty.start;
    puts_("H9 inicio config=" OS2SEL4_CONFIG " seL4=" OS2SEL4_KERNEL_VERSION "\n");
    tsc_mhz = tsc_extra();
    fuente = OS2SEL4_CONFIG[0] == 'B' ? SOURCE_B : SOURCE_A;
    puts_("H9 reloj");
    campo_dec("tsc_mhz", tsc_mhz);
    campo_dec("fuente", fuente);
    puts_("\n");
    ram_init();
    acpi();
    ata_io = puertos(ATA_DATA, ATA_STATUS);
    ctl_io = puertos(ATA_CTRL, ATA_CTRL);
    if (ata_io == 0 || ctl_io == 0)
        detener("puertos ATA");
    estado_inicial();
    irq14_init();
    if (identify() != 0)
        detener("IDENTIFY");
    lecturas();
    escrituras(fuente);
    interrupcion(0);
    sin_pendientes("fin");
    puts_("H9 irq resumen");
    campo_dec("con_irq", c.con_irq);
    campo_dec("esperadas", c.esperadas);
    campo_dec("recibidas", c.recibidas);
    campo_dec("badge_otro", c.badge_otro);
    campo_dec("sin_irq", c.sin_irq);
    campo_dec("negativas_con_notificacion", c.negativas_con);
    campo_dec("pendientes_antes", c.pendientes);
    puts_("\n");
    puts_("H9 fin\n");
    detener("fin");
}
