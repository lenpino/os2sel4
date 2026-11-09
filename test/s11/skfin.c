/*
 * SKFINO.EXE and SKFINU.EXE (Spec S11, R4; D-251, precision of 9 November
 * 2026): the termination of a process with a write in progress. In SKFINO
 * thread 1 writes to sink in a loop and thread 2 calls EXIT_PROCESS; in SKFINU
 * thread 2 writes and thread 1 calls EXIT_PROCESS. The exit routine of
 * SKTERM.DLL writes through the window of thread 1, after its drain.
 */

#include "s0.h"

#define H_SINK 3u
#define TAM 0x10000u
#define PILA 0x4000u
#define FLAGS (CREATE_READY | STACK_COMMITTED)

ULONG __syscall SkNada(void);

static UCHAR *buf;

static void escribir_siempre(UCHAR m)
{
    ULONG i, n;

    for (i = 0; i < TAM; i++)
        buf[i] = m;
    for (;;)
        DosWrite(H_SINK, buf, TAM, &n);
}

static void __syscall otro(ULONG a)
{
    (void)a;
#ifdef SKFIN_OTRO
    DosSleep(20);
    DosExit(EXIT_PROCESS, 0);
#else
    escribir_siempre(0x22);
#endif
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG tid;

    (void)e;
    s0_ini("SKFIN");
    SkNada();
    if (DosAllocMem((void **)&buf, TAM, PAG_READ | PAG_WRITE | PAG_COMMIT) != 0)
        return 1;
    if (DosCreateThread(&tid, otro, 0, FLAGS, PILA) != 0)
        return 1;
#ifdef SKFIN_OTRO
    escribir_siempre(0x11);
    return 1;
#else
    DosSleep(20);
    DosExit(EXIT_PROCESS, 0);
    return 1;
#endif
}
