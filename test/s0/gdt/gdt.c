/*
 * GDT.EXE (Spec S0, group D; D-104). Runs on ArcaOS only.
 *   sgdt      SGDT: base and limit of the GDT
 *   lectura   (argument LECTURA, a process of its own, D-160) under the
 *             exception handler of lib/xcpt.c, one byte is read at the
 *             base with the flat DS; only whether the read completed is
 *             written (leyo=1), never the value (D-04, D-162; S0,
 *             implementation decision 13)
 */

#include "s0.h"

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    EXCEPTIONREGISTRATIONRECORD reg;
    ULONG g[2];
    volatile UCHAR v;

    s0_ini("GDT");
    s0_sgdt(g);
    s0_hex("sgdt", "base", g[1]);
    s0_hex4("sgdt", "limite", g[0]);
    if (!s0_es(s0_args(e->linea), "LECTURA"))
        return 0;
    s0_xcpt_caso("lectura");
    reg.prev_structure = 0;
    reg.ExceptionHandler = s0_xcpt_manejador;
    s0_dec("manejador", "apiret", DosSetExceptionHandler(&reg));
    v = *(volatile const UCHAR *)g[1];
    (void)v;
    DosUnsetExceptionHandler(&reg);
    s0_dec("lectura", "leyo", 1);
    return 0;
}
