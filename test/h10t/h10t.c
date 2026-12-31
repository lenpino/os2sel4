/*
 * H10T.EXE (Spec H10, H10e, sections 3 and 4; D-350, 2): the launcher of the
 * image h10t (B only), run once by the startup list from the bootfs. For each
 * session it does what CMD.EXE did in ArcaOS for
 * «H10SH < SESION.TXT > SH.TXT 2>&1» (docs/investigacion/h10/2026-12-17-r1/
 * arcaos.md): C: the current drive and \H10R1 its current directory, handle 0
 * the script, handles 1 and 2 the transcript, and one DosExecPgm (EXEC_SYNC)
 * of H10SH.EXE that waits. It interprets no command.
 *
 * The startup list carries no arguments, so the boot is chosen by what the
 * volume holds (as H9CR3.EXE, test/h9c/h9cr3.c):
 *   C:\H10R1\S5.TXT exists   boot 3, on the full disk: session S5, S5.TXT
 *                            into SH5.TXT (Spec H10SH, 5), and then the
 *                            cases of DosOpen with an initial size (try_create)
 *   C:\H10R1\SH.TXT exists   boot 2: session S3, S3.TXT into SH3.TXT
 *   otherwise                boot 1: session S1, SESION.TXT into SH.TXT,
 *                            then session S2, S2.TXT into SH2.TXT, and
 *                            session S4, S4.TXT into SH4.TXT (Spec H10SH)
 *
 * Its own lines go to COM1 (handle 1 before and after each session), in the
 * format of the S0 probes, «S0 H10T.<case> <field>=<value>»; the last one is
 * «S0 H10T.fin ok=1».
 *
 * The handles are redirected as H10SH.EXE redirects its own (h10sh.c,
 * redirect and restore): the original handles 0 to 2 are saved with
 * DosDupHandle and marked OPEN_FLAGS_NOINHERIT, the files, opened with
 * OPEN_FLAGS_NOINHERIT, are duplicated onto 0, 1 and 2 and closed, and the
 * saved handles are put back after the session.
 * Constants: docs/fuentes.md, the rows of test/s0/lib/s0.h and test/h10/h10.h;
 * NEW_HANDLE, row «Procesos, handles, pipes y excepciones» (as h10sh.c).
 */

#include "h10.h"

#define NEW_HANDLE 0xFFFFFFFFu

#define LEER (OPEN_SHARE_DENYWRITE | OPEN_ACCESS_READONLY | OPEN_FLAGS_NOINHERIT)
#define ESCRIBIR (OPEN_SHARE_DENYWRITE | OPEN_ACCESS_WRITEONLY | OPEN_FLAGS_NOINHERIT)

static char objeto[64];

static APIRET abrir(const char *ruta, ULONG flags, ULONG modo, ULONG *h)
{
    ULONG accion = 0;

    *h = NEW_HANDLE;
    return DosOpen(ruta, h, &accion, 0, FILE_NORMAL, flags, modo, 0);
}

/* The first nonzero of a and b. */
static APIRET primero(APIRET a, APIRET b)
{
    return a != 0 ? a : b;
}

/* One session: H10SH.EXE with handle 0 on entrada and handles 1 and 2 on salida. */
static void sesion(const char *caso, const char *entrada, const char *salida)
{
    ULONG hin, hout, guardado[3], t, k;
    APIRET rc_in, rc_out, rc_dup = 0, rc_vuelta = 0, rc;
    RESULTCODES r;

    s0_dec(caso, "disk_rc", DosSetDefaultDisk(3));
    s0_dec(caso, "dir_rc", DosSetCurrentDir("\\H10R1"));
    rc_in = abrir(entrada, OPEN_ACTION_OPEN_IF_EXISTS | OPEN_ACTION_FAIL_IF_NEW, LEER, &hin);
    s0_dec(caso, "in_rc", rc_in);
    rc_out = abrir(salida, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS, ESCRIBIR, &hout);
    s0_dec(caso, "out_rc", rc_out);
    if (rc_in != 0 || rc_out != 0) {
        if (rc_in == 0)
            DosClose(hin);
        if (rc_out == 0)
            DosClose(hout);
        return;
    }
    for (k = 0; k < 3; k++) {
        guardado[k] = NEW_HANDLE;
        rc_dup = primero(rc_dup, DosDupHandle(k, &guardado[k]));
        rc_dup = primero(rc_dup, DosSetFHState(guardado[k], OPEN_FLAGS_NOINHERIT));
    }
    t = 0;
    rc_dup = primero(rc_dup, DosDupHandle(hin, &t));
    t = 1;
    rc_dup = primero(rc_dup, DosDupHandle(hout, &t));
    t = 2;
    rc_dup = primero(rc_dup, DosDupHandle(hout, &t));
    DosClose(hin);
    DosClose(hout);
    r.codeTerminate = r.codeResult = NADA;
    rc = rc_dup == 0 ? DosExecPgm(objeto, sizeof objeto, EXEC_SYNC, "H10SH.EXE\0", 0, &r, "H10SH.EXE") : NADA;
    for (k = 0; k < 3; k++) {
        t = k;
        rc_vuelta = primero(rc_vuelta, DosDupHandle(guardado[k], &t));
        DosClose(guardado[k]);
    }
    s0_dec(caso, "dup_rc", rc_dup);
    s0_dec(caso, "restore_rc", rc_vuelta);
    s0_dec(caso, "exec_rc", rc);
    s0_hex(caso, "code_terminate", r.codeTerminate);
    s0_hex(caso, "code_result", r.codeResult);
}

