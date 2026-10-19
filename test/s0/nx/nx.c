/*
 * NX.EXE (Spec S0, group D; D-81). Runs on ArcaOS only, one process per
 * case (D-160), under the exception handler of lib/xcpt.c. It writes a
 * «ret» (C3h) and calls it:
 *   DATOS   in memory of DosAllocMem with PAG_COMMIT | PAG_READ | PAG_WRITE
 *   PILA    in an array on the stack
 *   EXEC    in memory with PAG_EXECUTE as well (control case)
 * If the call returns, the case writes ejecuto=1; if not, the handler writes
 * the exception. The CPU of the VM (NX bit of CPUID 80000001h) is in the
 * header line.
 */

#include "s0.h"

typedef void (__syscall *CODIGO)(void);

static const char *const casos[] = { "DATOS", "PILA", "EXEC", 0 };

static void llamar(const char *caso, UCHAR *p)
{
    EXCEPTIONREGISTRATIONRECORD reg;

    p[0] = 0xC3;
    s0_hex(caso, "dir", (ULONG)p);
    s0_xcpt_caso(caso);
    reg.prev_structure = 0;
    reg.ExceptionHandler = s0_xcpt_manejador;
    s0_dec("manejador", "apiret", DosSetExceptionHandler(&reg));
    ((CODIGO)p)();
    DosUnsetExceptionHandler(&reg);
    s0_dec(caso, "ejecuto", 1);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    UCHAR pila[16];
    const char *arg = s0_args(e->linea);
    void *p = 0;
    ULONG i;
    APIRET rc;

    s0_ini("NX");
    for (i = 0; casos[i] && !s0_es(arg, casos[i]); i++)
        ;
    if (casos[i] == 0) {
        s0_texto("uso", "argumento", arg, 32);
        return 1;
    }
    if (i == 1) {
        llamar(casos[i], pila);
        return 0;
    }
    rc = DosAllocMem(&p, 0x1000, PAG_COMMIT | PAG_READ | PAG_WRITE | (i == 2 ? PAG_EXECUTE : 0));
    s0_dec(casos[i], "apiret", rc);
    if (rc == 0) {
        llamar(casos[i], p);
        DosFreeMem(p);
    }
    return 0;
}
