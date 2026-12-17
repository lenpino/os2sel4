/*
 * H10EXEC.EXE (Spec H10, R1, item 3f; D-337, 3; D-340, 4): DosSearchPath and
 * DosExecPgm with relative names, in ArcaOS. Run from C:\H10R1 with the H10
 * copy of the template as E: and C:\H10R1\F\SUB first in PATH:
 *   SET PATH=C:\H10R1\F\SUB;%PATH%
 *   H10EXEC > C:\H10R1\EXEC.TXT
 * It copies C:\H10R1\H10KID.EXE to C:\H10R1\F\SUB\H10KID.EXE,
 * C:\H10R1\F\ABIERTO.EXE and E:\H10F\H10KID.EXE. The children run in mode
 * «exe» and write their module name and current directories.
 */

#include "h10.h"

static char out[300];

static void sp(const char *caso, ULONG flag, const char *path, const char *name, ULONG cb)
{
    APIRET rc;
    s0_hex(caso, "flag", flag);
    s0_texto(caso, "path", path, 200);
    s0_texto(caso, "name", name, 200);
    s0_dec(caso, "cb", cb);
    s0_llenar(out, 0, sizeof out);
    rc = DosSearchPath(flag, path, name, out, cb);
    s0_dec(caso, "rc", rc);
    s0_texto(caso, "result", out, sizeof out - 1);
}

static void ex(const char *caso, const char *name)
{
    char args[120];
    char fail[100];
    RESULTCODES r;
    ULONG i = 0, j;
    APIRET rc;
    const char *a = "exe ";
    for (j = 0; "H10KID"[j]; j++)
        args[i++] = "H10KID"[j];
    args[i++] = 0;
    while (*a)
        args[i++] = *a++;
    for (j = 0; caso[j] && i < sizeof args - 2; j++)
        args[i++] = caso[j];
    args[i++] = 0;
    args[i] = 0;
    s0_texto(caso, "name", name, 200);
    s0_llenar(fail, 0, sizeof fail);
    r.codeTerminate = r.codeResult = NADA;
    rc = DosExecPgm(fail, sizeof fail, EXEC_SYNC, args, 0, &r, name);
    s0_dec(caso, "exec_rc", rc);
    s0_texto(caso, "fail", fail, sizeof fail - 1);
    s0_hex(caso, "code_terminate", r.codeTerminate);
    s0_hex(caso, "code_result", r.codeResult);
}

