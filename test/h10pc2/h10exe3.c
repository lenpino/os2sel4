/*
 * H10EXE3.EXE (Spec H10, ArcaOS session before H10c, second round; I-10;
 * report docs/investigacion/h10/2026-12-20-pre-h10c/, section 8): what the
 * first round left open on the errors of a load.
 *   - Where 191 ends and 193 begins: files that start with other signatures,
 *     an MZ header whose new header is missing or of another kind, and the
 *     same faults in a DLL.
 *   - The rule of a short cbObjname, with more sizes.
 *   - Other forms of a missing EXE: a relative missing directory, a drive
 *     that does not exist, a wildcard and a name without extension.
 *   - A device failure: the session leaves drive A: without a diskette (in
 *     the first round it held S12-LLENO.IMG, so A:\H10X.EXE gave 2).
 * Before each call the 128 bytes of pObjname are filled with '#' and a final
 * zero (pc_exec), as in H10EXE2. No keys needed:
 *   H10EXE3 > C:\H10PC\EXE3.TXT
 * The argument «a» runs only the cases of drive A:, which may show a
 * hard-error window; it goes in the keyboard part:
 *   H10EXE3 a >> C:\H10PC\EXE3.TXT
 */

#include "h10pc2.h"

#define D "C:\\H10PC\\"

static unsigned char img[256];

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

/* img: zeros, the two bytes a b at offset 0, and, when lfanew is not 0, the
 * 32-bit e_lfanew at offset 0x3C and the four bytes of sig at 0x40. */
static void mk(const char *a2, ULONG lfanew, const char *sig)
{
    ULONG i;
    s0_llenar(img, 0, sizeof img);
    img[0] = (unsigned char)a2[0];
    img[1] = (unsigned char)a2[1];
    if (lfanew != 0) {
        img[0x3C] = (unsigned char)(lfanew & 0xFF);
        img[0x3D] = (unsigned char)((lfanew >> 8) & 0xFF);
    }
    for (i = 0; sig != 0 && i < 4; i++)
        img[0x40 + i] = (unsigned char)sig[i];
}

static void mkfile(const char *caso, const char *name, ULONG n)
{
    s0_texto(caso, "file", name, 100);
    s0_dec(caso, "file_bytes", n);
    s0_bytes(caso, "file_head", img, n < 8 ? n : 8);
    s0_dec(caso, "file_rc", h10_write_file(name, img, n));
}

/* The four files of signatures, written as name (EXE) and as the DLL of a
 * module directory. */
static void sigs(const char *pre, const char *exe, const char *dll, int which)
{
    switch (which) {
    case 0: /* «LX» and zeros: an LX header without an MZ stub */
        mk("LX", 0, 0);
        break;
    case 1: /* «NE» and zeros */
        mk("NE", 0, 0);
        break;
    case 2: /* MZ, e_lfanew 0x40, «NE» there */
        mk("MZ", 0x40, "NE\0\0");
        break;
    case 3: /* MZ, e_lfanew 0x40, «PE\0\0» there */
        mk("MZ", 0x40, "PE\0\0");
        break;
    case 4: /* MZ, e_lfanew 0x1000, beyond the end of the file */
        mk("MZ", 0x1000, 0);
        break;
    case 5: /* MZ, e_lfanew 0x40, «LX» there and zeros */
        mk("MZ", 0x40, "LX\0\0");
        break;
    default: /* MZ, e_lfanew 0: a DOS program header without code */
        mk("MZ", 0, 0);
        break;
    }
    if (exe != 0)
        mkfile(pre, exe, 128);
    if (dll != 0)
        mkfile(pre, dll, 128);
}

