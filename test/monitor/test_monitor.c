/*
 * Host tests of the monitor (Spec S4, R3 and R4): GDT descriptors (D-88) and
 * initial VMCS values (D-87), compared with values written by hand from the
 * Intel SDM, and classification of the exits (D-89). Since Spec S10 (R2 and
 * R3), the paging registers of every thread (D-205), the address of a #PF and
 * the directory and table of D-205. Since Spec H6b (R5), the frame of a
 * 16-bit VMCALL and the log lines with a CS that is not the flat code.
 * Since Spec H7b (R1, implementation decision 2), the loading of a
 * CONTEXTRECORD (contexto.c): rejection by selector, normalization of
 * EFLAGS and the parts of ContextFlags.
 */

#include <string.h>

#include "contexto.h"
#include "marco.h"
#include "cs16.h"
#include "gdt.h"
#include "ldt.h"
#include "paginacion.h"
#include "salidas.h"
#include "vmcs.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

/* --- GDT (D-88) --------------------------------------------------------------- */

static uint64_t gdt[GDT_ENTRADAS];

static void descriptores(void)
{
    /* Flat code: base 0, limit 0xFFFFF with G, D, P, DPL 3, read code accessed. */
    CHECK_EQ(gdt_descriptor(0, 0xFFFFF, 0xFB, 0xC), 0x00CFFB000000FFFFull);
    CHECK_EQ(gdt_descriptor(0, 0xFFFFF, 0xF3, 0xC), 0x00CFF3000000FFFFull);
    CHECK_EQ(gdt_descriptor(0x12345678u, 0x30, 0xF3, 0x4), 0x1240F33456780030ull);
}

static void gdt_del_hilo(void)
{
    uint32_t i, distintas = 0;

    memset(gdt, 0xEE, sizeof gdt);
    gdt_llenar(gdt, 0x20000);
    CHECK_EQ(gdt[11], 0x00CFFB000000FFFFull);   /* 0x5B */
    CHECK_EQ(gdt[10], 0x00CFF3000000FFFFull);   /* 0x53 */
    CHECK_EQ(gdt[673], 0x0040F30200000030ull);  /* 0x150B: base 0x20000, limit 0x30, no G */
    CHECK_EQ(gdt[0x2A5], 0xFF0082FF0000FFFFull); /* SEL_LDT 0x1528 (D-278): base 0xFFFF0000, limit 0xFFFF, LDT */
    CHECK_EQ(gdt[5], 0);
    CHECK_EQ(gdt[1], 0);                        /* TR 0x08: only in the VMCS */
    CHECK_EQ(gdt[0], 0);
    for (i = 0; i < GDT_ENTRADAS; i++)
        distintas += gdt[i] != 0;
    CHECK_EQ(distintas, 4);
    /* Accessed bit (D-15) in all three: bit 40. */
    CHECK(gdt[11] >> 40 & 1);
    CHECK(gdt[10] >> 40 & 1);
    CHECK(gdt[673] >> 40 & 1);
    CHECK_EQ(gdt_base(1), 0xF0002000u);
    CHECK_EQ(gdt_base(15), 0xF001E000u);
    CHECK_EQ(sizeof gdt, 0x2000);
}

/* --- LDT of the process (Spec H6b, R3; D-275) ----------------------------------------- */

static uint64_t tabla_ldt[LDT_ENTRADAS];
static int cedidas;

static void ceder(void)
{
    cedidas++;
}

static void nueva_ldt(struct ldt *l)
{
    memset(l, 0, sizeof *l);
    memset(tabla_ldt, 0, sizeof tabla_ldt);
    l->ldt_ventana = tabla_ldt;
    l->ceder = ceder;
}

static uint32_t no_vacias(void)
{
    uint32_t i, n = 0;

    for (i = 0; i < LDT_ENTRADAS; i++)
        n += tabla_ldt[i] != 0;
    return n;
}

/* Descriptor fields: limit, base, access byte and the high nibble (G, D/B, L, AVL). */
static uint32_t limite_de(uint64_t d)
{
    return (uint32_t)(d & 0xFFFFu) | (uint32_t)(d >> 48 & 0xFu) << 16;
}

static uint32_t base_de(uint64_t d)
{
    return (uint32_t)(d >> 16 & 0xFFFFFFu) | (uint32_t)(d >> 56) << 24;
}

/* D-279 (1): the reader of the LDT and the range of a 16:16 pointer (Spec H6b, R6). */
static void ldt_lector(void)
{
    struct ldt l;
    uint32_t lin = 0;
    uint64_t d;

    nueva_ldt(&l);
    ldt_publicar(&l, 0x30000, 0x1800, LDT_DATOS);      /* limit 0x1FFF (committed size) */
    ldt_publicar(&l, 0x40000, 0x100, LDT_LECTURA);
    ldt_publicar(&l, 0x50000, 0x10000, LDT_CODIGO);
    CHECK_EQ(ldt_leer(&l, 0x1F), tabla_ldt[3]);        /* (0x30000 >> 13) | 7 */
    CHECK_EQ(ldt_leer(&l, 0x1C), tabla_ldt[3]);        /* the RPL does not count */
    CHECK_EQ(ldt_leer(&l, 0x18), 0);                   /* TI = 0: a GDT selector */
    CHECK_EQ(ldt_leer(&l, 0x27), tabla_ldt[4]);
    CHECK_EQ(ldt_leer(&l, 0xFFFF), 0);                 /* last entry, empty */
    CHECK_EQ(ldt_leer(&l, 0x2F), tabla_ldt[5]);
    /* Data: from the offset to the limit, read and write. */
    d = ldt_leer(&l, 0x1F);
    CHECK_EQ(ldt_alcance(d, 0, 0, &lin), 0x2000u);
    CHECK_EQ(lin, 0x30000u);
    CHECK_EQ(ldt_alcance(d, 0x1FFF, 1, &lin), 1u);
    CHECK_EQ(lin, 0x31FFFu);
    CHECK_EQ(ldt_alcance(d, 0x2000, 0, &lin), 0);
    CHECK_EQ(ldt_alcance(d, 0xFFFF, 0, &lin), 0);
    /* Only the 16 bits of the offset count. */
    CHECK_EQ(ldt_alcance(d, 0x50010, 0, &lin), 0x1FF0u);
    CHECK_EQ(lin, 0x30010u);
    /* Read-only data: read yes, write no. */
    d = ldt_leer(&l, 0x27);
    CHECK_EQ(ldt_alcance(d, 0x10, 0, &lin), 0xFF0u);
    CHECK_EQ(ldt_alcance(d, 0x10, 1, &lin), 0);
    /* Readable code: read yes, write no. */
    d = ldt_leer(&l, 0x2F);
    CHECK_EQ(ldt_alcance(d, 0xFFFF, 0, &lin), 1u);
    CHECK_EQ(lin, 0x5FFFFu);
    CHECK_EQ(ldt_alcance(d, 0, 1, &lin), 0);
    /* No descriptor, not present, a system descriptor, execute-only code. */
    CHECK_EQ(ldt_alcance(0, 0, 0, &lin), 0);
    CHECK_EQ(ldt_alcance(ldt_descriptor(3, 0x30000, 0x100, 0x73), 0, 0, &lin), 0);   /* P = 0 */
    CHECK_EQ(ldt_alcance(ldt_descriptor(3, 0x30000, 0x100, 0xE2), 0, 0, &lin), 0);   /* LDT descriptor */
    CHECK_EQ(ldt_alcance(ldt_descriptor(3, 0x30000, 0x100, 0xF9), 0, 0, &lin), 0);   /* execute only */
    /* Expand-down data with B clear: limit + 1 to 0xFFFF. */
    d = ldt_descriptor(3, 0x30000, 0x1000, 0xF7);
    CHECK_EQ(ldt_alcance(d, 0x0FFF, 0, &lin), 0);
    CHECK_EQ(ldt_alcance(d, 0x1000, 1, &lin), 0xF000u);
    CHECK_EQ(lin, 0x31000u);
    /* Granularity: a limit in pages. */
    d = ldt_descriptor(3, 0x30000, 0x2000, 0xF3) | 1ull << 55;   /* limit 0x1FFF, G: 0x1FFFFFF */
    CHECK_EQ(ldt_alcance(d, 0xFFFF, 0, &lin), 0x1FF0001u);
    /* Release and read: after ldt_retirar the selector has no descriptor. */
    ldt_retirar(&l, 0x30000, 0x1800);
    CHECK_EQ(ldt_alcance(ldt_leer(&l, 0x1F), 0, 0, &lin), 0);
}

