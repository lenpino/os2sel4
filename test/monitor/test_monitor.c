/*
 * Pruebas en el host del monitor (Spec S4, R3 y R4): descriptores de la GDT
 * (D-88) y valores iniciales del VMCS (D-87), comparados con valores escritos
 * a mano según el SDM de Intel, y clasificación de las salidas (D-89).
 */

#include <string.h>

#include "gdt.h"
#include "vmcs.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

/* --- GDT (D-88) --------------------------------------------------------------- */

static uint64_t gdt[GDT_ENTRADAS];

static void descriptores(void)
{
    /* Código plano: base 0, límite 0xFFFFF con G, D, P, DPL 3, código de lectura accedido. */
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
    CHECK_EQ(gdt[673], 0x0040F30200000030ull);  /* 0x150B: base 0x20000, límite 0x30, sin G */
    CHECK_EQ(gdt[1], 0);                        /* TR 0x08: solo en el VMCS */
    CHECK_EQ(gdt[0], 0);
    for (i = 0; i < GDT_ENTRADAS; i++)
        distintas += gdt[i] != 0;
    CHECK_EQ(distintas, 3);
    /* Bit accessed (D-15) en las tres: bit 40. */
    CHECK(gdt[11] >> 40 & 1);
    CHECK(gdt[10] >> 40 & 1);
    CHECK(gdt[673] >> 40 & 1);
    CHECK_EQ(gdt_base(1), 0xF0002000u);
    CHECK_EQ(gdt_base(15), 0xF001E000u);
    CHECK_EQ(sizeof gdt, 0x2000);
}

/* --- VMCS (D-87) --------------------------------------------------------------- */

static const struct vmcs_campo esperado[] = {
    { 0x401E, 0x80 },                  /* controles secundarios: unrestricted guest */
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
    { 0x4824, 0 }, { 0x4826, 0 },                                                             /* interrumpibilidad, actividad */
};

static void vmcs_de_d87(void)
{
    struct vmcs_campo c[VMCS_NCAMPOS];
    unsigned n = vmcs_inicial(2, 0x10000, 0x40000, 0x20000, c), i, k;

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

int main(void)
{
    PRUEBA(descriptores);
    PRUEBA(gdt_del_hilo);
    PRUEBA(vmcs_de_d87);
    return PRUEBA_FIN();
}
