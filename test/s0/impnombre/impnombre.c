/*
 * IMPNOMBRE.EXE (Spec S0, group A; case in the resolution by name, S6a).
 * Runs on ArcaOS only (D-160). Launches with DosExecPgm (EXEC_SYNC) three
 * children that import ImpnFuncion from IMPN.DLL by name: IMPNEXA with the
 * exported case, IMPNMAY in capitals and IMPNMIN in small letters. For each
 * one: APIRET, name in the error buffer and RESULTCODES (42 if the import
 * resolved and the child ran).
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
    s0_ini("IMPNOMBRE");
    hijo("exacto", "IMPNEXA.EXE", "IMPNEXA.EXE\0");
    hijo("mayusculas", "IMPNMAY.EXE", "IMPNMAY.EXE\0");
    hijo("minusculas", "IMPNMIN.EXE", "IMPNMIN.EXE\0");
    return 0;
}