static void ldt_descriptores(void)
{
    uint32_t p, u;

    /* D-275 (3) and (5): access bytes with A set. */
    CHECK_EQ(ldt_acceso(LDT_DATOS), 0xF3u);
    CHECK_EQ(ldt_acceso(LDT_LECTURA), 0xF1u);
    CHECK_EQ(ldt_acceso(LDT_CODIGO), 0xFBu);
    /* D-275 (2): an object of 5 bytes has limit 4; base = index × 64 KB; D, B and G are 0. */
    CHECK_EQ(ldt_descriptor(3, 0x30000, 5, 0xF3), 0x0000F30300000004ull);
    /* 0x9000 bytes: limit 0x8FFF (LDT2). */
    CHECK_EQ(limite_de(ldt_descriptor(3, 0x30000, 0x9000, 0xF3)), 0x8FFFu);
    /* Three tiles: full, full and 0x10 bytes. */
    CHECK_EQ(limite_de(ldt_descriptor(0x100, 0x1000000, 0x20010, 0xF3)), 0xFFFFu);
    CHECK_EQ(limite_de(ldt_descriptor(0x101, 0x1000000, 0x20010, 0xF3)), 0xFFFFu);
    CHECK_EQ(limite_de(ldt_descriptor(0x102, 0x1000000, 0x20010, 0xF3)), 0x000Fu);
    CHECK_EQ(base_de(ldt_descriptor(0x102, 0x1000000, 0x20010, 0xF3)), 0x1020000u);
    CHECK_EQ(ldt_descriptor(0x102, 0x1000000, 0x20010, 0xF3) >> 52 & 0xFu, 0);
    /* Base high byte: tile 0x1FFF is at 0x1FFF0000. */
    CHECK_EQ(base_de(ldt_descriptor(0x1FFF, 0x1FFF0000, 0x10000, 0xF1)), 0x1FFF0000u);
    /* An object that does not start on a tile: the limit counts from the tile base. */
    CHECK_EQ(limite_de(ldt_descriptor(2, 0x20100, 0x100, 0xF3)), 0x1FFu);
    /* Selector 0x0007 (D-275, 4): tile 0, read-only data, limit 0xFFFF. */
    CHECK_EQ(ldt_descriptor(0, 0, 0x10000, 0xF1), 0x0000F1000000FFFFull);
    /* Tiles: only below 512 MB. */
    CHECK(ldt_tiles(0x1FFF0000, 0x20000, &p, &u) && p == 0x1FFF && u == 0x1FFF);
    CHECK(!ldt_tiles(0x20000000, 0x1000, &p, &u));
    CHECK(!ldt_tiles(0x30000, 0, &p, &u));
}

static void ldt_franjas(void)
{
    struct ldt l;
    uint32_t i;

    /* An object across the boundary of two pages of the LDT (32 MB, 512 descriptors). */
    nueva_ldt(&l);
    ldt_publicar(&l, 0x01FF0000, 0x20000, LDT_DATOS);
    CHECK_EQ(no_vacias(), 2);
    CHECK_EQ(base_de(tabla_ldt[LDT_POR_PAGINA - 1]), 0x01FF0000u);
    CHECK_EQ(base_de(tabla_ldt[LDT_POR_PAGINA]), 0x02000000u);
    /* A large object: 64 MB of tiles, then retired; the neighbours stay. */
    ldt_publicar(&l, 0x04000000, 0x04000000, LDT_LECTURA);
    CHECK_EQ(no_vacias(), 2 + 1024);
    for (i = 0x400; i < 0x800; i++)
        CHECK_EQ(tabla_ldt[i] >> 40 & 0xFFu, 0xF1u);
    ldt_retirar(&l, 0x04000000, 0x04000000);
    CHECK_EQ(no_vacias(), 2);
    ldt_retirar(&l, 0x01FF0000, 0x20000);
    CHECK_EQ(no_vacias(), 0);
    /* D-278 (1): DosAllocMem of 5000 bytes has the limit of its committed 0x2000; 4096 keeps 0xFFF. */
    ldt_publicar(&l, 0x00100000, 5000, LDT_DATOS);
    CHECK_EQ(limite_de(tabla_ldt[0x10]), 0x1FFFu);
    ldt_publicar(&l, 0x00110000, 0x1000, LDT_DATOS);
    CHECK_EQ(limite_de(tabla_ldt[0x11]), 0xFFFu);
    ldt_retirar(&l, 0x00100000, 0x2000);
    ldt_retirar(&l, 0x00110000, 0x1000);
    CHECK_EQ(no_vacias(), 0);
    CHECK_EQ(l.cerrojo, 0);
    CHECK_EQ(cedidas, 0);
}

/* Spec H6b, section 3: os2proc.ldt_objects with a cursor; nothing lost, nothing twice. */
static void ldt_cursor(void)
{
    struct ldt l;
    struct ldt_objeto lista[10];
    uint32_t i;

    for (i = 0; i < 10; i++)
        lista[i] = (struct ldt_objeto){ i, 0x100000u + i * 0x10000u, 0x1000, LDT_DATOS,
                                        i % 4 == 1 ? 3u : i % 4 == 3 ? 4u : 0u };
    /* Both threads read the cursor 0 without the lock: A got 0 to 6 (the list
     * had 7 entries then) and B, later, 0 to 9. B publishes first. */
    nueva_ldt(&l);
    CHECK_EQ(ldt_publicar_lista(&l, lista, 10), 0);
    CHECK_EQ(ldt_publicar_lista(&l, lista, 7), 0);
    CHECK_EQ(l.cursor, 10);
    CHECK_EQ(no_vacias(), 10);
    CHECK_EQ(l.n_propios[3], 3);    /* 1, 5 and 9, each once */
    CHECK_EQ(l.n_propios[4], 2);    /* 3 and 7 */
    /* A publishes first: B adds only 7 to 9. */
    nueva_ldt(&l);
    CHECK_EQ(ldt_publicar_lista(&l, lista, 7), 0);
    CHECK_EQ(l.cursor, 7);
    CHECK_EQ(ldt_publicar_lista(&l, lista, 10), 0);
    CHECK_EQ(no_vacias(), 10);
    CHECK_EQ(l.n_propios[3], 3);
    CHECK_EQ(l.n_propios[4], 2);
    /* The end of thread 3 retires only its own; a stale batch does not bring them back. */
    ldt_retirar_hilo(&l, 3);
    CHECK_EQ(no_vacias(), 7);
    CHECK_EQ(tabla_ldt[0x11], 0);
    CHECK_EQ(ldt_publicar_lista(&l, lista, 10), 0);
    CHECK_EQ(no_vacias(), 7);
    CHECK_EQ(l.n_propios[3], 0);
    CHECK_EQ(l.n_propios[4], 2);
    /* Thread 0 (the process) is never retired. */
    ldt_retirar_hilo(&l, 0);
    CHECK_EQ(no_vacias(), 7);
    CHECK_EQ(tabla_ldt[0x10], 0x0000F31000000FFFull);
}

