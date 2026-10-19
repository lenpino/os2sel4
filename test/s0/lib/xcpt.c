/*
 * Exception handler of the S0 probes that run risky cases (Spec S0; D-160;
 * docs/fuentes.md, «APIs de las sondas de S0, segunda entrega»). See s0.h.
 */

#include "s0.h"

static const char *caso_actual = "xcpt";
static ULONG atendida;

void __syscall s0_xcpt_caso(const char *caso)
{
    caso_actual = caso;
}

ULONG __syscall s0_xcpt_manejador(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx,
                                  void *disp)
{
    (void)reg;
    (void)ctx;
    (void)disp;
    /* The DosExit below calls the handler again: with the unwind flags, and
     * also with a new exception (0xC0010001 on ArcaOS) that has none. Only
     * the first exception of the process is written. */
    if (atendida || (r->fHandlerFlags & (EH_UNWINDING | EH_EXIT_UNWIND)))
        return 0;
    atendida = 1;
    s0_hex(caso_actual, "xcpt", r->ExceptionNum);
    s0_hex(caso_actual, "dir", r->ExceptionAddress);
    if (r->cParameters >= 1)
        s0_hex(caso_actual, "info0", r->ExceptionInfo[0]);
    if (r->cParameters >= 2)
        s0_hex(caso_actual, "info1", r->ExceptionInfo[1]);
    DosExit(1, S0_XCPT_SALIDA);
    return 0;
}
