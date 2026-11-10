/*
 * SKVER.EXE (Spec S11, R4; D-223): the last program of the s11 image. Reports
 * the counters of sink left by SKVIDA, SKFINO and SKFINU: the requests that
 * did not hold a single marker and the ones of the exit routines. Each of the
 * two routines writes TAM bytes in chunks of one window, whose size sink
 * reports from the constant of stubgen (D-253, 3).
 */

#include "s0.h"

#define H_SINK 3u
#define CTL_UNIFORME_NO 6
#define CTL_MEZCLAS 7
#define CTL_DD 8
#define CTL_VENTANA 9
#define TAM 0x10000u     /* bytes of the write of SKTERM.DLL */
#define RUTINAS 2u       /* SKFINO and SKFINU */

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG mezclas = 0, dd = 0, ventana = 0, esperadas, v;

    (void)e;
    s0_ini("SKVER");
    DosSetFilePtr(H_SINK, CTL_MEZCLAS, FILE_BEGIN, &mezclas);
    DosSetFilePtr(H_SINK, CTL_DD, FILE_BEGIN, &dd);
    DosSetFilePtr(H_SINK, CTL_VENTANA, FILE_BEGIN, &ventana);
    DosSetFilePtr(H_SINK, CTL_UNIFORME_NO, FILE_BEGIN, &v);
    esperadas = ventana == 0 ? 0 : RUTINAS * ((TAM + ventana - 1) / ventana);
    s0_dec("fin", "mezclas", mezclas);
    s0_dec("fin", "rutinas", dd);
    s0_dec("fin", "esperadas", esperadas);
    return mezclas == 0 && esperadas != 0 && dd == esperadas ? 0u : 1u;
}
