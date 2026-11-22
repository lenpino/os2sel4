/*
 * SLEEPMED.EXE (Spec H6b, R6; D-279, 4): DosSleep(0) in batches, as the
 * measure of regression of the whole path of a 32-bit VMCALL, built from
 * the same source for the commits 01a372a, f440fdd and R6. It includes
 * monitor.yield and the scheduler of seL4: it is not the pure cost of the
 * VMCALL. It imports only DosSleep, DosWrite and DosExit, which every one of
 * those commits has.
 */

#include "medida.h"

static ULONG fallas;

static ULONG lote_sleep(ULONG lote)
{
    ULONG i, ini = sk_rdtsc();

    for (i = 0; i < lote; i++) {
        if (DosSleep(0) != 0)
            fallas++;
    }
    return sk_rdtsc() - ini;
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    (void)e;
    s0_ini("SLEEPMED");
    med_serie("sleep0", lote_sleep);
    s0_dec("fin", "fallas", fallas);
    return fallas == 0 ? 0u : 1u;
}
