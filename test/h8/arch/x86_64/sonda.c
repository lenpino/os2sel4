/*
 * H8 R1 probe (Spec H8, R1; D-308, D-309, D-312): a standalone root task
 * that records, on COM2 only, the evidence that the VGA text and PS/2
 * backends need before they are written. It never touches COM1 and never
 * changes the video mode.
 *
 *   1. COM2: reads the UART at 0x2F8 (no writes) and prints the first marker.
 *   2. Video mode left by the boot: Miscellaneous Output, Sequencer, CRTC,
 *      Graphics Controller and Attribute Controller registers (indices are
 *      restored), the BIOS data area bytes, and the screen contents.
 *   3. Device untypeds of bootinfo and the one that covers 0xB8000-0xBFFFF.
 *   4. ACPI: RSDP of the extra bootinfo, RSDT, MADT (IOAPICs and interrupt
 *      source overrides) and FADT (IAPC_BOOT_ARCH).
 *   5. i8042: status and command byte as left by the boot.
 *   6. Pause: waits, by polling, for one key (make and break) so that the
 *      host can capture the boot screen before the pattern is written.
 *   7. Maps the VGA frames, writes a known pattern, reads it back.
 *   8. Scan code set reported by the keyboard (command 0xF0 0x00).
 *   9. IRQ 1 through the IOAPIC pin of the MADT: logs every byte read from
 *      port 0x60 with the IRQ count, forever (the host stops the machine).
 *
 * Every line starts with «H8 ». Values are printed raw; the interpretation
 * is done by the host (scripts/h8r1_comprobar.py) and in the R1 report.
 */

#include <sel4/sel4.h>
#include <sel4runtime.h>
#include <stdint.h>

#include "kal42_boot.h"
#include "sel4arch.h"

#define DEPTH seL4_WordBits

/* Virtual addresses of the probe, above the image of the root task. */
#define VGA_VADDR 0x10000000ul
#define SCRATCH_VADDR 0x10100000ul

#define VGA_BASE 0xB8000ul
#define VGA_END 0xC0000ul
#define VGA_PAGES ((VGA_END - VGA_BASE) >> 12)
#define VGA_COLS 80u
#define VGA_ROWS 25u
#define VGA_BYTES (VGA_COLS * VGA_ROWS * 2u)

#define COM2_BASE 0x2F8u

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
    puts_("H8 detenida motivo=");
    puts_(motivo);
    puts_("\n");
    for (;;)
        seL4_TCB_Suspend(seL4_CapInitThreadTCB);
}