static void ldt_hilos(void)
{
    struct ldt l;
    struct ldt_objeto o[6];
    uint32_t i;

    /* The reused slot: its second thread publishes and retires its own objects. */
    nueva_ldt(&l);
    o[0] = (struct ldt_objeto){ 0, 0, 0x10000, LDT_LECTURA, 0 };          /* selector 0x0007 */
    o[1] = (struct ldt_objeto){ 1, 0x200000, 0x2000, LDT_DATOS, 5 };      /* stack of TCB 5 */
    o[2] = (struct ldt_objeto){ 2, 0x210000, 0x1000, LDT_DATOS, 5 };      /* its block */
    CHECK_EQ(ldt_publicar_lista(&l, o, 3), 0);
    CHECK_EQ(tabla_ldt[0], 0x0000F1000000FFFFull);
    ldt_retirar_hilo(&l, 5);
    CHECK_EQ(tabla_ldt[0x20], 0);
    CHECK_EQ(tabla_ldt[0x21], 0);
    o[3] = (struct ldt_objeto){ 3, 0x200000, 0x3000, LDT_DATOS, 5 };
    /* Its old block is now an object of the process: the stale second entry
     * of the slot (n_propios went back to 0) must not retire it. */
    o[4] = (struct ldt_objeto){ 4, 0x210000, 0x1000, LDT_DATOS, 0 };
    CHECK_EQ(ldt_publicar_lista(&l, o + 3, 2), 0);
    CHECK_EQ(limite_de(tabla_ldt[0x20]), 0x2FFFu);
    ldt_retirar_hilo(&l, 5);
    CHECK_EQ(tabla_ldt[0x20], 0);
    CHECK_EQ(limite_de(tabla_ldt[0x21]), 0xFFFu);
    ldt_retirar(&l, 0x210000, 0x1000);
    CHECK_EQ(no_vacias(), 1);
    /* TID 1 is a thread like the others: its own objects go with it. */
    o[0] = (struct ldt_objeto){ 5, 0x220000, 0x1000, LDT_DATOS, 1 };
    CHECK_EQ(ldt_publicar_lista(&l, o, 1), 0);
    CHECK_EQ(no_vacias(), 2);
    ldt_retirar_hilo(&l, 1);
    CHECK_EQ(no_vacias(), 1);
    /* An owner out of range retires nothing. */
    ldt_retirar_hilo(&l, LDT_DUENOS);
    CHECK_EQ(no_vacias(), 1);
    /* More own objects than LDT_PROPIOS, or an owner out of range: reported, still published. */
    for (i = 0; i < 5; i++)
        o[i] = (struct ldt_objeto){ 10 + i, 0x300000u + i * 0x10000u, 0x1000, LDT_DATOS, 2 };
    o[5] = (struct ldt_objeto){ 15, 0x400000, 0x1000, LDT_DATOS, LDT_DUENOS };
    CHECK_EQ(ldt_publicar_lista(&l, o, 6), 1);
    CHECK_EQ(l.n_propios[2], LDT_PROPIOS);
    CHECK_EQ(no_vacias(), 7);
    /* Code of a module (D-275, 3). */
    o[0] = (struct ldt_objeto){ 16, 0x10000, 0x1234, LDT_CODIGO, 0 };
    CHECK_EQ(ldt_publicar_lista(&l, o, 1), 0);
    CHECK_EQ(tabla_ldt[1], 0x0000FB0100001233ull);
}

/* The lock held by another thread, the hold time and a range without tiles (Spec H6b, R8). */
static struct ldt *ldt_ocupada;
static uint64_t tic;

static void ceder_y_soltar(void)
{
    cedidas++;
    ldt_ocupada->cerrojo = 0;   /* the other thread releases it */
}

static uint64_t reloj_de_prueba(void)
{
    return tic += 7;
}

static void ldt_cerrojo(void)
{
    struct ldt l;

    nueva_ldt(&l);
    cedidas = 0;
    ldt_ocupada = &l;
    l.ceder = ceder_y_soltar;
    l.cerrojo = 1;
    ldt_publicar(&l, 0x100000, 0x1000, LDT_DATOS);
    CHECK_EQ(cedidas, 1);
    CHECK_EQ(l.cerrojo, 0);
    CHECK_EQ(no_vacias(), 1);
    l.reloj = reloj_de_prueba;
    ldt_publicar(&l, 0x110000, 0x1000, LDT_DATOS);
    CHECK_EQ(l.max_publicar, 7);
    ldt_retirar(&l, 0x110000, 0x1000);
    CHECK_EQ(l.max_retirar, 7);
    /* Nothing below 512 MB: no tile to write. */
    ldt_retirar(&l, LDT_REGION, 0x1000);
    ldt_retirar(&l, 0x100000, 0);
    CHECK_EQ(no_vacias(), 1);
    CHECK_EQ(cedidas, 1);
    cedidas = 0;
}

/* --- VMCS (D-87) --------------------------------------------------------------- */

static const struct vmcs_campo esperado[] = {
    { 0x401E, 0x80 },                  /* secondary controls: unrestricted guest */
    { 0x6802, 0xF4008000 },            /* CR3 = pgdir (Spec S10; D-205) */
    { 0x6800, 0x80000011 },            /* CR0 = PE | ET | PG */
    { 0x6804, 0x10 },                  /* CR4 = PSE */
    { 0x2806, 0 },                     /* EFER */
    { 0x0802, 0x5B }, { 0x6808, 0 }, { 0x4802, 0xFFFFFFFF }, { 0x4816, 0xC0FB },              /* CS */
    { 0x0806, 0x53 }, { 0x680C, 0 }, { 0x4806, 0xFFFFFFFF }, { 0x481A, 0xC0F3 },              /* DS */
    { 0x0800, 0x53 }, { 0x6806, 0 }, { 0x4800, 0xFFFFFFFF }, { 0x4814, 0xC0F3 },              /* ES */
    { 0x0804, 0x53 }, { 0x680A, 0 }, { 0x4804, 0xFFFFFFFF }, { 0x4818, 0xC0F3 },              /* SS */
    { 0x0808, 0x150B }, { 0x680E, 0x20000 }, { 0x4808, 0x30 }, { 0x481C, 0x40F3 },            /* FS */
    { 0x080A, 0 }, { 0x6810, 0 }, { 0x480A, 0 }, { 0x481E, 0x10000 },                         /* GS */
    { 0x080C, 0x1528 }, { 0x6812, 0xFFFF0000 }, { 0x480C, 0xFFFF }, { 0x4820, 0x82 },         /* LDTR (H6b R3) */
    { 0x080E, 0x08 }, { 0x6814, 0 }, { 0x480E, 0x67 }, { 0x4822, 0x8B },                      /* TR */
    { 0x6816, 0xF0004000 }, { 0x4810, 0x1FFF },                                               /* GDTR, tid 2 */
    { 0x6818, 0 }, { 0x4812, 0 },                                                             /* IDTR */
    { 0x681E, 0x10000 }, { 0x681C, 0x40000 }, { 0x6820, 0x202 },                              /* RIP, RSP, RFLAGS */
    { 0x4004, 0xFFFFFFFF },                                                                   /* exception bitmap */
    { 0x4824, 0 }, { 0x4826, 0 },                                                             /* interruptibility, activity */
    /* Spec S10, R7 (D-208, step 5): entry interruption info, pending debug exceptions and DR7. */
    { 0x4016, 0 }, { 0x6822, 0 }, { 0x681A, 0x400 },
};

