/*
 * H10MX.EXE (Spec H10, «Maintenance after H10c», item 3; D-203, precisions
 * of 21 and 22 December 2026): the guest of the contrast image h10mx, run
 * once by the startup list from the bootfs, with PATH=C:\H10MX\BIN
 * (test/h10mx/README.md).
 *
 * First the probes of the two ArcaOS sessions before H10c, from C:\H10PC on
 * the FAT16 volume, as in those sessions: H10EXE2.EXE of the first one (the
 * same binary) and H10EXE3M.EXE, test/h10pc2/h10exe3.c built for os2sel4
 * (os2sel4 has no DosError, which only its mode «a» calls). They write their
 * lines on the handle 1 they inherit (COM1); scripts/h10mx_contrastar.py
 * contrasts them with EXE2.TXT and EXE3.TXT.
 *
 * Then its own cases, «S0 H10MX.<case> <field>=<value>», checked against
 * fixed values:
 *   d.path      a directory PROG.EXE in the current directory C:\H10MX\D, the
 *               file in PATH: the one of PATH runs (0), and writes its
 *               module name (H10KID.EXE «exe»);
 *   d.sinpath   the same without PATH (a child H10MX.EXE «sinpath» with an
 *               environment without PATH): 5;
 *   d.comodin   PRO?.EXE: 206;
 *   m, l, w     the first candidate, C:\H10MX\<M|L|W>\PROG.EXE, is not LX
 *               (193), cannot be read (21: the injected read failure of
 *               servers/files/disco.c) or is open for writing (32), and a
 *               valid PROG.EXE is in PATH: the error, with the full path,
 *               and the program of PATH does not run (no «H10KID.<case>»
 *               line); after each one an
 *               open for writing of the file works (no hold is left);
 *   htype.*     DosQueryHType of the console (handle 1), a file and the two
 *               ends of a pipe (I-12: the values do not change).
 * Last, «S0 H10MX.fin ok=1». Constants: docs/fuentes.md, the rows of
 * test/s0/lib/s0.h, of H10 R1 and of the sessions before H10c.
 */

#include "h10.h"

static char objeto[80];

/* "<prog>\0<arg>\0\0" in a. */
static const char *armar(char *a, const char *prog, const char *arg)
{
    char *d = a;

    while ((*d++ = *prog++) != 0)
        ;
    while (arg != 0 && (*d++ = *arg++) != 0)
        ;
    *d = 0;
    return a;
}

static void ejecutar(const char *caso, const char *ruta, const char *arg, const char *env)
{
    char a[48];
    RESULTCODES r;
    APIRET rc;

    s0_llenar(objeto, 0, sizeof objeto);
    r.codeTerminate = r.codeResult = 0xEEEEEEEEu;
    rc = DosExecPgm(objeto, sizeof objeto, EXEC_SYNC, armar(a, ruta, arg), env, &r, ruta);
    s0_dec(caso, "exec_rc", rc);
    s0_texto(caso, "objeto", objeto, sizeof objeto - 1);
    if (rc == 0) {
        s0_hex(caso, "code_terminate", r.codeTerminate);
        s0_hex(caso, "code_result", r.codeResult);
    }
}

static APIRET abrir(const char *ruta, ULONG modo, ULONG *h)
{
    ULONG accion;

    return DosOpen(ruta, h, &accion, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS | OPEN_ACTION_FAIL_IF_NEW, modo, 0);
}

/* No hold is left on ruta: an open for writing works (D-343, 5). */
static void sin_retencion(const char *caso, const char *ruta)
{
    ULONG h = 0;
    APIRET rc = abrir(ruta, OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, &h);

    s0_dec(caso, "retenido_rc", rc);
    if (rc == 0)
        DosClose(h);
}

static void htype(const char *caso, ULONG h)
{
    ULONG tipo = 0xEEEEEEEEu, attr = 0xEEEEEEEEu;

    s0_dec(caso, "rc", DosQueryHType(h, &tipo, &attr));
    s0_hex(caso, "tipo", tipo);
    s0_hex(caso, "attr", attr);
}

static void propios(void)
{
    ULONG h = 0, hw = 0, hr = 0, hl = 0;
    APIRET rc;

    s0_dec("d", "dir_rc", DosSetCurrentDir("C:\\H10MX\\D"));
    ejecutar("d.path", "PROG.EXE", "exe d.path", 0);
    ejecutar("d.sinpath", "D:\\H10MX.EXE", "sinpath", "X=1\0");
    ejecutar("d.comodin", "PRO?.EXE", 0, 0);

    s0_dec("m", "dir_rc", DosSetCurrentDir("C:\\H10MX\\M"));
    ejecutar("m", "PROG.EXE", "exe m", 0);
    sin_retencion("m", "C:\\H10MX\\M\\PROG.EXE");
    s0_dec("l", "dir_rc", DosSetCurrentDir("C:\\H10MX\\L"));
    ejecutar("l", "PROG.EXE", "exe l", 0);
    sin_retencion("l", "C:\\H10MX\\L\\PROG.EXE");
    s0_dec("w", "dir_rc", DosSetCurrentDir("C:\\H10MX\\W"));
    rc = abrir("C:\\H10MX\\W\\PROG.EXE", OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, &h);
    s0_dec("w", "open_rc", rc);
    ejecutar("w", "PROG.EXE", "exe w", 0);
    if (rc == 0)
        s0_dec("w", "close_rc", DosClose(h));
    sin_retencion("w", "C:\\H10MX\\W\\PROG.EXE");

    htype("htype.consola", 1);
    rc = abrir("C:\\H10MX\\M\\PROG.EXE", OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY, &hl);
    s0_dec("htype.archivo", "open_rc", rc);
    htype("htype.archivo", hl);
    if (rc == 0)
        DosClose(hl);
    rc = DosCreatePipe(&hr, &hw, 512);
    s0_dec("htype.pipe", "create_rc", rc);
    htype("htype.lectura", hr);
    htype("htype.escritura", hw);
    if (rc == 0) {
        DosClose(hr);
        DosClose(hw);
    }
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    if (s0_es(s0_args(e->linea), "sinpath")) {
        /* The child of d.sinpath: its environment has no PATH, its current directory is C:\H10MX\D. */
        s0_nombre("H10MX");
        ejecutar("d.sinpath.hijo", "PROG.EXE", "exe d.sinpath", 0);
        return 0;
    }
    s0_ini("H10MX");
    s0_dec("prep", "disk_rc", DosSetDefaultDisk(3));
    s0_dec("prep", "dir_rc", DosSetCurrentDir("\\H10PC"));
    ejecutar("h10exe2", "H10EXE2.EXE", 0, 0);
    ejecutar("h10exe3", "H10EXE3M.EXE", 0, 0);
    propios();
    s0_dec("fin", "ok", 1);
    return 0;
}