static void error_sel4(const char *que, seL4_Error err)
{
    puts_("H8 error ");
    puts_(que);
    campo_dec("err", (uint64_t)err);
    puts_("\n");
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
/* Frames of device untypeds */

/* Device frames retyped so far: a run of count frames of untyped ut, from
 * frame index first, in slots from slot. */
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

/* Index (from bi->untyped.start) of the untyped that covers paddr, or -1. */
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
    seL4_Word idx;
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
    {
        seL4_Word first = marca[i], count = idx + 1 - marca[i], hecho = 0;
        seL4_CPtr base = libre;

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
/* I/O ports */

static seL4_CPtr puertos(seL4_Word first, seL4_Word last)
{
    seL4_CPtr s = slot_nuevo();
    seL4_Error err = seL4_X86_IOPortControl_Issue(seL4_CapIOPortControl, first, last, seL4_CapInitThreadCNode, s,
                                                  DEPTH);

    if (err != seL4_NoError) {
        puts_("H8 error puertos");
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

/* ------------------------------------------------------------------ */
/* 1. COM2 */

static void com2(void)
{
    seL4_CPtr c = puertos(COM2_BASE, COM2_BASE + 7);

    puts_("H8 com2");
    if (c == 0) {
        puts_(" cap=0\n");
        return;
    }
    /* Reads only: LCR, MCR, LSR, MSR and the scratch register. RBR and IER
     * are not read (RBR would consume a byte). */
    campo_hex("lcr", in8(c, COM2_BASE + 3));
    campo_hex("mcr", in8(c, COM2_BASE + 4));
    campo_hex("lsr", in8(c, COM2_BASE + 5));
    campo_hex("msr", in8(c, COM2_BASE + 6));
    campo_hex("scr", in8(c, COM2_BASE + 7));
    puts_("\n");
}

/* ------------------------------------------------------------------ */
/* 2. Video mode */

static seL4_CPtr vga_io;

static uint8_t indexado(uint16_t idx_port, uint16_t data_port, uint8_t i)
{
    out8(vga_io, idx_port, i);
    return in8(vga_io, data_port);
}

static void lista(const char *nombre, uint16_t idx_port, uint16_t data_port, unsigned n)
{
    uint8_t antes = in8(vga_io, idx_port);
    unsigned i;

    puts_("H8 vga ");
    puts_(nombre);
    puts_(" indice_previo=");
    hex2(antes);
    puts_(" valores=");
    for (i = 0; i < n; i++) {
        if (i)
            puts_(",");
        hex2(indexado(idx_port, data_port, (uint8_t)i));
    }
    out8(vga_io, idx_port, antes);
    puts_("\n");
}

static void controlador_atributos(uint16_t estado1)
{
    uint8_t antes, v;
    unsigned i;

    (void)in8(vga_io, estado1);          /* flip-flop to the index state */
    antes = in8(vga_io, 0x3C0);         /* current index, with bit 5 (PAS) */
    puts_("H8 vga ac indice_previo=");
    hex2(antes);
    puts_(" valores=");
    for (i = 0; i <= 0x14; i++) {
        (void)in8(vga_io, estado1);
        out8(vga_io, 0x3C0, (uint8_t)(i | 0x20)); /* keeps PAS: the screen stays on */
        v = in8(vga_io, 0x3C1);
        if (i)
            puts_(",");
        hex2(v);
    }
    (void)in8(vga_io, estado1);
    out8(vga_io, 0x3C0, antes);
    (void)in8(vga_io, estado1);
    puts_("\n");
}

static void registros_vga(const char *momento)
{
    uint8_t misc;
    uint16_t crtc;

    misc = in8(vga_io, 0x3CC);
    crtc = (misc & 1) ? 0x3D4 : 0x3B4;
    puts_("H8 vga momento=");
    puts_(momento);
    puts_(" misc=");
    hex2(misc);
    campo_hex("crtc_base", crtc);
    puts_("\n");
    lista("seq", 0x3C4, 0x3C5, 5);
    lista("crtc", crtc, (uint16_t)(crtc + 1), 0x19);
    lista("gc", 0x3CE, 0x3CF, 9);
    controlador_atributos((uint16_t)(crtc + 6));
}

static void area_bios(void)
{
    uint8_t b[0x100];

    puts_("H8 bda");
    if (leer_fisica(0x400, b, sizeof b) != 0) {
        puts_(" disponible=0\n");
        return;
    }
    puts_(" disponible=1 com=");
    hex2(b[1]);
    hex2(b[0]);
    puts_(",");
    hex2(b[3]);
    hex2(b[2]);
    puts_(",");
    hex2(b[5]);
    hex2(b[4]);
    puts_(",");
    hex2(b[7]);
    hex2(b[6]);
    puts_(" equipo=");
    hex2(b[0x11]);
    hex2(b[0x10]);
    puts_(" modo_449=");
    hex2(b[0x49]);
    puts_(" columnas_44a=");
    hex2(b[0x4B]);
    hex2(b[0x4A]);
    puts_(" pagina_44c=");
    hex2(b[0x4D]);
    hex2(b[0x4C]);
    puts_(" cursor_450=");
    hex2(b[0x51]);
    hex2(b[0x50]);
    puts_(" forma_460=");
    hex2(b[0x61]);
    hex2(b[0x60]);
    puts_(" crtc_463=");
    hex2(b[0x64]);
    hex2(b[0x63]);
    puts_(" filas_484=");
    hex2(b[0x84]);
    puts_(" alto_485=");
    hex2(b[0x86]);
    hex2(b[0x85]);
    puts_("\n");
}

/* ------------------------------------------------------------------ */
/* 3. Untypeds and the VGA frames */

static void untypeds(void)
{
    seL4_Word i, n = bi->untyped.end - bi->untyped.start, ram = 0, disp = 0;

    for (i = 0; i < n; i++) {
        const seL4_UntypedDesc *d = &bi->untypedList[i];

        if (!d->isDevice) {
            ram++;
            continue;
        }
        disp++;
        puts_("H8 untyped dispositivo");
        campo_dec("cap", bi->untyped.start + i);
        campo_hex("paddr", d->paddr);
        campo_dec("bits", d->sizeBits);
        campo_hex("fin", d->paddr + (1ul << d->sizeBits));
        if (VGA_BASE >= d->paddr && VGA_END <= d->paddr + (1ul << d->sizeBits))
            puts_(" cubre_vga=1");
        puts_("\n");
    }
    puts_("H8 untyped resumen");
    campo_dec("total", n);
    campo_dec("dispositivo", disp);
    campo_dec("ram", ram);
    puts_("\n");
}

static volatile uint8_t *vga;

static int mapear_vga(void)
{
    int disp = 0;
    long i = untyped_de(VGA_BASE, &disp);
    seL4_Word p;

    puts_("H8 vga untyped");
    if (i < 0) {
        puts_(" encontrado=0\n");
        return -1;
    }
    campo_dec("cap", bi->untyped.start + (seL4_Word)i);
    campo_dec("dispositivo", (uint64_t)disp);
    campo_hex("paddr", bi->untypedList[i].paddr);
    campo_dec("bits", bi->untypedList[i].sizeBits);
    puts_("\n");
    if (!disp)
        return -1;
    for (p = 0; p < VGA_PAGES; p++) {
        seL4_CPtr f = frame_fisico(VGA_BASE + (p << 12));
        seL4_X86_Page_GetAddress_t a;
        seL4_Error err;

        if (f == 0) {
            puts_("H8 vga frame faltante\n");
            return -1;
        }
        a = seL4_X86_Page_GetAddress(f);
        /* Uncached: device memory. */
        err = mapear(f, VGA_VADDR + (p << 12), seL4_X86_CacheDisabled);
        puts_("H8 vga frame");
        campo_dec("slot", f);
        campo_hex("paddr", a.paddr);
        campo_hex("vaddr", VGA_VADDR + (p << 12));
        campo_dec("map_err", (uint64_t)err);
        puts_("\n");
        if (a.error != seL4_NoError || a.paddr != VGA_BASE + (p << 12) || err != seL4_NoError)
            return -1;
    }
    vga = (volatile uint8_t *)VGA_VADDR;
    return 0;
}

static uint32_t fnv(const volatile uint8_t *p, unsigned n)
{
    uint32_t h = 2166136261u;
    unsigned i;

    for (i = 0; i < n; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

/* The screen as text, one line per row; bytes outside 0x20-0x7E as «.». */
static void pantalla(const char *momento)
{
    unsigned r, c;

    for (r = 0; r < VGA_ROWS; r++) {
        puts_("H8 pantalla momento=");
        puts_(momento);
        puts_(" fila=");
        hex2(r);
        puts_(" texto=|");
        for (c = 0; c < VGA_COLS; c++) {
            uint8_t ch = vga[(r * VGA_COLS + c) * 2];

            seL4_DebugPutChar(ch >= 0x20 && ch <= 0x7E ? (char)ch : '.');
        }
        puts_("| atr=");
        for (c = 0; c < VGA_COLS; c++)
            hex2(vga[(r * VGA_COLS + c) * 2 + 1]);
        puts_("\n");
    }
    puts_("H8 pantalla momento=");
    puts_(momento);
    campo_hex("fnv", fnv(vga, VGA_BYTES));
    puts_("\n");
}

/* Pattern of R1 (same formula in scripts/h8r1_comprobar.py): row 0 is a
 * title on attribute 0x1F; the other cells have character
 * 0x20 + (7r + c) mod 95 and attribute ((r mod 8) << 4) | (1 + c mod 15). */
static const char titulo[] = "H8 R1 SONDA VGA " OS2SEL4_CONFIG;

static uint8_t patron(unsigned i)
{
    unsigned celda = i / 2, r = celda / VGA_COLS, c = celda % VGA_COLS;

    if (r == 0) {
        if (i & 1)
            return 0x1F;
        return c < sizeof titulo - 1 ? (uint8_t)titulo[c] : ' ';
    }
    if (i & 1)
        return (uint8_t)(((r % 8u) << 4) | (1u + c % 15u));
    return (uint8_t)(0x20u + (7u * r + c) % 95u);
}

static void escribir_patron(void)
{
    unsigned i, distintas = 0;
    uint32_t esperado;
    static uint8_t ref[VGA_BYTES];

    for (i = 0; i < VGA_BYTES; i++) {
        ref[i] = patron(i);
        vga[i] = ref[i];
    }
    for (i = 0; i < VGA_BYTES; i++)
        if (vga[i] != ref[i])
            distintas++;
    esperado = fnv(ref, VGA_BYTES);
    puts_("H8 vga patron escrito");
    campo_hex("fnv_esperado", esperado);
    campo_hex("fnv_leido", fnv(vga, VGA_BYTES));
    campo_dec("bytes_distintos", distintas);
    puts_("\n");
}

/* ------------------------------------------------------------------ */
/* 4. ACPI */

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

static uint8_t tabla[4096];

/* Reads the table at paddr into tabla; returns its length, or 0. */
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

/* GSI of ISA IRQ 1, and the IOAPIC (index in MADT order) and pin. */
static uint32_t irq1_gsi = 1;
static uint16_t irq1_flags;
static int irq1_iso;
static long irq1_ioapic = -1;
static uint32_t irq1_pin;

static void madt(const uint8_t *t, uint32_t len)
{
    uint32_t off = 44;
    uint32_t gsib[8];
    unsigned n_ioapic = 0, k;

    puts_("H8 madt");
    campo_hex("lapic", le32(t + 36));
    campo_hex("flags", le32(t + 40));
    campo_dec("largo", len);
    puts_("\n");
    while (off + 2 <= len) {
        uint8_t tipo = t[off], l = t[off + 1];

        if (l < 2 || off + l > len)
            break;
        puts_("H8 madt entrada");
        campo_dec("tipo", tipo);
        campo_dec("largo", l);
        if (tipo == 1 && l >= 12) {
            campo_dec("ioapic_indice", n_ioapic);
            campo_dec("ioapic_id", t[off + 2]);
            campo_hex("direccion", le32(t + off + 4));
            campo_dec("gsib", le32(t + off + 8));
            if (n_ioapic < 8)
                gsib[n_ioapic] = le32(t + off + 8);
            n_ioapic++;
        } else if (tipo == 2 && l >= 10) {
            campo_dec("bus", t[off + 2]);
            campo_dec("fuente", t[off + 3]);
            campo_dec("gsi", le32(t + off + 4));
            campo_hex("flags", le16(t + off + 8));
            if (t[off + 2] == 0 && t[off + 3] == 1) {
                irq1_iso = 1;
                irq1_gsi = le32(t + off + 4);
                irq1_flags = le16(t + off + 8);
            }
        } else if (tipo == 0 && l >= 8) {
            campo_dec("cpu", t[off + 2]);
            campo_dec("apic_id", t[off + 3]);
            campo_hex("flags", le32(t + off + 4));
        } else if (tipo == 4 && l >= 6) {
            campo_hex("cpu", t[off + 2]);
            campo_hex("flags", le16(t + off + 3));
            campo_dec("lint", t[off + 5]);
        }
        puts_("\n");
        off += l;
    }
    /* The IOAPIC whose base is the highest one not above the GSI. With a
     * single IOAPIC at base 0, the pin is the GSI. */
    for (k = 0; k < n_ioapic && k < 8; k++) {
        if (gsib[k] <= irq1_gsi && (irq1_ioapic < 0 || gsib[k] >= gsib[irq1_ioapic])) {
            irq1_ioapic = (long)k;
            irq1_pin = irq1_gsi - gsib[k];
        }
    }
    puts_("H8 irq1 madt");
    campo_dec("override", (uint64_t)irq1_iso);
    campo_dec("gsi", irq1_gsi);
    campo_hex("flags", irq1_flags);
    campo_dec("ioapic_indice", (uint64_t)irq1_ioapic);
    campo_dec("pin", irq1_pin);
    puts_("\n");
}

static void fadt(const uint8_t *t, uint32_t len)
{
    puts_("H8 fadt");
    campo_dec("revision", t[8]);
    campo_dec("largo", len);
    if (len >= 111)
        campo_hex("iapc_boot_arch", le16(t + 109));
    else
        puts_(" iapc_boot_arch=ausente");
    puts_("\n");
}

static void acpi(void)
{
    const uint8_t *r = rsdp_extra();
    uint32_t rsdt, len, i, n;
    static uint32_t entradas[64];

    if (r == 0) {
        puts_("H8 acpi rsdp=ausente\n");
        return;
    }
    rsdt = le32(r + 16);
    puts_("H8 acpi rsdp revision=");
    dec(r[15]);
    puts_(" oem=");
    for (i = 9; i < 15; i++)
        seL4_DebugPutChar(r[i] >= 0x20 && r[i] <= 0x7E ? (char)r[i] : '.');
    campo_hex("rsdt", rsdt);
    campo_dec("suma_ok", sumar(r, 20) == 0);
    puts_("\n");
    len = leer_tabla(rsdt);
    if (len == 0) {
        puts_("H8 acpi rsdt legible=0\n");
        return;
    }
    n = (len - 36) / 4;
    if (n > 64)
        n = 64;
    for (i = 0; i < n; i++)
        entradas[i] = le32(tabla + 36 + 4 * i);
    for (i = 0; i < n; i++) {
        uint32_t l = leer_tabla(entradas[i]);

        puts_("H8 acpi tabla");
        campo_hex("paddr", entradas[i]);
        if (l == 0) {
            puts_(" legible=0\n");
            continue;
        }
        puts_(" firma=");
        firma(tabla);
        campo_dec("largo", l);
        campo_dec("revision", tabla[8]);
        campo_dec("suma_ok", sumar(tabla, l) == 0);
        puts_("\n");
        if (tabla[0] == 'A' && tabla[1] == 'P' && tabla[2] == 'I' && tabla[3] == 'C')
            madt(tabla, l);
        else if (tabla[0] == 'F' && tabla[1] == 'A' && tabla[2] == 'C' && tabla[3] == 'P')
            fadt(tabla, l);
    }
}

/* ------------------------------------------------------------------ */
/* 5. i8042 */

static seL4_CPtr kbd_dat, kbd_cmd;

#define ESPERA 2000000u

static uint8_t estado8042(void)
{
    return in8(kbd_cmd, 0x64);
}

/* Waits until the input buffer is empty (bit 1 clear). */
static int esperar_entrada(void)
{
    unsigned n;

    for (n = 0; n < ESPERA; n++)
        if (!(estado8042() & 2))
            return 0;
    return -1;
}

/* Waits for a byte in the output buffer (bit 0); returns it or -1. */
static int leer_salida(void)
{
    unsigned n;

    for (n = 0; n < ESPERA; n++)
        if (estado8042() & 1)
            return in8(kbd_dat, 0x60);
    return -1;
}

static void vaciar(const char *momento)
{
    unsigned n = 0;

    while ((estado8042() & 1) && n < 32) {
        uint8_t s = estado8042(), b = in8(kbd_dat, 0x60);

        puts_("H8 i8042 vaciado momento=");
        puts_(momento);
        puts_(" estado=");
        hex2(s);
        puts_(" byte=");
        hex2(b);
        puts_("\n");
        n++;
    }
}

static int leer_comando(void)
{
    if (esperar_entrada() != 0)
        return -1;
    out8(kbd_cmd, 0x64, 0x20);
    return leer_salida();
}

static void i8042_inicial(void)
{
    int cmd;

    kbd_dat = puertos(0x60, 0x60);
    kbd_cmd = puertos(0x64, 0x64);
    if (kbd_dat == 0 || kbd_cmd == 0)
        detener("puertos del i8042");
    puts_("H8 i8042 estado_inicial=");
    hex2(estado8042());
    puts_("\n");
    vaciar("inicial");
    cmd = leer_comando();
    puts_("H8 i8042 comando_inicial=");
    if (cmd < 0)
        puts_("sin_respuesta");
    else
        hex2((uint32_t)cmd);
    puts_("\n");
}

/* Polls until one break code arrives (a byte with bit 7 set other than
 * 0xE0, 0xE1, 0xFA and 0xFE), logging every byte. */
static void pausa(void)
{
    puts_("H8 pausa: pulse una tecla (espacio) para escribir el patron\n");
    for (;;) {
        uint8_t s = estado8042();

        if (s & 1) {
            uint8_t b = in8(kbd_dat, 0x60);

            puts_("H8 sondeo estado=");
            hex2(s);
            puts_(" byte=");
            hex2(b);
            puts_("\n");
            if ((b & 0x80) && b != 0xE0 && b != 0xE1 && b != 0xFA && b != 0xFE)
                return;
        }
    }
}

/* Keyboard command 0xF0 0x00: asks for the current scan code set. */
static void conjunto(void)
{
    int a1, a2, v;

    if (esperar_entrada() != 0) {
        puts_("H8 i8042 conjunto entrada_ocupada=1\n");
        return;
    }
    out8(kbd_dat, 0x60, 0xF0);
    a1 = leer_salida();
    if (esperar_entrada() == 0)
        out8(kbd_dat, 0x60, 0x00);
    a2 = leer_salida();
    v = leer_salida();
    puts_("H8 i8042 conjunto ack1=");
    if (a1 < 0)
        puts_("--");
    else
        hex2((uint32_t)a1);
    puts_(" ack2=");
    if (a2 < 0)
        puts_("--");
    else
        hex2((uint32_t)a2);
    puts_(" valor=");
    if (v < 0)
        puts_("--");
    else
        hex2((uint32_t)v);
    puts_("\n");
    vaciar("conjunto");
}

/* ------------------------------------------------------------------ */
/* 6. IRQ 1 */

static void irq1(void)
{
    seL4_CPtr irq, ntfn;
    seL4_Error err;
    int cmd;
    uint64_t n = 0;

    if (irq1_ioapic < 0) {
        puts_("H8 irq1 sin_ioapic=1; se usa el indice 0 y el pin 1\n");
        irq1_ioapic = 0;
        irq1_pin = 1;
    }
    /* Edge, active high: the ISA default (no override with other flags). */
    irq = slot_nuevo();
    err = seL4_IRQControl_GetIOAPIC(seL4_CapIRQControl, seL4_CapInitThreadCNode, irq, DEPTH, (seL4_Word)irq1_ioapic,
                                    irq1_pin, 0, 0, 1);
    puts_("H8 irq1 get_ioapic");
    campo_dec("ioapic", (uint64_t)irq1_ioapic);
    campo_dec("pin", irq1_pin);
    puts_(" nivel=0 polaridad=0");
    campo_dec("err", (uint64_t)err);
    puts_("\n");
    if (err != seL4_NoError)
        detener("IRQ 1");
    ntfn = objeto_ram(seL4_NotificationObject, 0);
    err = seL4_IRQHandler_SetNotification(irq, ntfn);
    if (err == seL4_NoError)
        err = seL4_IRQHandler_Ack(irq);
    if (err != seL4_NoError) {
        error_sel4("irq1_notificacion", err);
        detener("IRQ 1");
    }
    /* The only initialisation: the keyboard interrupt bit (bit 0) of the
     * command byte, if the boot left it clear. */
    cmd = leer_comando();
    puts_("H8 i8042 comando_antes_irq=");
    if (cmd < 0)
        puts_("sin_respuesta");
    else
        hex2((uint32_t)cmd);
    puts_("\n");
    if (cmd >= 0 && !(cmd & 1)) {
        if (esperar_entrada() == 0)
            out8(kbd_cmd, 0x64, 0x60);
        if (esperar_entrada() == 0)
            out8(kbd_dat, 0x60, (uint8_t)(cmd | 1));
        cmd = leer_comando();
        puts_("H8 i8042 inicializado comando=");
        if (cmd < 0)
            puts_("sin_respuesta");
        else
            hex2((uint32_t)cmd);
        puts_("\n");
    }
    vaciar("antes_irq");
    puts_("H8 teclado listo\n");
    for (;;) {
        seL4_Word badge;
        unsigned k = 0;

        seL4_Wait(ntfn, &badge);
        n++;
        while (k < 16) {
            uint8_t s = estado8042();

            if (!(s & 1))
                break;
            puts_("H8 irq1");
            campo_dec("n", n);
            puts_(" estado=");
            hex2(s);
            puts_(" byte=");
            hex2(in8(kbd_dat, 0x60));
            puts_("\n");
            k++;
        }
        if (k == 0) {
            puts_("H8 irq1");
            campo_dec("n", n);
            puts_(" sin_datos=1\n");
        }
        seL4_IRQHandler_Ack(irq);
    }
}

/* ------------------------------------------------------------------ */

int main(void)
{
    bi = sel4runtime_bootinfo();
    libre = bi->empty.start;
    puts_("H8 inicio config=" OS2SEL4_CONFIG " seL4=" OS2SEL4_KERNEL_VERSION "\n");
    com2();
    ram_init();
    vga_io = puertos(0x3B0, 0x3DF);
    if (vga_io == 0)
        detener("puertos VGA");
    registros_vga("arranque");
    area_bios();
    untypeds();
    if (mapear_vga() != 0)
        detener("VGA no disponible o no mapeable");
    pantalla("arranque");
    acpi();
    i8042_inicial();
    pausa();
    escribir_patron();
    registros_vga("patron");
    conjunto();
    irq1();
    return 0;
}