static void vmcs_de_d87(void)
{
    struct vmcs_campo c[VMCS_NCAMPOS];
    unsigned n = vmcs_inicial(2, 0x10000, 0x40000, 0x20000, 0xF4008000u, c), i, k;

    CHECK_EQ(n, sizeof esperado / sizeof esperado[0]);
    CHECK(n <= VMCS_NCAMPOS);
    for (i = 0; i < sizeof esperado / sizeof esperado[0]; i++) {
        int visto = 0;

        for (k = 0; k < n; k++) {
            if (c[k].campo != esperado[i].campo)
                continue;
            visto++;
            CHECK_EQ(c[k].valor, esperado[i].valor);
        }
        CHECK_EQ(visto, 1);
    }
}

/* CR3 follows pgdir of each thread (Spec S10; D-205). */
static void vmcs_con_paginacion(void)
{
    struct vmcs_campo c[VMCS_NCAMPOS];
    unsigned n = vmcs_inicial(1, 0x10000, 0x40000, 0x20000, 0xF4004000u, c), k, cr3 = 0;

    for (k = 0; k < n; k++) {
        if (c[k].campo == VMCS_CR3) {
            cr3++;
            CHECK_EQ(c[k].valor, 0xF4004000u);
        }
    }
    CHECK_EQ(cr3, 1);
}

/* --- Paging of D-205 ------------------------------------------------------------------- */

static uint32_t dir[PAG_ENTRADAS], tabla[PAG_ENTRADAS];

static void paginacion(void)
{
    uint32_t i;

    CHECK_EQ(paginacion_llenar(dir, tabla, 0xF4004000u, 0x1BC00000u, 0x40000000u), 0);
    /* Identity of 4 MB up to the limit (D-16): P RW US PS A D = 0xE7. */
    CHECK_EQ(dir[0], 0x000000E7u);
    CHECK_EQ(dir[0x6E], 0x1B8000E7u);
    CHECK_EQ(dir[0xFF], 0x3FC000E7u);
    /* Block of the thread-local page: to the table of the thread, P RW US A = 0x27. */
    CHECK_EQ(dir[0x6F], 0xF4005027u);
    /* GDT: P PS A D, supervisor and read-only = 0xE1. */
    CHECK_EQ(dir[0x3C0], 0xF00000E1u);
    /* LDT (Spec H6b, R3): the same, for the block of 0xFFFF0000. */
    CHECK_EQ(dir[0x3FF], 0xFFC000E1u);
    /* Above the limit and the rest of the system region: not present. */
    CHECK_EQ(dir[0x100], 0);
    CHECK_EQ(dir[0x3C1], 0);
    CHECK_EQ(dir[0x3FE], 0);
    for (i = 0; i < PAG_ENTRADAS; i++) {
        if (i < 0x100 && i != 0x6F)
            CHECK_EQ(dir[i], i << 22 | 0xE7u);
        else if (i != 0x6F && i != 0x3C0 && i != 0x3FF)
            CHECK_EQ(dir[i], 0);
    }
    /* Table: identity P RW US A D = 0x67, except the thread-local page. */
    CHECK_EQ(tabla[0], 0xF4006067u);
    CHECK_EQ(tabla[1], 0x1BC01067u);
    CHECK_EQ(tabla[1023], 0x1BFFF067u);
    /* Invalid arguments; pgdir = 0 (no paging) is rejected since R3. */
    CHECK_EQ(paginacion_llenar(dir, tabla, 0, 0x1BC00000u, 0x40000000u), -1);
    CHECK_EQ(paginacion_llenar(dir, tabla, 0xF4004010u, 0x1BC00000u, 0x40000000u), -1);
    CHECK_EQ(paginacion_llenar(dir, tabla, 0xF4004000u, 0x1BC00100u, 0x40000000u), -1);
    CHECK_EQ(paginacion_llenar(dir, tabla, 0xF4004000u, 0x40000000u, 0x40000000u), -1);
    CHECK_EQ(paginacion_llenar(dir, tabla, 0xF4004000u, 0x1BC00000u, 0x40001000u), -1);
}

/* --- 16-bit CS (Spec H6b, R5; sections 5 and 7, D-274) -------------------------------- */

/* Access rights as the VMCS holds them: 16-bit read/write data (P, DPL 3, S, type 3) and the same with B. */
#define AR_DATOS16 0x00F3u
#define AR_DATOS32 0x40F3u
#define AR_ABAJO16 0x00F7u   /* expand-down, B clear */

static void cs16_deteccion(void)
{
    CHECK(cs16_es_16(0x00FBu));    /* 16-bit code of a 16:16_ALIAS object */
    CHECK(!cs16_es_16(0xC0FBu));   /* AR of the flat code of D-87: G and D */
    CHECK(!cs16_es_16(0x40FBu));
    CHECK_EQ(cs16_apiret(0), 0);
    CHECK_EQ(cs16_apiret(375), 375);
    CHECK_EQ(cs16_apiret(0x12340005u), 5);
}

static uint32_t marco_de(uint32_t base, uint32_t limite, uint32_t ar, uint32_t esp, uint32_t n, int *ok)
{
    struct cs16_pila ss = { base, limite, ar, esp };
    uint32_t lineal = 0xEEEEEEEEu;

    *ok = cs16_marco(&ss, n, &lineal);
    return lineal;
}

static void cs16_marcos(void)
{
    int ok;

    /* SS.base + SP + 4, for several n (R6 passes the n of each entry). */
    CHECK_EQ(marco_de(0x30000, 0xFFFF, AR_DATOS16, 0x1000, 0, &ok), 0x31004u);
    CHECK(ok);
    CHECK_EQ(marco_de(0x30000, 0xFFFF, AR_DATOS16, 0x1000, 10, &ok), 0x31004u);
    CHECK(ok);
    /* Two stacks with different bases; only SP counts, not the upper half of ESP. */
    CHECK_EQ(marco_de(0x1FFF0000u, 0x7FFF, AR_DATOS16, 0xABCD0200u, 4, &ok), 0x1FFF0204u);
    CHECK(ok);
    /* Limit: the last byte of the frame is SP + 4 + n - 1. */
    marco_de(0x30000, 0x0FFF, AR_DATOS16, 0x0FF8, 4, &ok);
    CHECK(ok);
    marco_de(0x30000, 0x0FFF, AR_DATOS16, 0x0FF8, 5, &ok);
    CHECK(!ok);
    marco_de(0x30000, 0x0FFF, AR_DATOS16, 0x0FFC, 0, &ok);
    CHECK(ok);
    marco_de(0x30000, 0x0FFF, AR_DATOS16, 0x0FFD, 0, &ok);
    CHECK(!ok);
    /* The return address alone past the limit, and an offset past 0xFFFF. */
    marco_de(0x30000, 0x0FFF, AR_DATOS16, 0x2000, 0, &ok);
    CHECK(!ok);
    marco_de(0x30000, 0xFFFFF, AR_DATOS16, 0xFFFE, 0, &ok);
    CHECK(!ok);
    marco_de(0x30000, 0xFFFF, AR_DATOS16, 0xFFF0, 12, &ok);
    CHECK(ok);
    marco_de(0x30000, 0xFFFF, AR_DATOS16, 0xFFF0, 13, &ok);
    CHECK(!ok);
    marco_de(0x30000, 0xFFFF, AR_DATOS16, 0x100, 0x10000, &ok);
    CHECK(!ok);
    /* A 32-bit SS (the flat 0x53 of D-87) and an unusable SS are rejected. */
    marco_de(0, 0xFFFFFFFFu, 0xC0F3u, 0x1000, 0, &ok);
    CHECK(!ok);
    marco_de(0x30000, 0xFFFF, AR_DATOS32, 0x1000, 0, &ok);
    CHECK(!ok);
    marco_de(0x30000, 0xFFFF, AR_DATOS16 | 0x10000u, 0x1000, 0, &ok);
    CHECK(!ok);
    /* Expand-down: valid offsets are limit + 1 to 0xFFFF. */
    CHECK_EQ(marco_de(0x40000, 0x0FFF, AR_ABAJO16, 0x1000, 8, &ok), 0x41004u);
    CHECK(ok);
    marco_de(0x40000, 0x0FFF, AR_ABAJO16, 0x0FFF, 0, &ok);
    CHECK(!ok);
    marco_de(0x40000, 0x0FFF, AR_ABAJO16, 0xFFF8, 4, &ok);
    CHECK(ok);
    marco_de(0x40000, 0x0FFF, AR_ABAJO16, 0xFFF8, 5, &ok);
    CHECK(!ok);
}

