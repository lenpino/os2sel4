/*
 * Batches of the measurements of the h6bm image (Spec H6b, R6; D-279, 4),
 * on the method of SINKMED (test/s11/sinkmed.c): under Fusion the time stamp
 * counter jumps in coarse steps when the guest leaves the virtual machine
 * (D-201), so a single call cannot be timed. A series doubles the batch
 * until it lasts at least MED_UMBRAL_C cycles (about 100 ms), then times
 * MED_MUESTRAS batches and reports, in cycles per call, the minimum, the
 * quartiles, the p95 and the maximum of the batches. The times are in cycles
 * of the counter; scripts/h6bm_medidas.py converts them with «time: tsc hz»
 * of COM2.
 */

#ifndef MEDIDA_H
#define MEDIDA_H

#include "s0.h"

#define MED_MUESTRAS 51u
#define MED_UMBRAL_C 330000000u
#define MED_LOTE_MAX 0x100000u

ULONG __syscall sk_rdtsc(void);   /* test/s11/sinke.asm */

/* Cycles of a batch of lote calls. */
typedef ULONG (*med_lote_fn)(ULONG lote);

static ULONG med_muestra[MED_MUESTRAS];

static void med_ordenar(ULONG *v, ULONG n)
{
    ULONG i, j, x;

    for (i = 1; i < n; i++) {
        x = v[i];
        for (j = i; j > 0 && v[j - 1] > x; j--)
            v[j] = v[j - 1];
        v[j] = x;
    }
}

static void med_serie(const char *caso, med_lote_fn lote_c)
{
    ULONG lote = 1, i;

    while (lote < MED_LOTE_MAX && lote_c(lote) < MED_UMBRAL_C)
        lote *= 2;
    for (i = 0; i < MED_MUESTRAS; i++)
        med_muestra[i] = lote_c(lote) / lote;
    med_ordenar(med_muestra, MED_MUESTRAS);
    s0_dec(caso, "lote", lote);
    s0_dec(caso, "muestras", MED_MUESTRAS);
    s0_dec(caso, "min_c", med_muestra[0]);
    s0_dec(caso, "p25_c", med_muestra[MED_MUESTRAS / 4]);
    s0_dec(caso, "mediana_c", med_muestra[MED_MUESTRAS / 2]);
    s0_dec(caso, "p75_c", med_muestra[3 * MED_MUESTRAS / 4]);
    s0_dec(caso, "p95_c", med_muestra[MED_MUESTRAS * 95 / 100]);
    s0_dec(caso, "max_c", med_muestra[MED_MUESTRAS - 1]);
}

#endif
