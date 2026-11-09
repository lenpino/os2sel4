/*
 * SKVER.EXE (Spec S11, R4; D-223): the last program of the s11 image. Reports
 * the counters of sink left by SKVIDA, SKFINO and SKFINU: the requests that
 * did not hold a single marker and the ones of the exit routines.
 */

#include "s0.h"

#define H_SINK 3u
#define CTL_UNIFORME_NO 6
#define CTL_MEZCLAS 7
#define CTL_DD 8

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG mezclas = 0, dd = 0, v;

    (void)e;
    s0_ini("SKVER");
    DosSetFilePtr(H_SINK, CTL_MEZCLAS, FILE_BEGIN, &mezclas);
    DosSetFilePtr(H_SINK, CTL_DD, FILE_BEGIN, &dd);
    DosSetFilePtr(H_SINK, CTL_UNIFORME_NO, FILE_BEGIN, &v);
    s0_dec("fin", "mezclas", mezclas);
    s0_dec("fin", "rutinas", dd);
    return mezclas == 0 && dd == 2 ? 0u : 1u;
}