static void cs16_lineas(void)
{
    const struct cs16_cs plano = { 0x5B, 0, 0x10234 };
    const struct cs16_cs c16 = { 0x000F, 0x10000, 0x0234 };
    struct cs16_linea l;

    CHECK(cs16_plano(&plano));
    CHECK(!cs16_plano(&c16));
    CHECK_EQ(cs16_lineal(&plano), 0x10234u);
    CHECK_EQ(cs16_lineal(&c16), 0x10234u);
    /* With the flat code the lines are the ones before R5. */
    cs16_linea_selector(&l, 0x0C, &plano);
    CHECK(strcmp(l.t, "monitor: selector 0xc eip=0x10234\n") == 0);
    cs16_linea_desconocido(&l, 0x00050009u, 0, &plano);
    CHECK(strcmp(l.t, "monitor: VMCALL desconocido eax=0x50009 eip=0x10234\n") == 0);
    cs16_linea_desconocido(&l, 0x00050009u, "VIOCALLS", &plano);
    CHECK(strcmp(l.t, "monitor: VMCALL desconocido eax=0x50009 eip=0x10234 VIOCALLS.9\n") == 0);
    cs16_linea_puntero(&l, 1, 0x11F, 0x20000000u, &plano);
    CHECK(strcmp(l.t, "monitor: excepción de puntero dll=0x1 ordinal=0x11f addr=0x20000000\n") == 0);
    /* With a 16-bit CS they add cs= and the linear address. */
    cs16_linea_selector(&l, 0x0C, &c16);
    CHECK(strcmp(l.t, "monitor: selector 0xc eip=0x234 cs=0xf lineal=0x10234\n") == 0);
    cs16_linea_desconocido(&l, 0x00050009u, "VIOCALLS", &c16);
    CHECK(strcmp(l.t, "monitor: VMCALL desconocido eax=0x50009 eip=0x234 VIOCALLS.9 cs=0xf lineal=0x10234\n") == 0);
    cs16_linea_puntero(&l, 5, 9, 0x70000u, &c16);
    CHECK(strcmp(l.t, "monitor: excepción de puntero dll=0x5 ordinal=0x9 addr=0x70000 cs=0xf lineal=0x10234\n") == 0);
    /* #SS of an invalid frame (VECTOR_SS, error 0) and a #PF by the selector 0x0007. */
    cs16_linea_excepcion(&l, KIND_EXCEPCION, VECTOR_SS, 0, &c16);
    CHECK(strcmp(l.t, "monitor: excepción tipo=1 vector=0xc error=0x0 eip=0x234 cs=0xf lineal=0x10234\n") == 0);
    cs16_linea_excepcion(&l, KIND_EXCEPCION, VECTOR_PF, 4, &c16);
    CHECK(strcmp(l.t, "monitor: excepción tipo=1 vector=0xe error=0x4 eip=0x234 cs=0xf lineal=0x10234\n") == 0);
    /* Extreme values, and a line longer than the buffer is cut, always ended with NUL. */
    cs16_linea_selector(&l, 0xFFFFFFFFu, &(struct cs16_cs){ 0xFFFF, 0xFFFF0000u, 0xFFFF });
    CHECK(strcmp(l.t, "monitor: selector 0xffffffff eip=0xffff cs=0xffff lineal=0xffffffff\n") == 0);
    {
        char largo[CS16_LINEA * 2];

        memset(largo, 'D', sizeof largo - 1);
        largo[sizeof largo - 1] = '\0';
        cs16_linea_desconocido(&l, 1, largo, &c16);
        CHECK_EQ(l.n, CS16_LINEA - 1);
        CHECK_EQ(strlen(l.t), CS16_LINEA - 1);
    }
}

/* --- Exit classification (D-89) ------------------------------------------------------ */

static struct salida_res clasificar(uint32_t razon, uint64_t calif, uint32_t largo, uint64_t fisica, uint32_t info,
                                    uint32_t err)
{
    struct salida s = { razon, calif, largo, fisica, info, err };
    struct salida_res r;

    memset(&r, 0x55, sizeof r);
    salida_clasificar(&s, &r);
    return r;
}

static void salidas(void)
{
    struct salida_res r;

    r = clasificar(18, 0, 3, 0, 0, 0);
    CHECK_EQ(r.accion, ACCION_VMCALL);
    /* VMCALL of another length: unexpected exit, kind 4 with the reason and the length. */
    r = clasificar(18, 0, 4, 0, 0, 0);
    CHECK_EQ(r.accion, ACCION_EXCEPCION);
    CHECK_EQ(r.kind, 4);
    CHECK_EQ(r.vector, 18);
    CHECK_EQ(r.error, 4);
    CHECK_EQ(clasificar(10, 0, 2, 0, 0, 0).accion, ACCION_CPUID);
    CHECK_EQ(clasificar(1, 0, 0, 0, 0, 0).accion, ACCION_REENTRAR);
    /* #UD: vector 6, no error code (information 0x80000306). */
    r = clasificar(0, 0, 0, 0, 0x80000306u, 0x1234);
    CHECK_EQ(r.accion, ACCION_EXCEPCION);
    CHECK_EQ(r.kind, 1);
    CHECK_EQ(r.vector, 6);
    CHECK_EQ(r.error, 0);
    CHECK_EQ(r.selector, 0);
    /* #GP with code 0x0C (selector 0x0F of the LDT): the selector is logged. */
    r = clasificar(0, 0, 0, 0, 0x80000B0Du, 0x0C);
    CHECK_EQ(r.kind, 1);
    CHECK_EQ(r.vector, 13);
    CHECK_EQ(r.error, 0x0C);
    CHECK_EQ(r.selector, 1);
    /* #GP with code 0 (FS limit): no selector log. */
    r = clasificar(0, 0, 0, 0, 0x80000B0Du, 0);
    CHECK_EQ(r.vector, 13);
    CHECK_EQ(r.error, 0);
    CHECK_EQ(r.selector, 0);
    /* EPT violation: addr = physical, error = qualification. */
    r = clasificar(48, 0x182, 0, 0x10000, 0, 0);
    CHECK_EQ(r.kind, 2);
    CHECK_EQ(r.addr, 0x10000);
    CHECK_EQ(r.error, 0x182);
    CHECK_EQ(r.vector, 0);
    /* #PF of the guest paging (D-205): vector 14, addr = the qualification. */
    r = clasificar(0, 0xF0000000u, 0, 0, 0x80000B0Eu, 0x5);
    CHECK_EQ(r.kind, 1);
    CHECK_EQ(r.vector, 14);
    CHECK_EQ(r.error, 5);
    CHECK_EQ(r.addr, 0xF0000000u);
    /* Another exception: addr stays 0. */
    r = clasificar(0, 0x1234, 0, 0, 0x80000306u, 0);
    CHECK_EQ(r.addr, 0);
    /* INT3 and INTO (type 6): the EIP reported is the next one (Spec H7b, R3).
     * A hardware exception does not advance, whatever the length field holds. */
    r = clasificar(0, 0, 1, 0, 0x80000603u, 0);
    CHECK_EQ(r.kind, 1);
    CHECK_EQ(r.vector, 3);
    CHECK_EQ(r.avance, 1);
    CHECK_EQ(clasificar(0, 0, 1, 0, 0x80000604u, 0).avance, 1);
    CHECK_EQ(clasificar(0, 0, 2, 0, 0x80000306u, 0).avance, 0);
    CHECK_EQ(clasificar(48, 0x182, 2, 0x10000, 0, 0).avance, 0);
    r = clasificar(2, 0, 0, 0, 0, 0);
    CHECK_EQ(r.kind, 3);
    CHECK_EQ(r.vector, 2);
    /* Erroneous EPT and any other reason: kind 4 with the reason in vector. */
    r = clasificar(49, 0, 0, 0, 0, 0);
    CHECK_EQ(r.kind, 4);
    CHECK_EQ(r.vector, 49);
    r = clasificar(12, 0, 1, 0, 0, 0);   /* HLT */
    CHECK_EQ(r.accion, ACCION_EXCEPCION);
    CHECK_EQ(r.kind, 4);
    CHECK_EQ(r.vector, 12);
    CHECK(salida_es_excepcion(0));
    CHECK(!salida_es_excepcion(48));
}