static void ex_open(const char *caso, ULONG mode)
{
    ULONG fh = NADA, action;
    APIRET rc = DosOpen("C:\\H10R1\\F\\ABIERTO.EXE", &fh, &action, 0, FILE_NORMAL,
                        OPEN_ACTION_OPEN_IF_EXISTS | OPEN_ACTION_FAIL_IF_NEW, mode, 0);
    s0_hex(caso, "open_mode", mode);
    s0_dec(caso, "open_rc", rc);
    ex(caso, "C:\\H10R1\\F\\ABIERTO.EXE");
    if (rc == 0)
        s0_dec(caso, "close_rc", DosClose(fh));
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    const char *path;
    s0_ini("H10EXEC");
    path = s0_entorno(e->entorno, "PATH");
    s0_texto("prep", "path_env", path != 0 ? path : "-", 400);
    s0_dec("prep", "mkdir_rc", DosCreateDir("C:\\H10R1\\F", 0));
    s0_dec("prep", "mkdir_rc", DosCreateDir("C:\\H10R1\\F\\SUB", 0));
    s0_dec("prep", "mkdir_rc", DosCreateDir("E:\\H10F", 0));
    s0_dec("prep", "copy_rc", h10_copy("C:\\H10R1\\H10KID.EXE", "C:\\H10R1\\F\\SUB\\H10KID.EXE"));
    s0_dec("prep", "copy_rc", h10_copy("C:\\H10R1\\H10KID.EXE", "C:\\H10R1\\F\\ABIERTO.EXE"));
    s0_dec("prep", "copy_rc", h10_copy("C:\\H10R1\\H10KID.EXE", "E:\\H10F\\H10KID.EXE"));

    /* DosSearchPath. */
    sp("f.sp_literal", 0, "C:\\H10R1\\F\\SUB;C:\\H10R1", "H10KID.EXE", sizeof out);
    sp("f.sp_orden", 0, "C:\\H10R1;C:\\H10R1\\F\\SUB", "H10KID.EXE", sizeof out);
    sp("f.sp_entorno", SEARCH_ENVIRONMENT, "PATH", "H10KID.EXE", sizeof out);
    sp("f.sp_entorno_no", SEARCH_ENVIRONMENT, "H10NOVAR", "H10KID.EXE", sizeof out);
    sp("f.sp_minusculas", 0, "c:\\h10r1\\f\\sub", "h10kid.exe", sizeof out);
    sp("f.sp_barra_final", 0, "C:\\H10R1\\F\\SUB\\", "H10KID.EXE", sizeof out);
    sp("f.sp_vacios", 0, ";;C:\\H10R1\\F\\SUB;", "H10KID.EXE", sizeof out);
    sp("f.sp_noexiste", 0, "C:\\H10R1", "NOEXISTE.EXE", sizeof out);
    sp("f.sp_corto", 0, "C:\\H10R1", "H10KID.EXE", 5);
    sp("f.sp_comodin", 0, "C:\\H10R1", "H10K*.EXE", sizeof out);
    sp("f.sp_nombre_ruta", 0, "C:\\H10R1\\F", "SUB\\H10KID.EXE", sizeof out);
    sp("f.sp_nombre_abs", 0, "C:\\OS2", "C:\\H10R1\\H10KID.EXE", sizeof out);
    sp("f.sp_unidad_e", 0, "E:\\H10F", "H10KID.EXE", sizeof out);
    s0_dec("f.cd_sub", "cd_rc", DosSetCurrentDir("C:\\H10R1\\F\\SUB"));
    sp("f.sp_actual", SEARCH_CUR_DIRECTORY, "C:\\OS2", "H10KID.EXE", sizeof out);
    sp("f.sp_actual_no", 0, "C:\\OS2", "H10KID.EXE", sizeof out);
    sp("f.sp_punto", 0, ".;C:\\OS2", "H10KID.EXE", sizeof out);
    sp("f.sp_relativo", 0, "..\\SUB", "H10KID.EXE", sizeof out);

    /* DosExecPgm from C:\H10R1\F (no H10KID.EXE there), E: in \H10F. */
    s0_dec("f.cd_f", "cd_rc", DosSetCurrentDir("C:\\H10R1\\F"));
    s0_dec("f.cd_e", "cd_rc", DosSetCurrentDir("E:\\H10F"));
    ex("f.ex_relativo", "SUB\\H10KID.EXE");
    ex("f.ex_punto", ".\\SUB\\H10KID.EXE");
    ex("f.ex_arriba", "..\\H10KID.EXE");
    ex("f.ex_sin_ext", "SUB\\H10KID");
    ex("f.ex_solo_nombre", "H10KID.EXE");
    ex("f.ex_solo_sin_ext", "H10KID");
    ex("f.ex_unidad_rel", "E:H10KID.EXE");
    ex("f.ex_barra", "C:/H10R1/F/SUB/H10KID.EXE");
    ex("f.ex_noexiste", "SUB\\NOEXISTE.EXE");
    ex_open("f.ex_abierto_rw", OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE);
    ex_open("f.ex_abierto_dw", OPEN_SHARE_DENYWRITE | OPEN_ACCESS_READWRITE);
    ex_open("f.ex_abierto_r", OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY);
    s0_dec("f.cd_fin", "cd_rc", DosSetCurrentDir("C:\\H10R1"));
    s0_dec("fin", "ok", 1);
    return 0;
}
