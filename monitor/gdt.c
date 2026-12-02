/*
 * Per-thread GDT (Spec S4; D-15, D-17, D-88). See gdt.h.
 */

#include "gdt.h"
#include "ldt.h"

/* Access byte: P = 1, DPL = 3, S = 1 and the type with the accessed bit (D-15). */
#define ACCESO_CODIGO 0xFBu   /* code, read, accessed */
#define ACCESO_DATOS 0xF3u    /* data, write, accessed */
#define ACCESO_LDT 0x82u      /* system, LDT, DPL 0, present */
/* High bits: G (4 KB granularity) and D/B (32 bits). */
#define FLAGS_PLANO 0xCu
#define FLAGS_BYTE 0x4u

uint64_t gdt_descriptor(uint32_t base, uint32_t limite, uint32_t acceso, uint32_t flags)
{
    return (uint64_t)(limite & 0xFFFFu) | (uint64_t)(base & 0xFFFFFFu) << 16 | (uint64_t)(acceso & 0xFFu) << 40 |
           (uint64_t)((limite >> 16) & 0xFu) << 48 | (uint64_t)(flags & 0xFu) << 52 | (uint64_t)(base >> 24) << 56;
}

uint64_t gdt_entrada(uint32_t indice, uint32_t tib)
{
    switch (indice) {
    case SEL_CODIGO >> 3:
        return gdt_descriptor(0, 0xFFFFFu, ACCESO_CODIGO, FLAGS_PLANO);
    case SEL_DATOS >> 3:
        return gdt_descriptor(0, 0xFFFFFu, ACCESO_DATOS, FLAGS_PLANO);
    case SEL_TIB >> 3:
        return gdt_descriptor(tib, TIB_LIMITE, ACCESO_DATOS, FLAGS_BYTE);
    case SEL_LDT >> 3:
        return gdt_descriptor(LDT_BASE, LDT_LIMITE, ACCESO_LDT, 0);
    default:
        return 0;
    }
}

void gdt_llenar(uint64_t gdt[GDT_ENTRADAS], uint32_t tib)
{
    uint32_t i;

    for (i = 0; i < GDT_ENTRADAS; i++)
        gdt[i] = gdt_entrada(i, tib);
}