static void cpuid_filtrado(void)
{
    CHECK_EQ(cpuid_ecx(1, 0xFFFFFFFFu), 0x7FFFFFDFu);
    CHECK_EQ(cpuid_ecx(1, 0x80000020u), 0);
    CHECK_EQ(cpuid_ecx(0, 0xFFFFFFFFu), 0xFFFFFFFFu);
    CHECK_EQ(cpuid_ecx(7, 0x80000020u), 0x80000020u);
}

/* --- CONTEXTRECORD (Spec H7b, R1, decision 2) ----------------------------------------- */

/* The GDT of a thread (gdt_llenar) plus a fake LDT and two fake GDT entries. */
#define SEL_DPL0_CODIGO 0x63u    /* GDT 12: code with DPL 0, selected with RPL 3 */
#define SEL_LDT_LECTURA 0x0Fu    /* LDT 1: read-only data */
#define SEL_LDT_CODIGO16 0x17u   /* LDT 2: 16-bit code */
#define SEL_LDT_DATOS 0x1Fu      /* LDT 3: writable data */
#define TIB_PRUEBA 0x20000u

static uint64_t gdt_ctx[GDT_ENTRADAS];

static uint64_t desc_prueba(void *arg, uint32_t sel)
{
    (void)arg;
    if (sel & 4u) {
        switch (sel >> 3) {
        case 1: return ldt_descriptor(8, 0x10000, 0x1000, ldt_acceso(LDT_LECTURA));
        case 2: return ldt_descriptor(9, 0x12000, 0x1000, ldt_acceso(LDT_CODIGO));
        case 3: return ldt_descriptor(10, 0x14000, 0x1000, ldt_acceso(LDT_DATOS));
        default: return 0;
        }
    }
    if ((sel >> 3) == (SEL_DPL0_CODIGO >> 3))
        return gdt_descriptor(0, 0xFFFFF, 0x9B, 0xC);   /* P, DPL 0, code */
    return (sel >> 3) < GDT_ENTRADAS ? gdt_ctx[sel >> 3] : 0;
}

static void poner32(uint8_t *r, uint32_t off, uint32_t v)
{
    r[off] = (uint8_t)v;
    r[off + 1] = (uint8_t)(v >> 8);
    r[off + 2] = (uint8_t)(v >> 16);
    r[off + 3] = (uint8_t)(v >> 24);
}

/* The state of a thread at its start (vmcs_inicial) and a record that keeps it. */
static void ctx_base(struct ctx_estado *e, uint8_t r[CTX_TAM])
{
    static const struct ctx_seg plano_codigo = { SEL_CODIGO, 0, 0xFFFFFFFFu, 0xC0FBu };
    static const struct ctx_seg plano_datos = { SEL_DATOS, 0, 0xFFFFFFFFu, 0xC0F3u };

    memset(e, 0, sizeof *e);
    e->eflags = 0x202u;
    e->esp = 0x3F000u;
    e->eip = 0x10010u;
    e->seg[CTX_CS] = plano_codigo;
    e->seg[CTX_DS] = e->seg[CTX_ES] = e->seg[CTX_SS] = plano_datos;
    e->seg[CTX_FS] = (struct ctx_seg){ SEL_TIB, TIB_PRUEBA, TIB_LIMITE, 0x40F3u };
    e->seg[CTX_GS] = (struct ctx_seg){ 0, 0, 0, CTX_AR_INUTILIZABLE };
    memset(r, 0, CTX_TAM);
    poner32(r, CTX_OFF_FLAGS, CTX_CONTROL | CTX_INTEGER | CTX_SEGMENTS);
    poner32(r, CTX_OFF_CS, SEL_CODIGO);
    poner32(r, CTX_OFF_SS, SEL_DATOS);
    poner32(r, CTX_OFF_DS, SEL_DATOS);
    poner32(r, CTX_OFF_ES, SEL_DATOS);
    poner32(r, CTX_OFF_FS, SEL_TIB);
    poner32(r, CTX_OFF_GS, 0);
    poner32(r, CTX_OFF_EFLAGS, 0x202u);
    gdt_llenar(gdt_ctx, TIB_PRUEBA);
}

static void contexto_completo(void)
{
    struct ctx_estado a, n;
    uint8_t r[CTX_TAM];

    ctx_base(&a, r);
    poner32(r, CTX_OFF_EAX, 0);
    poner32(r, CTX_OFF_EBX, 0x11111111u);
    poner32(r, CTX_OFF_ECX, 0x22222222u);
    poner32(r, CTX_OFF_EDX, 0x33333333u);
    poner32(r, CTX_OFF_ESI, 0x44444444u);
    poner32(r, CTX_OFF_EDI, 0x55555555u);
    poner32(r, CTX_OFF_EBP, 0x3EFF0u);
    poner32(r, CTX_OFF_EIP, 0x10234u);
    poner32(r, CTX_OFF_ESP, 0x3EF00u);
    CHECK_EQ(contexto_construir(r, &a, desc_prueba, 0, &n), CTX_OK);
    CHECK_EQ(n.ebx, 0x11111111u);
    CHECK_EQ(n.edi, 0x55555555u);
    CHECK_EQ(n.ebp, 0x3EFF0u);
    CHECK_EQ(n.eip, 0x10234u);
    CHECK_EQ(n.esp, 0x3EF00u);
    CHECK_EQ(n.eflags, 0x202u);
    /* The same segments as vmcs_inicial: the descriptors of gdt_llenar give its values. */
    CHECK_EQ(n.seg[CTX_CS].ar, 0xC0FBu);
    CHECK_EQ(n.seg[CTX_CS].limite, 0xFFFFFFFFu);
    CHECK_EQ(n.seg[CTX_SS].ar, 0xC0F3u);
    CHECK_EQ(n.seg[CTX_FS].base, TIB_PRUEBA);
    CHECK_EQ(n.seg[CTX_FS].limite, TIB_LIMITE);
    CHECK_EQ(n.seg[CTX_FS].ar, 0x40F3u);
    CHECK_EQ(n.seg[CTX_GS].ar, CTX_AR_INUTILIZABLE);
    CHECK(memcmp(n.seg, a.seg, sizeof n.seg) == 0);
    /* A 16-bit code selector of the LDT is a valid CS; a writable LDT selector, a valid DS. */
    poner32(r, CTX_OFF_CS, SEL_LDT_CODIGO16);
    poner32(r, CTX_OFF_DS, SEL_LDT_DATOS);
    CHECK_EQ(contexto_construir(r, &a, desc_prueba, 0, &n), CTX_OK);
    CHECK_EQ(n.seg[CTX_CS].sel, SEL_LDT_CODIGO16);
    CHECK_EQ(n.seg[CTX_CS].base, 9u << 16);   /* the base of its tile (ldt_descriptor) */
    CHECK_EQ(n.seg[CTX_CS].ar & 0x400Fu, 0x000Bu);   /* code, readable, accessed; D = 0 */
    CHECK_EQ(n.seg[CTX_DS].base, 10u << 16);
}

