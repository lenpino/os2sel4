/*
 * XCTERM.EXE (Spec H7b, R3): ends with a handler registered in thread 1, so
 * that fs:[0] is not END_OF_CHAIN when the process ends, and XCTERMD.DLL shows
 * it in its exit routine. Cases (first argument):
 *   TERM_EXIT    DosExit(EXIT_PROCESS, 61) of thread 1
 *   TERM_FALLA   a read at 0x10 that nobody resolves
 *   TERM_OTRO    DosExit(EXIT_PROCESS, 63) of thread 2 while thread 1 sleeps
 */

#include "s0.h"

ULONG __syscall XctermFun(void);

static ULONG __syscall buscar(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx, void *d)
{
    (void)r;
    (void)reg;
    (void)ctx;
    (void)d;
    return XCPT_CONTINUE_SEARCH;
}

static void __syscall otro(ULONG a)
{
    (void)a;
    DosExit(EXIT_PROCESS, 63);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    const char *v = s0_args(e->linea);
    EXCEPTIONREGISTRATIONRECORD r;
    volatile ULONG t;

    s0_ini("XCTERM");
    s0_texto("ctx", "variante", v, 16);
    XctermFun();
    r.prev_structure = 0;
    r.ExceptionHandler = buscar;
    DosSetExceptionHandler(&r);
    if (s0_es(v, "TERM_FALLA"))
        t = *(volatile ULONG *)0x10;
    if (s0_es(v, "TERM_OTRO")) {
        DosCreateThread((ULONG *)&t, otro, 0, CREATE_READY | STACK_COMMITTED, 0x4000);
        DosSleep(5000);
        return 77;
    }
    DosExit(EXIT_PROCESS, 61);
    return 77;
}
