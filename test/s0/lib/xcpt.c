/*
 * Exception handler of the S0 probes that run risky cases (Spec S0; D-160;
 * docs/fuentes.md, «APIs de las sondas de S0, segunda entrega»). See s0.h.
 */

#include "s0.h"

static const char *caso_actual = "xcpt";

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
    /* The exit unwind of the DosExit below calls the handler again. */
    if (r->fHandlerFlags & (EH_UNWINDING | EH_EXIT_UNWIND))
        return 0;
    s0_hex(caso_actual, "xcpt", r->ExceptionNum);
    s0_hex(caso_actual, "dir", r->ExceptionAddress);
    if (r->cParameters >= 1)
        s0_hex(caso_actual, "info0", r->ExceptionInfo[0]);
    if (r->cParameters >= 2)
        s0_hex(caso_actual, "info1", r->ExceptionInfo[1]);
    DosExit(1, S0_XCPT_SALIDA);
    return 0;
}