/* Rejection (decision 2, point 9): *nuevo is not written. */
static void rechazo(uint32_t off, uint32_t sel, int seg)
{
    struct ctx_estado a, n;
    uint8_t r[CTX_TAM];

    ctx_base(&a, r);
    poner32(r, off, sel);
    memset(&n, 0xEE, sizeof n);
    CHECK_EQ(contexto_construir(r, &a, desc_prueba, 0, &n), CTX_RECHAZO + seg);
    CHECK_EQ(n.eip, 0xEEEEEEEEu);
}

static void contexto_rechazos(void)
{
    rechazo(CTX_OFF_CS, SEL_DPL0_CODIGO, CTX_CS);       /* CS of ring 0 */
    rechazo(CTX_OFF_CS, SEL_CODIGO & ~3u, CTX_CS);      /* the flat code with RPL 0 */
    rechazo(CTX_OFF_CS, SEL_DATOS, CTX_CS);             /* data as CS */
    rechazo(CTX_OFF_CS, 0, CTX_CS);                     /* null CS */
    rechazo(CTX_OFF_SS, SEL_LDT_LECTURA, CTX_SS);       /* read-only SS */
    rechazo(CTX_OFF_SS, SEL_CODIGO, CTX_SS);            /* code as SS */
    rechazo(CTX_OFF_SS, 3, CTX_SS);                     /* null SS */
    rechazo(CTX_OFF_DS, 0x2Bu, CTX_DS);                 /* GDT 5: no descriptor */
    rechazo(CTX_OFF_ES, 0xFFFBu, CTX_ES);               /* past the GDT */
    rechazo(CTX_OFF_FS, 0x27u, CTX_FS);                 /* LDT 4: no descriptor */
    rechazo(CTX_OFF_GS, SEL_DPL0_CODIGO, CTX_GS);       /* DPL 0 */
}

/* Normalization (decision 2, point 4): EFLAGS never rejects. */
static void contexto_eflags(void)
{
    struct ctx_estado a, n;
    uint8_t r[CTX_TAM];
    const uint32_t conservados = EFL_TF | EFL_IF | EFL_IOPL | EFL_NT | EFL_RF | EFL_VM | EFL_VIF | EFL_VIP;

    ctx_base(&a, r);
    /* IOPL 3, VM, TF, NT and every reserved bit on in the record: they keep the
     * value of the vCPU; DF and the arithmetic bits change. */
    poner32(r, CTX_OFF_EFLAGS, 0xFFFFFFFFu);
    CHECK_EQ(contexto_construir(r, &a, desc_prueba, 0, &n), CTX_OK);
    CHECK_EQ(n.eflags, 0x202u | EFL_DEL_CONTEXTO);
    CHECK_EQ(n.eflags & conservados, EFL_IF);
    CHECK_EQ(n.eflags & EFL_DF, EFL_DF);
    /* TF on in the vCPU and off in the record: it stays on [PROV until R2]. */
    a.eflags = 0x202u | EFL_TF | EFL_DF | EFL_CF;
    poner32(r, CTX_OFF_EFLAGS, 0x2u);
    CHECK_EQ(contexto_construir(r, &a, desc_prueba, 0, &n), CTX_OK);
    CHECK_EQ(n.eflags, 0x202u | EFL_TF);
    CHECK_EQ(EFL_DEL_CONTEXTO, 0x00240CD5u);   /* CF PF AF ZF SF DF OF AC ID (SDM vol. 1, 3.4.3) */
}

/*
 * gdt_entrada (Spec H7b, R1; condition 8 of the decision of 1 December 2026):
 * the same descriptor as gdt_llenar in the 1024 entries, and the FS base that
 * a context with SEL_TIB gets is the tib of the thread whose gdt_entrada is
 * used, as the monitor does with the tib of the calling thread.
 */
static uint32_t tib_hilo;

static uint64_t desc_hilo(void *arg, uint32_t sel)
{
    (void)arg;
    return (sel & 4u) ? 0 : gdt_entrada(sel >> 3, tib_hilo);   /* the LDT is rejected, as in monitor.c */
}

static void contexto_gdt_entrada(void)
{
    static const uint32_t tibs[2] = { 0x20000u, 0x20030u };
    struct ctx_estado a, n;
    uint8_t r[CTX_TAM];
    uint32_t i, k, distintas = 0;

    for (k = 0; k < 2; k++) {
        gdt_llenar(gdt_ctx, tibs[k]);
        for (i = 0; i < GDT_ENTRADAS; i++)
            distintas += gdt_entrada(i, tibs[k]) != gdt_ctx[i];
    }
    CHECK_EQ(distintas, 0);
    for (k = 0; k < 2; k++) {
        ctx_base(&a, r);
        gdt_llenar(gdt_ctx, tibs[k]);
        tib_hilo = tibs[k];
        CHECK_EQ(contexto_construir(r, &a, desc_hilo, 0, &n), CTX_OK);
        CHECK_EQ(n.seg[CTX_FS].base, tibs[k]);
        CHECK_EQ(n.seg[CTX_FS].base, (uint32_t)((gdt_ctx[SEL_TIB >> 3] >> 16) & 0xFFFFFFu));
        /* A selector of the LDT is rejected before any descriptor is read [PROV]. */
        poner32(r, CTX_OFF_DS, 0x0Fu);
        CHECK_EQ(contexto_construir(r, &a, desc_hilo, 0, &n), CTX_RECHAZO + CTX_DS);
    }
}

/* Only the parts of ContextFlags; the floating point is not loaded in R1 [PROV]. */
static void contexto_partes(void)
{
    struct ctx_estado a, n;
    uint8_t r[CTX_TAM];

    ctx_base(&a, r);
    a.eax = 7;
    a.ebp = 9;
    poner32(r, CTX_OFF_EAX, 0x1234u);
    poner32(r, CTX_OFF_EBP, 0x5678u);
    poner32(r, CTX_OFF_EIP, 0x10500u);
    poner32(r, CTX_OFF_FLAGS, CTX_INTEGER);
    poner32(r, CTX_OFF_CS, 0);   /* not looked at without CTX_CONTROL */
    CHECK_EQ(contexto_construir(r, &a, desc_prueba, 0, &n), CTX_OK);
    CHECK_EQ(n.eax, 0x1234u);
    CHECK_EQ(n.ebp, 9);
    CHECK_EQ(n.eip, a.eip);
    poner32(r, CTX_OFF_FLAGS, CTX_FLOATING_POINT);
    CHECK_EQ(contexto_construir(r, &a, desc_prueba, 0, &n), CTX_OK);
    CHECK(memcmp(&n, &a, sizeof n) == 0);
    poner32(r, CTX_OFF_FLAGS, CTX_CONTROL);
    CHECK_EQ(contexto_construir(r, &a, desc_prueba, 0, &n), CTX_RECHAZO + CTX_CS);
}

/* --- Frame of a delivered exception (Spec H7b, R2; decision of 2 December 2026) ------------- */

#define AR_PLANO 0xC0F3u          /* flat data, B = 1 */
#define AR_16 0x00F3u             /* tiled data of the LDT, B = 0 (D-275, 3) */
#define AR_ABAJO_16 0x00F7u       /* expand-down data, B = 0 */

