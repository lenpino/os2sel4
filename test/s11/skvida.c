/*
 * SKVIDA.EXE (Spec S11, R4; D-223): lifetime of the transfer windows. One
 * thread after the other, CICLOS times, runs on the same slot: each one sees
 * its window zeroed (SinkCero) and writes 64 KB of its own marker to sink;
 * meanwhile another thread writes without stopping. sink counts any request
 * that does not hold a single marker. The process ends while that thread is
 * still writing. SKVER.EXE reports the counters of sink at the end.
 */

#include "s0.h"

#define H_SINK 3u
#define CICLOS 100u
#define ESCRITURAS 8u
#define TAM 0x10000u
#define PILA 0x4000u
#define FLAGS (CREATE_READY | STACK_COMMITTED)
#define CTL_RESET 0
#define CTL_UNIFORME_SI 5

APIRET __syscall SinkCero(ULONG *pCero);

static UCHAR *buf, *buf2;
static volatile ULONG fallas, sin_cero;

static void __syscall corto(ULONG m)
{
    ULONG i, z = 0, n;

    if (SinkCero(&z) != 0 || z != 1)
        sin_cero++;
    for (i = 0; i < TAM; i++)
        buf[i] = (UCHAR)m;
    for (i = 0; i < ESCRITURAS; i++) {
        if (DosWrite(H_SINK, buf, TAM, &n) != 0 || n != TAM)
            fallas++;
    }
    DosExit(EXIT_THREAD, 0);
}

static void __syscall continuo(ULONG a)
{
    ULONG i, n;

    (void)a;
    for (i = 0; i < TAM; i++)
        buf2[i] = 0xFE;
    for (;;) {
        if (DosWrite(H_SINK, buf2, TAM, &n) != 0 || n != TAM)
            fallas++;
    }
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG i, tid, r, v;

    (void)e;
    s0_ini("SKVIDA");
    if (DosAllocMem((void **)&buf, TAM, PAG_READ | PAG_WRITE | PAG_COMMIT) != 0 ||
        DosAllocMem((void **)&buf2, TAM, PAG_READ | PAG_WRITE | PAG_COMMIT) != 0)
        return 1;
    DosSetFilePtr(H_SINK, CTL_RESET, FILE_BEGIN, &v);
    DosSetFilePtr(H_SINK, CTL_UNIFORME_SI, FILE_BEGIN, &v);
    if (DosCreateThread(&tid, continuo, 0, FLAGS, PILA) != 0)
        return 1;
    for (i = 0; i < CICLOS; i++) {
        if (DosCreateThread(&tid, corto, i % 250u + 1u, FLAGS, PILA) != 0) {
            fallas++;
            continue;
        }
        r = DosWaitThread(&tid, DCWW_WAIT);
        if (r != 0 && r != 309)
            fallas++;
    }
    s0_dec("vida", "sin_cero", sin_cero);
    s0_dec("vida", "fallas", fallas);
    /* The other thread is writing: the end of the process finds a write in progress. */
    return sin_cero == 0 && fallas == 0 ? 0u : 1u;
}