static void run_a(void)
{
    char obj[PC_FAIL];
    ULONG hmod = NADA, n = 0;
    APIRET rc;
    s0_dec("d1.sin_ventana", "doserror_rc", DosError(FERR_DISABLEHARDERR | FERR_ENABLEEXCEPTION));
    ex("d1.sin_ventana", "A:\\H10X.EXE", PC_FAIL - 1);
    pc_open("d1b.open", "a", "A:\\H10X.EXE", OPEN_R_DENYNONE);
    s0_llenar(obj, '#', PC_FAIL - 1);
    obj[PC_FAIL - 1] = 0;
    rc = DosLoadModule(obj, PC_FAIL - 1, "A:\\H10MA.DLL", &hmod);
    while (n < PC_FAIL - 1 && obj[n] != 0)
        n++;
    s0_dec("d1c.dll", "load_rc", rc);
    s0_texto("d1c.dll", "fail", obj, PC_FAIL - 1);
    s0_dec("d1c.dll", "fail_len", n);
    s0_dec("d2.con_ventana", "doserror_rc", DosError(FERR_ENABLEHARDERR | FERR_ENABLEEXCEPTION));
    h10_screen("H10EXE3 a: a window may appear now. Note its text and choose the option that returns an error "
               "to the program.");
    ex("d2.con_ventana", "A:\\H10X.EXE", PC_FAIL - 1);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    static const char *const ycases[7] = {"y1.lx", "y2.ne", "y3.mz_ne", "y4.mz_pe", "y5.mz_lejos", "y6.mz_lx",
                                          "y7.mz_dos"};
    static const char *const yexes[7] = {D "Y\\LX.EXE", D "Y\\NE.EXE", D "Y\\MZNE.EXE", D "Y\\MZPE.EXE",
                                         D "Y\\MZLEJOS.EXE", D "Y\\MZLX.EXE", D "Y\\MZDOS.EXE"};
    static const char *const kcases[5] = {"k1.cb1", "k2.cb2", "k3.cb5", "k4.cb6", "k5.cb7"};
    static const ULONG cbs[5] = {1, 2, 5, 6, 7};
    ULONG i;
    if (s0_es(s0_args(e->linea), "a")) {
        h10_screen("H10EXE3 a: start. Drive A: must have no diskette.");
        s0_ini("H10EXE3");
        run_a();
        s0_dec("fin_a", "ok", 1);
        h10_screen("H10EXE3 a: end");
        return 0;
    }
    h10_screen("H10EXE3: start (no keys needed)");
    s0_ini("H10EXE3");
    cd("prep", "C:\\H10PC");
    s0_dec("prep", "mkdir_y", DosCreateDir(D "Y", 0));
    s0_dec("prep", "mkdir_mk", DosCreateDir(D "MK", 0));
    s0_dec("prep", "mkdir_mk_dll", DosCreateDir(D "MK\\H10MK.DLL", 0));
    s0_dec("prep", "mkdir_mt", DosCreateDir(D "MT", 0));
    s0_dec("prep", "mkdir_mv", DosCreateDir(D "MV", 0));
    s0_dec("prep", "mkdir_mw", DosCreateDir(D "MW", 0));
    s0_dec("prep", "head_mt", head(D "MA\\H10MA.DLL", D "MT\\H10MT.DLL", 200));
    s0_dec("prep", "empty_mv", h10_write_file(D "MV\\H10MV.DLL", img, 0));

    /* y1 to y7: the signatures as an EXE. */
    for (i = 0; i < 7; i++) {
        sigs(ycases[i], yexes[i], 0, (int)i);
        ex(ycases[i], yexes[i], PC_FAIL - 1);
    }
    /* y8, y9: one and two bytes. */
    mk("M\0", 0, 0);
    mkfile("y8.un_byte", D "Y\\UNO.EXE", 1);
    ex("y8.un_byte", D "Y\\UNO.EXE", PC_FAIL - 1);
    mk("MZ", 0, 0);
    mkfile("y9.solo_mz2", D "Y\\MZ2.EXE", 2);
    ex("y9.solo_mz2", D "Y\\MZ2.EXE", PC_FAIL - 1);

    /* z1 to z4: faults of a DLL, each in its own directory (LIBPATH starts
     * with «.»). z1: a directory named H10MK.DLL; z2: the first 200 bytes of
     * H10MA.DLL; z3: an empty file; z4: «LX» and zeros. */
    cd("z1.dll_dir", D "MK");
    ex("z1.dll_dir", D "H10XK.EXE", PC_FAIL - 1);
    cd("z2.dll_corta", D "MT");
    ex("z2.dll_corta", D "H10XT.EXE", PC_FAIL - 1);
    cd("z3.dll_vacia", D "MV");
    ex("z3.dll_vacia", D "H10XV.EXE", PC_FAIL - 1);
    sigs("z4.dll_lx", 0, D "MW\\H10MW.DLL", 0);
    cd("z4.dll_lx", D "MW");
    ex("z4.dll_lx", D "H10XW.EXE", PC_FAIL - 1);
    sigs("z5.dll_mz_ne", 0, D "MW\\H10MW.DLL", 2);
    ex("z5.dll_mz_ne", D "H10XW.EXE", PC_FAIL - 1);

    /* k1 to k5: a short cbObjname, on a missing DLL (H10MZ, 5 characters);
     * k6: on a missing EXE, cbObjname 1. */
    cd("k.corto", "C:\\H10PC");
    for (i = 0; i < 5; i++)
        ex(kcases[i], D "H10XD.EXE", cbs[i]);
    ex("k6.cb1_exe", D "NOEXISTE.EXE", 1);

    /* w1 to w4: other forms of a missing EXE. */
    ex("w1.sin_dir_rel", "NODIR\\X.EXE", PC_FAIL - 1);
    ex("w2.sin_unidad", "Q:\\X.EXE", PC_FAIL - 1);
    ex("w3.comodin", D "H10X?.EXE", PC_FAIL - 1);
    ex("w4.sin_ext", D "H10XD", PC_FAIL - 1);
    s0_dec("fin", "ok", 1);
    h10_screen("H10EXE3: end");
    return 0;
}
