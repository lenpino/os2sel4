/*
 * Host tests of the monitor (Spec S4, R3 and R4): GDT descriptors (D-88) and
 * initial VMCS values (D-87), compared with values written by hand from the
 * Intel SDM, and classification of the exits (D-89). Since Spec S10 (R2),
 * also the paging registers of a thread with pgdir, the address of a #PF and
 * the directory and table of D-205.
 */

#include <string.h>

#include "gdt.h"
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
    CHECK_EQ(gdt[1], 0);                        /* TR 0x08: only in the VMCS */
    CHECK_EQ(gdt[0], 0);
    for (i = 0; i < GDT_ENTRADAS; i++)
        distintas += gdt[i] != 0;
    CHECK_EQ(distintas, 3);
    /* Accessed bit (D-15) in all three: bit 40. */
    CHECK(gdt[11] >> 40 & 1);
    CHECK(gdt[10] >> 40 & 1);
    CHECK(gdt[673] >> 40 & 1);
    CHECK_EQ(gdt_base(1), 0xF0002000u);
    CHECK_EQ(gdt_base(15), 0xF001E000u);
    CHECK_EQ(sizeof gdt, 0x2000);
}

/* --- VMCS (D-87) --------------------------------------------------------------- */

static const struct vmcs_campo esperado[] = {
    { 0x401E, 0x80 },                  /* secondary controls: unrestricted guest */
    { 0x6800, 0x11 },                  /* CR0 = PE | ET */
    { 0x6804, 0 },                     /* CR4 */
    { 0x2806, 0 },                     /* EFER */
    { 0x0802, 0x5B }, { 0x6808, 0 }, { 0x4802, 0xFFFFFFFF }, { 0x4816, 0xC0FB },              /* CS */
    { 0x0806, 0x53 }, { 0x680C, 0 }, { 0x4806, 0xFFFFFFFF }, { 0x481A, 0xC0F3 },              /* DS */
    { 0x0800, 0x53 }, { 0x6806, 0 }, { 0x4800, 0xFFFFFFFF }, { 0x4814, 0xC0F3 },              /* ES */
    { 0x0804, 0x53 }, { 0x680A, 0 }, { 0x4804, 0xFFFFFFFF }, { 0x4818, 0xC0F3 },              /* SS */
    { 0x0808, 0x150B }, { 0x680E, 0x20000 }, { 0x4808, 0x30 }, { 0x481C, 0x40F3 },            /* FS */
    { 0x080A, 0 }, { 0x6810, 0 }, { 0x480A, 0 }, { 0x481E, 0x10000 },                         /* GS */
    { 0x080C, 0 }, { 0x6812, 0 }, { 0x480C, 0 }, { 0x4820, 0x10000 },                         /* LDTR */
    { 0x080E, 0x08 }, { 0x6814, 0 }, { 0x480E, 0x67 }, { 0x4822, 0x8B },                      /* TR */
    { 0x6816, 0xF0004000 }, { 0x4810, 0x1FFF },                                               /* GDTR, tid 2 */
    { 0x6818, 0 }, { 0x4812, 0 },                                                             /* IDTR */
    { 0x681E, 0x10000 }, { 0x681C, 0x40000 }, { 0x6820, 0x202 },                              /* RIP, RSP, RFLAGS */
    { 0x4004, 0xFFFFFFFF },                                                                   /* exception bitmap */
    { 0x4824, 0 }, { 0x4826, 0 },                                                             /* interruptibility, activity */
};

static void vmcs_de_d87(void)
{
    struct vmcs_campo c[VMCS_NCAMPOS];
    unsigned n = vmcs_inicial(2, 0x10000, 0x40000, 0x20000, 0, c), i, k;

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

/* With pgdir (Spec S10, R2; D-205): CR3 = pgdir, CR0 = PE | ET | PG, CR4 = PSE. */
static void vmcs_con_paginacion(void)
{
    struct vmcs_campo c[VMCS_NCAMPOS], d[VMCS_NCAMPOS];
    unsigned n = vmcs_inicial(2, 0x10000, 0x40000, 0x20000, 0xF4008000u, c), m, k, cr3 = 0;

    m = vmcs_inicial(2, 0x10000, 0x40000, 0x20000, 0, d);
    CHECK_EQ(n, m + 1);
    CHECK(n <= VMCS_NCAMPOS);
    for (k = 0; k < n; k++) {
        if (c[k].campo == VMCS_CR3) {
            cr3++;
            CHECK_EQ(c[k].valor, 0xF4008000u);
        } else if (c[k].campo == VMCS_CR0) {
            CHECK_EQ(c[k].valor, 0x80000011u);
        } else if (c[k].campo == VMCS_CR4) {
            CHECK_EQ(c[k].valor, 0x10u);
        }
    }
    CHECK_EQ(cr3, 1);
    for (k = 0; k < m; k++)
        CHECK(d[k].campo != VMCS_CR3);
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
    /* Above the limit and the rest of the system region: not present. */
    CHECK_EQ(dir[0x100], 0);
    CHECK_EQ(dir[0x3C1], 0);
    CHECK_EQ(dir[0x3FF], 0);
    for (i = 0; i < PAG_ENTRADAS; i++) {
        if (i < 0x100 && i != 0x6F)
            CHECK_EQ(dir[i], i << 22 | 0xE7u);
        else if (i != 0x6F && i != 0x3C0)
            CHECK_EQ(dir[i], 0);
    }
    /* Table: identity P RW US A D = 0x67, except the thread-local page. */
    CHECK_EQ(tabla[0], 0xF4006067u);
    CHECK_EQ(tabla[1], 0x1BC01067u);
    CHECK_EQ(tabla[1023], 0x1BFFF067u);
    /* Invalid arguments. */
    CHECK_EQ(paginacion_llenar(dir, tabla, 0xF4004010u, 0x1BC00000u, 0x40000000u), -1);
    CHECK_EQ(paginacion_llenar(dir, tabla, 0xF4004000u, 0x1BC00100u, 0x40000000u), -1);
    CHECK_EQ(paginacion_llenar(dir, tabla, 0xF4004000u, 0x40000000u, 0x40000000u), -1);
    CHECK_EQ(paginacion_llenar(dir, tabla, 0xF4004000u, 0x1BC00000u, 0x40001000u), -1);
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

int main(void)
{
    PRUEBA(descriptores);
    PRUEBA(gdt_del_hilo);
    PRUEBA(vmcs_de_d87);
    PRUEBA(vmcs_con_paginacion);
    PRUEBA(paginacion);
    PRUEBA(salidas);
    PRUEBA(cpuid_filtrado);
    return PRUEBA_FIN();
}
