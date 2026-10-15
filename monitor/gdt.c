/*
 * GDT de cada hilo (Spec S4; D-15, D-17, D-88). Ver gdt.h.
 */

#include "gdt.h"

/* Byte de acceso: P = 1, DPL = 3, S = 1 y el tipo con el bit accessed (D-15). */
#define ACCESO_CODIGO 0xFBu   /* código, lectura, accedido */
#define ACCESO_DATOS 0xF3u    /* datos, escritura, accedido */
/* Bits altos: G (granularidad de 4 KB) y D/B (32 bits). */
#define FLAGS_PLANO 0xCu
#define FLAGS_BYTE 0x4u

uint64_t gdt_descriptor(uint32_t base, uint32_t limite, uint32_t acceso, uint32_t flags)
{
    return (uint64_t)(limite & 0xFFFFu) | (uint64_t)(base & 0xFFFFFFu) << 16 | (uint64_t)(acceso & 0xFFu) << 40 |
           (uint64_t)((limite >> 16) & 0xFu) << 48 | (uint64_t)(flags & 0xFu) << 52 | (uint64_t)(base >> 24) << 56;
}

void gdt_llenar(uint64_t gdt[GDT_ENTRADAS], uint32_t tib)
{
    uint32_t i;

    for (i = 0; i < GDT_ENTRADAS; i++)
        gdt[i] = 0;
    gdt[SEL_CODIGO >> 3] = gdt_descriptor(0, 0xFFFFFu, ACCESO_CODIGO, FLAGS_PLANO);
    gdt[SEL_DATOS >> 3] = gdt_descriptor(0, 0xFFFFFu, ACCESO_DATOS, FLAGS_PLANO);
    gdt[SEL_TIB >> 3] = gdt_descriptor(tib, TIB_LIMITE, ACCESO_DATOS, FLAGS_BYTE);
}
