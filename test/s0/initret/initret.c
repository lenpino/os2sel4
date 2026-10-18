/*
 * INITRET.EXE (Spec S0, group A; D-150, S13). Runs on ArcaOS only (D-160).
 * One variant per process, chosen by the first argument:
 *   CARGA   DosLoadModule of IRET0, IRET1, IRET2 and IRETM, whose entry
 *           routines return 0, 1, 2 and 0xFFFFFFFF: APIRET, name in the
 *           error buffer and module handle
 *   EXEC    DosExecPgm (EXEC_SYNC) of IREXE0.EXE, which imports IRET0:
 *           APIRET, name in the error buffer and RESULTCODES
 *   CADENA  DosLoadModule of IRCAD, which imports IRTERM (initialization
 *           correct, termination that writes to handle 2) and whose own
 *           routine returns 0; «cadena tras_carga=1» marks the return, so
 *           the position of «irterm term=1» shows whether and when the
 *           termination of IRTERM runs
 */

#include "s0.h"

static char objeto[64];

static void carga(const char *caso, const char *modulo)
{
    ULONG hmod = 0;
    APIRET rc;

    s0_llenar(objeto, 0, sizeof objeto);
    rc = DosLoadModule(objeto, sizeof objeto, modulo, &hmod);
    s0_dec(caso, "apiret", rc);
    s0_texto(caso, "objeto", objeto, sizeof objeto);
    s0_hex(caso, "hmod", hmod);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    const char *v = s0_args(e->linea);
    RESULTCODES res;
    APIRET rc;

    s0_ini("INITRET");
    if (s0_es(v, "CARGA")) {
        carga("iret0", "IRET0");
        carga("iret1", "IRET1");
        carga("iret2", "IRET2");
        carga("iretm", "IRETM");
    } else if (s0_es(v, "EXEC")) {
        s0_llenar(objeto, 0, sizeof objeto);
        res.codeTerminate = res.codeResult = 0xEEEEEEEEu;
        rc = DosExecPgm(objeto, sizeof objeto, EXEC_SYNC, "IREXE0.EXE\0", 0, &res, "IREXE0.EXE");
        s0_dec("exec", "apiret", rc);
        s0_texto("exec", "objeto", objeto, sizeof objeto);
        s0_hex("exec", "terminate", res.codeTerminate);
        s0_hex("exec", "result", res.codeResult);
    } else if (s0_es(v, "CADENA")) {
        carga("cadena", "IRCAD");
        s0_dec("cadena", "tras_carga", 1);
    } else {
        s0_texto("uso", "variante", v, 32);
        return 1;
    }
    return 0;
}
