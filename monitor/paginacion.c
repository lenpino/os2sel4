/*
 * Per-thread guest paging (Spec S10, R2; D-205). See paginacion.h.
 */

#include "ldt.h"
#include "paginacion.h"

_Static_assert(LDT_BASE / 0x400000u == PAG_LDT_REGION / 0x400000u, "the LDT is in its 4 MB block");

#define BLOQUE_4M 0x400000u
#define PAGINA 0x1000u

int paginacion_llenar(uint32_t dir[PAG_ENTRADAS], uint32_t tabla[PAG_ENTRADAS], uint32_t pgdir, uint32_t tlm,
                      uint32_t limite)
{
    uint32_t i, bloque_tlm = tlm / BLOQUE_4M;

    if (pgdir == 0 || pgdir % PAGINA != 0 || tlm % PAGINA != 0 || limite % BLOQUE_4M != 0 || limite > PAG_GDT_REGION ||
        tlm >= limite)
        return -1;
    for (i = 0; i < PAG_ENTRADAS; i++)
        dir[i] = i < limite / BLOQUE_4M ? i * BLOQUE_4M | PAG_P | PAG_RW | PAG_US | PAG_PS | PAG_A | PAG_D : 0;
    dir[bloque_tlm] = (pgdir + PAG_BLOQUE_TABLA) | PAG_P | PAG_RW | PAG_US | PAG_A;
    dir[PAG_GDT_REGION / BLOQUE_4M] = PAG_GDT_REGION | PAG_P | PAG_PS | PAG_A | PAG_D;
    dir[PAG_LDT_REGION / BLOQUE_4M] = PAG_LDT_REGION | PAG_P | PAG_PS | PAG_A | PAG_D;
    for (i = 0; i < PAG_ENTRADAS; i++)
        tabla[i] = (bloque_tlm * BLOQUE_4M + i * PAGINA) | PAG_P | PAG_RW | PAG_US | PAG_A | PAG_D;
    tabla[tlm % BLOQUE_4M / PAGINA] = (pgdir + PAG_BLOQUE_TLM) | PAG_P | PAG_RW | PAG_US | PAG_A | PAG_D;
    return 0;
}
