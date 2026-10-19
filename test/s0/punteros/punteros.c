/*
 * PUNTEROS.EXE (Spec S0, group C; D-51). Runs on ArcaOS only, one process
 * per case (D-160): the case is the argument. Every case runs under the
 * exception handler of lib/xcpt.c, so an exception ends the process with
 * the lines «<case> xcpt=… dir=…» instead of an APIRET.
 *   WNULO0     DosWrite(NUL, NULL, 0, &n)
 *   WNULO5     DosWrite(NUL, NULL, 5, &n)
 *   W1000      DosWrite(NUL, 0x1000, 5, &n)
 *   WALTO      DosWrite(NUL, 0xFFFFF000, 5, &n): over the limit of the process
 *   WPCBNULO   DosWrite(NUL, "x", 1, NULL)
 *   SNULO      DosQuerySysInfo(1, 1, NULL, 4)
 *   S1000      DosQuerySysInfo(1, 1, 0x1000, 4)
 *   SALTO      DosQuerySysInfo(1, 1, 0xFFFFF000, 4)
 * DosWrite goes to the NUL device (DosOpen), so that no byte at an address
 * of the system reaches the output (D-04, D-162).
 */

#include "s0.h"

#define BAJA ((void *)0x1000u)
#define ALTA ((void *)0xFFFFF000u)

static const char *const casos[] = {
    "WNULO0", "WNULO5", "W1000", "WALTO", "WPCBNULO", "SNULO", "S1000", "SALTO", 0
};

static void escribir(const char *caso, ULONG h, const void *p, ULONG cb, ULONG *pn)
{
    APIRET rc = DosWrite(h, p, cb, pn);

    s0_dec(caso, "apiret", rc);
    if (pn)
        s0_hex(caso, "escritos", *pn);
}

static void sysinfo(const char *caso, void *p)
{
    s0_dec(caso, "apiret", DosQuerySysInfo(1, 1, p, 4));
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    EXCEPTIONREGISTRATIONRECORD reg;
    const char *arg = s0_args(e->linea);
    ULONG i, h = 0, accion, n = 0xEEEEEEEEu;
    APIRET rc;

    s0_ini("PUNTEROS");
    for (i = 0; casos[i] && !s0_es(arg, casos[i]); i++)
        ;
    if (casos[i] == 0) {
        s0_texto("uso", "argumento", arg, 32);
        return 1;
    }
    rc = DosOpen("NUL", &h, &accion, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0);
    s0_dec("nul", "apiret", rc);

    s0_xcpt_caso(casos[i]);
    reg.prev_structure = 0;
    reg.ExceptionHandler = s0_xcpt_manejador;
    s0_dec("manejador", "apiret", DosSetExceptionHandler(&reg));
    switch (i) {
    case 0: escribir(casos[i], h, 0, 0, &n); break;
    case 1: escribir(casos[i], h, 0, 5, &n); break;
    case 2: escribir(casos[i], h, BAJA, 5, &n); break;
    case 3: escribir(casos[i], h, ALTA, 5, &n); break;
    case 4: escribir(casos[i], h, "x", 1, 0); break;
    case 5: sysinfo(casos[i], 0); break;
    case 6: sysinfo(casos[i], BAJA); break;
    default: sysinfo(casos[i], ALTA); break;
    }
    DosUnsetExceptionHandler(&reg);
    if (rc == 0)
        DosClose(h);
    return 0;
}
