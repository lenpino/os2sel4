/*
 * EXECERR.EXE (Spec S0, group F; D-202). Runs on ArcaOS only (D-160).
 * Launches with DosExecPgm (EXEC_SYNC) a control child and five that fail
 * at different points: an EXE that does not exist, a file that is not LX,
 * an EXE that imports from a DLL that does not exist, one that imports an
 * ordinal IMPN.DLL does not export and one that imports a name it does not
 * export. For each one: APIRET, contents of the error buffer (pObjname) and
 * RESULTCODES. The children and IMPN.DLL are those of IMPNOMBRE.
 */

#include "s0.h"

static void hijo(const char *caso, const char *exe, const char *args)
{
    static char objeto[64];
    RESULTCODES res;
    APIRET rc;

    s0_llenar(objeto, 0, sizeof objeto);
    res.codeTerminate = res.codeResult = 0xEEEEEEEEu;
    rc = DosExecPgm(objeto, sizeof objeto, EXEC_SYNC, args, 0, &res, exe);
    s0_dec(caso, "apiret", rc);
    s0_texto(caso, "objeto", objeto, sizeof objeto);
    s0_hex(caso, "terminate", res.codeTerminate);
    s0_hex(caso, "result", res.codeResult);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    (void)e;
    s0_ini("EXECERR");
    hijo("control", "IMPNEXA.EXE", "IMPNEXA.EXE\0");
    hijo("inexistente", "EXERNOEX.EXE", "EXERNOEX.EXE\0");
    hijo("nolx", "EXERNLX.EXE", "EXERNLX.EXE\0");
    hijo("dll", "EXERDLL.EXE", "EXERDLL.EXE\0");
    hijo("ordinal", "EXERORD.EXE", "EXERORD.EXE\0");
    hijo("nombre", "EXERNOM.EXE", "EXERNOM.EXE\0");
    return 0;
}