/*
 * DosOpen that creates a file with the initial size cb (Spec H10SH, 5 and R4;
 * D-355, 8), on the full volume that S5 leaves: E:\SUBF full and no free
 * cluster. The cases, the calls, their arguments and the lines are those of
 * «H10CB lleno» (test/h10/h10cb.c), which ran in ArcaOS; that program does not
 * run in os2sel4, because it asks DosQueryFSInfo for the unit and the free
 * space. Here the unit is that of the disk of scripts/h10t.py, and the host
 * counts the free clusters. scripts/h10t.py cb compares the lines with those
 * of ArcaOS.
 */
#define UNIT 2048u

static void try_create(const char *c, const char *file, ULONG cb)
{
    ULONG fh = NADA, action = NADA, size = NADA;
    APIRET rc;

    rc = DosOpen(file, &fh, &action, cb, FILE_NORMAL, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_FAIL_IF_EXISTS,
                 OPEN_FLAGS_FAIL_ON_ERROR | OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0);
    s0_dec(c, "create_rc", rc);
    if (rc == 0) {
        s0_dec(c, "action", action);
        s0_dec(c, "seek_rc", DosSetFilePtr(fh, 0, FILE_END, &size));
        s0_dec(c, "size", size);
        s0_dec(c, "close_rc", DosClose(fh));
        s0_dec(c, "delete_rc", DosDelete(file));
    } else {
        /* Nothing must be left: 0 here means that the name exists. */
        rc = DosOpen(file, &fh, &action, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS | OPEN_ACTION_FAIL_IF_NEW,
                     OPEN_FLAGS_FAIL_ON_ERROR | OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY, 0);
        s0_dec(c, "exists_rc", rc);
        if (rc == 0)
            DosClose(fh);
    }
}

static void initial_sizes(void)
{
    static const struct {
        const char *sub, *root;
        ULONG cb;
    } cases[] = { { "s.0", "r.0", 0 },
                  { "s.1", "r.1", 1 },
                  { "s.2048", "r.2048", UNIT },
                  { "s.2049", "r.2049", UNIT + 1u },
                  { "s.65536", "r.65536", 65536u } };
    ULONG i;

    for (i = 0; i < sizeof cases / sizeof cases[0]; i++)
        try_create(cases[i].sub, "E:\\SUBF\\CB.TXT", cases[i].cb);
    for (i = 0; i < sizeof cases / sizeof cases[0]; i++)
        try_create(cases[i].root, "E:\\CB.TXT", cases[i].cb);
}

static int existe(const char *ruta)
{
    ULONG h;

    if (abrir(ruta, OPEN_ACTION_OPEN_IF_EXISTS | OPEN_ACTION_FAIL_IF_NEW, LEER, &h) != 0)
        return 0;
    DosClose(h);
    return 1;
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG n;

    (void)e;
    s0_ini("H10T");
    n = existe("C:\\H10R1\\S5.TXT") ? 3 : existe("C:\\H10R1\\SH.TXT") ? 2 : 1;
    s0_dec("inicio", "arranque", n);
    if (n == 3) {
        sesion("s5", "S5.TXT", "SH5.TXT");
        initial_sizes();
    } else if (n == 2) {
        sesion("s3", "S3.TXT", "SH3.TXT");
    } else {
        sesion("s1", "SESION.TXT", "SH.TXT");
        sesion("s2", "S2.TXT", "SH2.TXT");
        sesion("s4", "S4.TXT", "SH4.TXT");
    }
    s0_dec("fin", "ok", 1);
    return 0;
}
