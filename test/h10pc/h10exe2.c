/*
 * H10EXE2.EXE (Spec H10, ArcaOS session before H10c, item 2e; I-10):
 * pObjname of DosExecPgm on the errors of a load other than error 32 on an
 * EXE, which R1 observed. No keys needed. Run from C:\H10PC:
 *   H10EXE2 > C:\H10PC\EXE2.TXT
 * Before each call the 128 bytes of pObjname are filled with '#' and a final
 * zero; «fail» is the text up to the first zero and «fail_len» its length, so
 * that what DosExecPgm writes, its terminator included, shows.
 * The argument «a» runs only the case of a drive without a medium (A:), which
 * may show a hard-error window; it goes in the keyboard part:
 *   H10EXE2 a >> C:\H10PC\EXE2.TXT
 */

#include "h10pc.h"

#define D "C:\\H10PC\\"

static unsigned char junk[64];

static void ex(const char *caso, const char *exe, ULONG cb)
{
    char fail[PC_FAIL];
    RESULTCODES r;
    APIRET rc;
    ULONG n = 0;
    s0_texto(caso, "exe", exe, 200);
    s0_dec(caso, "cb", cb);
    rc = pc_exec(EXEC_SYNC, exe, h10_cat(caso, " 0"), &r, fail, cb);
    while (n < PC_FAIL - 1 && fail[n] != 0)
        n++;
    s0_dec(caso, "exec_rc", rc);
    s0_texto(caso, "fail", fail, PC_FAIL - 1);
    s0_dec(caso, "fail_len", n);
    s0_hex(caso, "code_terminate", r.codeTerminate);
    s0_hex(caso, "code_result", r.codeResult);
}

static void cd(const char *caso, const char *d)
{
    s0_texto(caso, "cd", d, 200);
    s0_dec(caso, "cd_rc", DosSetCurrentDir(d));
}

/* Copies the first n bytes of from into to. */
static APIRET head(const char *from, const char *to, ULONG n)
{
    static unsigned char b[512];
    ULONG fh, action, got = 0;
    APIRET rc = DosOpen(from, &fh, &action, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS | OPEN_ACTION_FAIL_IF_NEW,
                        OPEN_R_DENYNONE, 0);
    if (rc != 0)
        return rc;
    rc = DosRead(fh, b, n, &got);
    DosClose(fh);
    return rc != 0 ? rc : h10_write_file(to, b, got);
}

/* x9: the DLL of H10XS.EXE open by this process with mode. */
static void dll_open(const char *caso, ULONG mode)
{
    ULONG fh = NADA, action;
    APIRET rc = DosOpen(D "MS\\H10MS.DLL", &fh, &action, 0, FILE_NORMAL,
                        OPEN_ACTION_OPEN_IF_EXISTS | OPEN_ACTION_FAIL_IF_NEW, mode, 0);
    s0_hex(caso, "open_mode", mode);
    s0_dec(caso, "open_rc", rc);
    ex(caso, D "H10XS.EXE", PC_FAIL - 1);
    if (rc == 0)
        s0_dec(caso, "close_rc", DosClose(fh));
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG i;
    if (s0_es(s0_args(e->linea), "a")) {
        h10_screen("H10EXE2 a: DosExecPgm of A:\\H10X.EXE. If a window appears, note its text and choose the option "
                   "that returns an error to the program.");
        s0_ini("H10EXE2");
        ex("x13.unidad_a", "A:\\H10X.EXE", PC_FAIL - 1);
        s0_dec("fin_a", "ok", 1);
        h10_screen("H10EXE2 a: end");
        return 0;
    }
    h10_screen("H10EXE2: start (no keys needed)");
    s0_ini("H10EXE2");
    cd("prep", "C:\\H10PC");
    s0_dec("prep", "mkdir_rc", DosCreateDir(D "X", 0));
    s0_dec("prep", "mkdir_rc", DosCreateDir(D "MJ", 0));
    for (i = 0; i < sizeof junk; i++)
        junk[i] = (unsigned char)('a' + i % 26);
    s0_dec("prep", "junk_rc", h10_write_file(D "X\\JUNK.EXE", junk, sizeof junk));
    s0_dec("prep", "empty_rc", h10_write_file(D "X\\VACIO.EXE", junk, 0));
    s0_dec("prep", "head_rc", head(D "H10XD.EXE", D "X\\CORTO.EXE", 200));
    s0_dec("prep", "mz_rc", head(D "H10XD.EXE", D "X\\MZ.EXE", 64));
    s0_dec("prep", "junkdll_rc", h10_write_file(D "MJ\\H10MJ.DLL", junk, sizeof junk));

    ex("x1.noexiste", D "NOEXISTE.EXE", PC_FAIL - 1);
    ex("x1b.noexiste_rel", "NOEXISTE.EXE", PC_FAIL - 1);
    ex("x2.sin_dir", D "NODIR\\X.EXE", PC_FAIL - 1);
    ex("x3.basura", D "X\\JUNK.EXE", PC_FAIL - 1);
    ex("x4.corto", D "X\\CORTO.EXE", PC_FAIL - 1);
    ex("x4b.solo_mz", D "X\\MZ.EXE", PC_FAIL - 1);
    ex("x5.vacio", D "X\\VACIO.EXE", PC_FAIL - 1);
    ex("x6.sin_dll", D "H10XD.EXE", PC_FAIL - 1);
    cd("x7.sin_import", D "MA");
    ex("x7.sin_import", D "H10XI.EXE", PC_FAIL - 1);
    cd("x8.cadena", D "MF");
    ex("x8.cadena", D "H10XC.EXE", PC_FAIL - 1);
    cd("x9.dll_abierta", D "MS");
    dll_open("x9.dll_rw", OPEN_RW_DENYNONE);
    dll_open("x9b.dll_rw_dw", OPEN_RW_DENYWRITE);
    dll_open("x9c.dll_r", OPEN_R_DENYNONE);
    cd("x10.dll_basura", D "MJ");
    ex("x10.dll_basura", D "H10XJ.EXE", PC_FAIL - 1);
    cd("x11.corto", "C:\\H10PC");
    ex("x11.cb4_dll", D "H10XD.EXE", 4);
    ex("x11b.cb0_dll", D "H10XD.EXE", 0);
    ex("x11c.cb4_exe", D "NOEXISTE.EXE", 4);
    cd("x11d.cb4_import", D "MA");
    ex("x11d.cb4_import", D "H10XI.EXE", 4);
    cd("x12.directorio", "C:\\H10PC");
    ex("x12.directorio", D "X", PC_FAIL - 1);
    s0_dec("fin", "ok", 1);
    h10_screen("H10EXE2: end");
    return 0;
}