static uint32_t leer32m(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void marco_ubicacion(void)
{
    struct ctx_seg ss = { SEL_DATOS, 0, 0xFFFFFFFFu, AR_PLANO };
    uint32_t f = 0xEEEEEEEEu;

    /* Flat: f below ESP, aligned to 4. */
    CHECK_EQ(marco_ubicar(&ss, 0x3F000u, MARCO_TAM, &f), MARCO_OK);
    CHECK_EQ(f, (0x3F000u - MARCO_TAM) & ~3u);
    CHECK_EQ(marco_ubicar(&ss, 0x3F003u, MARCO_TAM, &f), MARCO_OK);
    CHECK_EQ(f & 3u, 0);
    CHECK(f + MARCO_TAM <= 0x3F003u);
    /* 16 bits (B = 0): only SP, at the linear base + SP. */
    ss = (struct ctx_seg){ 0x47u, 0x80000u, 0xFFFFu, AR_16 };
    CHECK_EQ(marco_ubicar(&ss, 0x12340800u, MARCO_TAM, &f), MARCO_OK);
    CHECK_EQ(f, (0x80800u - MARCO_TAM) & ~3u);
    /* SP below the frame, a frame past the limit, and SS unusable. */
    f = 0xEEEEEEEEu;
    CHECK_EQ(marco_ubicar(&ss, 0x10u, MARCO_TAM, &f), MARCO_SP_CORTO);
    CHECK_EQ(f, 0xEEEEEEEEu);
    ss.limite = 0xFFFu;
    CHECK_EQ(marco_ubicar(&ss, 0x2000u, MARCO_TAM, &f), MARCO_LIMITE);
    CHECK_EQ(marco_ubicar(&ss, 0x1000u, MARCO_TAM, &f), MARCO_OK);   /* the last byte is at the limit */
    CHECK_EQ(marco_ubicar(&ss, 0x1001u, MARCO_TAM, &f), MARCO_LIMITE);
    ss.ar |= 0x10000u;
    CHECK_EQ(marco_ubicar(&ss, 0x800u, MARCO_TAM, &f), MARCO_SS_INUTILIZABLE);
    /* Expand-down: valid offsets above the limit, up to 0xFFFF. */
    ss = (struct ctx_seg){ 0x4Fu, 0x90000u, 0x0FFFu, AR_ABAJO_16 };
    CHECK_EQ(marco_ubicar(&ss, 0x2000u, MARCO_TAM, &f), MARCO_OK);
    CHECK_EQ(marco_ubicar(&ss, 0x1000u + MARCO_TAM - 1u, MARCO_TAM, &f), MARCO_LIMITE);
    /* Above 4 GB without wrapping. */
    ss = (struct ctx_seg){ SEL_DATOS, 0xFFFFF000u, 0xFFFFFFFFu, AR_PLANO };
    CHECK_EQ(marco_ubicar(&ss, 0x2000u, MARCO_TAM, &f), MARCO_4G);
}

static void marco_contenido(void)
{
    struct ctx_estado e;
    uint8_t buf[MARCO_TAM], r[CTX_TAM];
    const uint8_t *rep = buf + 0x0C, *ctx = buf + 0x0C + MARCO_REP;
    const uint32_t f = 0x3EF00u;

    ctx_base(&e, r);
    e.eip = 0x1208Fu;
    e.esp = 0x12340800u;          /* the ESP of the fault, also with high bits */
    e.seg[CTX_SS].sel = 0x47u;
    e.ecx = 0x10u;
    marco_llenar(buf, f, &e, 0x1208Fu, 0xC0000005u, 2, 1, 0x10);
    CHECK_EQ(leer32m(buf), 0);
    CHECK_EQ(leer32m(buf + 4), f + 0x0C);
    CHECK_EQ(leer32m(buf + 8), f + 0x0C + MARCO_REP);
    CHECK_EQ(leer32m(rep), 0xC0000005u);
    CHECK_EQ(leer32m(rep + 4), 0);           /* flags */
    CHECK_EQ(leer32m(rep + 8), 0);           /* NestedExceptionReportRecord */
    CHECK_EQ(leer32m(rep + 0x0C), 0x1208Fu);
    CHECK_EQ(leer32m(rep + 0x10), 2);
    CHECK_EQ(leer32m(rep + 0x14), 1);
    CHECK_EQ(leer32m(rep + 0x18), 0x10);
    CHECK_EQ(leer32m(ctx + CTX_OFF_FLAGS), CTX_CONTROL | CTX_INTEGER | CTX_SEGMENTS);
    CHECK_EQ(leer32m(ctx + CTX_OFF_ESP), 0x12340800u);
    CHECK_EQ(leer32m(ctx + CTX_OFF_SS), 0x47u);
    CHECK_EQ(leer32m(ctx + CTX_OFF_EIP), 0x1208Fu);
    CHECK_EQ(leer32m(ctx + CTX_OFF_CS), SEL_CODIGO);
    CHECK_EQ(leer32m(ctx + CTX_OFF_FS), SEL_TIB);
    CHECK_EQ(leer32m(ctx + CTX_OFF_ECX), 0x10u);
    CHECK_EQ(leer32m(ctx + CTX_OFF_EFLAGS), 0x202u);
    /* Without parameters, the slots stay 0. */
    marco_llenar(buf, f, &e, 0x1208Fu, 0xC000009Bu, 0, 7, 7);
    CHECK_EQ(leer32m(rep + 0x14), 0);
    CHECK_EQ(leer32m(rep + 0x18), 0);
}

static void marco_respuestas(void)
{
    CHECK_EQ(marco_respuesta_valida(MARCO_TERMINAR, 0, 0, 0, 0xF0000000u), 1);
    CHECK_EQ(marco_respuesta_valida(MARCO_ENTREGAR, 0xC0000005u, 2, 0x1C001000u, 0xF0000000u), 1);
    CHECK_EQ(marco_respuesta_valida(MARCO_ENTREGAR, 0, 0, 0x1C001000u, 0xF0000000u), 0);   /* number 0 */
    CHECK_EQ(marco_respuesta_valida(MARCO_ENTREGAR, 0xC0000005u, 3, 0x1C001000u, 0xF0000000u), 0);
    CHECK_EQ(marco_respuesta_valida(MARCO_ENTREGAR, 0xC0000005u, 2, 0, 0xF0000000u), 0);
    CHECK_EQ(marco_respuesta_valida(MARCO_ENTREGAR, 0xC0000005u, 2, 0xF0000000u, 0xF0000000u), 0);
    CHECK_EQ(marco_respuesta_valida(0, 0, 0, 0, 0xF0000000u), 0);
    CHECK_EQ(marco_respuesta_valida(3, 0xC0000005u, 0, 0x1C001000u, 0xF0000000u), 0);
}

int main(void)
{
    PRUEBA(descriptores);
    PRUEBA(gdt_del_hilo);
    PRUEBA(ldt_descriptores);
    PRUEBA(ldt_franjas);
    PRUEBA(ldt_cursor);
    PRUEBA(ldt_hilos);
    PRUEBA(ldt_cerrojo);
    PRUEBA(ldt_lector);
    PRUEBA(vmcs_de_d87);
    PRUEBA(vmcs_con_paginacion);
    PRUEBA(paginacion);
    PRUEBA(salidas);
    PRUEBA(cpuid_filtrado);
    PRUEBA(cs16_deteccion);
    PRUEBA(cs16_marcos);
    PRUEBA(cs16_lineas);
    PRUEBA(contexto_completo);
    PRUEBA(contexto_rechazos);
    PRUEBA(contexto_eflags);
    PRUEBA(contexto_partes);
    PRUEBA(contexto_gdt_entrada);
    PRUEBA(marco_ubicacion);
    PRUEBA(marco_contenido);
    PRUEBA(marco_respuestas);
    return PRUEBA_FIN();
}
