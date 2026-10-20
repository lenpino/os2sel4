/*
 * PUNTEROS.EXE (Spec S0, group C; D-51). Runs on ArcaOS only, one process
 * per case (D-160): the case is the argument. Every case runs under the
 * exception handler of lib/xcpt.c, so an exception ends the process with
 * the lines «<case> xcpt=… dir=…» instead of an APIRET.
 *   WNULO0     DosWrite(f, NULL, 0, &n)
 *   WNULO5     DosWrite(f, NULL, 5, &n)
 *   W1000      DosWrite(f, 0x1000, 5, &n)
 *   WALTO      DosWrite(f, 0xFFFFF000, 5, &n): over the limit of the process
 *   WPCBNULO   DosWrite(f, "x", 1, NULL)
 *   SNULO      DosQuerySysInfo(1, 1, NULL, 4)
 *   S1000      DosQuerySysInfo(1, 1, 0x1000, 4)
 *   SALTO      DosQuerySysInfo(1, 1, 0xFFFFF000, 4)
 *   S20000000, S7FFFF000, SBFFFF000
 *              DosQuerySysInfo(1, 1, <address>, 4): other high addresses,
 *              to see whether info1 depends on the pointer
 *   D1000      a doubleword written directly at 0x1000 by the probe: the
 *              handler reports the faulting instruction itself, to compare
 *              with the address reported for a fault inside an API
 * Every case writes «ctx entorno=» with the address of the environment block
 * ([ESP+12]), to place info1 relative to it.
 * f is a temporary file of a local disk (s0_temporal, as SEEK), so the
 * pointer is validated as for a real file. Only APIRET and pcbActual are
 * written; the file is deleted without being read, so no byte at an address
 * of the system reaches the output (D-04, D-162; S0, implementation
 * decision 12). If an exception ends the process, the file stays until the
 * next run of a write case, which replaces it.
 */

#include "s0.h"

#define BAJA ((void *)0x1000u)
#define ALTA ((void *)0xFFFFF000u)

static const char *const casos[] = {
    "WNULO0", "WNULO5", "W1000", "WALTO", "WPCBNULO", "SNULO", "S1000", "SALTO",
    "S20000000", "S7FFFF000", "SBFFFF000", "D1000", 0
};

static void escribir(const char *caso, ULONG h, const void *p, ULONG cb, ULONG *pn)
{
    APIRET rc = DosWrite(h, p, cb, pn);

    s0_dec(caso, "apiret", rc);
    if (pn)
        s0_hex(caso, "pcbactual", *pn);
}

static void sysinfo(const char *caso, void *p)
{
    s0_dec(caso, "apiret", DosQuerySysInfo(1, 1, p, 4));
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    EXCEPTIONREGISTRATIONRECORD reg;
    const char *arg = s0_args(e->linea);
    const char *ruta = s0_temporal(e->entorno, "S0PUNT.TMP");
    ULONG i, h = 0, accion, n = 0xEEEEEEEEu;
    APIRET rc = 1;

    s0_ini("PUNTEROS");
    s0_hex("ctx", "entorno", (ULONG)e->entorno);
    for (i = 0; casos[i] && !s0_es(arg, casos[i]); i++)
        ;
    if (casos[i] == 0) {
        s0_texto("uso", "argumento", arg, 32);
        return 1;
    }
    if (i <= 4) {
        rc = DosOpen(ruta, &h, &accion, 0, FILE_NORMAL, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                     OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0);
        s0_dec("archivo", "apiret", rc);
        if (rc != 0)
            return 0;
    }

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
    case 7: sysinfo(casos[i], ALTA); break;
    case 8: sysinfo(casos[i], (void *)0x20000000u); break;
    case 9: sysinfo(casos[i], (void *)0x7FFFF000u); break;
    case 10: sysinfo(casos[i], (void *)0xBFFFF000u); break;
    default:
        *(volatile ULONG *)BAJA = 0;
        s0_dec(casos[i], "escribio", 1);
        break;
    }
    DosUnsetExceptionHandler(&reg);
    if (rc == 0) {
        s0_dec("cerrar", "apiret", DosClose(h));
        s0_dec("borrar", "apiret", DosDelete(ruta));
    }
    return 0;
}
