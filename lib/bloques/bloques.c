/*
 * Range check and diagnostic record of the block contract (Spec H9,
 * «H9a», «Modelo», 1). Standalone C, without seL4.
 */

#include "bloques.h"

void blq_diagnosticar(struct blq_diagnostico *diag, enum blq_resultado resultado, uint32_t operacion,
                      uint64_t lba, uint32_t n, uint32_t fase, uint32_t estado, uint32_t error,
                      uint32_t hay_error)
{
    diag->resultado = (uint32_t)resultado;
    diag->operacion = operacion;
    diag->lba = lba;
    diag->n = n;
    diag->fase = fase;
    diag->estado = estado;
    diag->error = error;
    diag->hay_error = hay_error;
}

enum blq_resultado blq_rango(uint64_t sectores, uint32_t operacion, uint64_t lba, uint32_t n,
                             struct blq_diagnostico *diag)
{
    /* lba + n is never computed: n > sectores - lba is the same test without
     * the overflow of lba + n. */
    if (n == 0 || lba >= sectores || (uint64_t)n > sectores - lba) {
        blq_diagnosticar(diag, BLQ_FUERA_DE_RANGO, operacion, lba, n, BLQ_FASE_RANGO, 0, 0, 0);
        return BLQ_FUERA_DE_RANGO;
    }
    return BLQ_OK;
}
