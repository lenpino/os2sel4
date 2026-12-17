/*
 * H10DIR.EXE (Spec H10, R1, items 3a and 3b; D-339; U5): current drive and
 * directory, and DosOpen with relative paths, in ArcaOS. Run from C:\H10R1
 * with the H10 copy of the template as E: and H10KID.EXE in C:\H10R1:
 *   H10DIR > C:\H10R1\DIR.TXT
 * It creates C:\H10R1\A, C:\H10R1\A\Sub, E:\H10A and the files of case b.
 * Every case writes the APIRETs and the current drive and directories after
 * it («disk=», «dir_c=», «dir_e=»), so that each one can be read alone.
 *
 * a. Format of DosQueryCurrentDir, a short buffer, case of the name, «.»,
 *    «..», «\», «..» from the root, a path that does not exist, a file used
 *    as a directory, «/», a directory of the drive that is not the current
 *    one, DosSetDefaultDisk; inheritance by a synchronous and an asynchronous
 *    child, also with E: current, and the effect on the parent of a change
 *    made by a child.
 * b. DosOpen of relative names: each file holds its own full name as text,
 *    and the line «text=» says which one was opened.
 */

#include "h10.h"

#define KID "C:\\H10R1\\H10KID.EXE"

static char text[64];

static void mkdir(const char *caso, const char *d)
{
    s0_texto(caso, "mkdir", d, 200);
    s0_dec(caso, "mkdir_rc", DosCreateDir(d, 0));
}

static void file(const char *caso, const char *name)
{
    ULONG n = 0;
    while (name[n])
        n++;
    s0_texto(caso, "file", name, 200);
    s0_dec(caso, "file_rc", h10_write_file(name, name, n));
}

static void cd(const char *caso, const char *d)
{
    s0_texto(caso, "cd", d, 200);
    s0_dec(caso, "cd_rc", DosSetCurrentDir(d));
    h10_dirs(caso);
}

static void disk(const char *caso, ULONG d)
{
    s0_dec(caso, "setdisk", d);
    s0_dec(caso, "setdisk_rc", DosSetDefaultDisk(d));
    h10_dirs(caso);
}

static void short_buffer(const char *caso, ULONG cb)
{
    char b[8];
    ULONG n = cb;
    s0_llenar(b, 0xEE, sizeof b);
    s0_dec(caso, "cb_in", cb);
    s0_dec(caso, "rc", DosQueryCurrentDir(3, b, &n));
    s0_hex(caso, "cb_out", n);
    s0_bytes(caso, "buf", b, sizeof b);
}

static void kid(const char *caso, ULONG flags, const char *args)
{
    char pargs[260];
    char fail[100];
    RESULTCODES r;
    ULONG i = 0, j = 0, pid = 0;
    APIRET rc;
    /* pArg: "H10KID\0<args>\0\0" */
    const char *prog = "H10KID";
    while (prog[j])
        pargs[i++] = prog[j++];
    pargs[i++] = 0;
    for (j = 0; args[j] && i < sizeof pargs - 2; j++)
        pargs[i++] = args[j];
    pargs[i++] = 0;
    pargs[i] = 0;
    r.codeTerminate = r.codeResult = NADA;
    rc = DosExecPgm(fail, sizeof fail, flags, pargs, 0, &r, KID);
    s0_dec(caso, "exec_rc", rc);
    if (rc == 0 && flags == EXEC_ASYNCRESULT) {
        RESULTCODES w;
        w.codeTerminate = w.codeResult = NADA;
        rc = DosWaitChild(DCWA_PROCESS, DCWW_WAIT, &w, &pid, r.codeTerminate);
        s0_dec(caso, "wait_rc", rc);
        r = w;
    }
    s0_hex(caso, "code_terminate", r.codeTerminate);
    s0_hex(caso, "code_result", r.codeResult);
    h10_dirs(caso);
}

static void open_rel(const char *caso, const char *name)
{
    ULONG fh = NADA, action = NADA, got = 0;
    APIRET rc;
    s0_texto(caso, "name", name, 200);
    rc = DosOpen(name, &fh, &action, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS | OPEN_ACTION_FAIL_IF_NEW,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY, 0);
    s0_dec(caso, "open_rc", rc);
    s0_hex(caso, "action", action);
    if (rc == 0) {
        s0_llenar(text, 0, sizeof text);
        s0_dec(caso, "read_rc", DosRead(fh, text, sizeof text - 1, &got));
        s0_texto(caso, "text", text, sizeof text);
        DosClose(fh);
    }
}

static void create_rel(const char *caso, const char *name, const char *check)
{
    ULONG fh = NADA, action = NADA;
    APIRET rc;
    s0_texto(caso, "name", name, 200);
    rc = DosOpen(name, &fh, &action, 0, FILE_NORMAL, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0);
    s0_dec(caso, "create_rc", rc);
    s0_hex(caso, "action", action);
    if (rc == 0)
        DosClose(fh);
    open_rel(caso, check);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    (void)e;
    s0_ini("H10DIR");

    /* Preparation. */
    mkdir("prep", "C:\\H10R1\\A");
    mkdir("prep", "C:\\H10R1\\A\\Sub");
    mkdir("prep", "E:\\H10A");
    file("prep", "C:\\H10R1\\B.TXT");
    file("prep", "C:\\H10R1\\A\\FILE.TXT");
    file("prep", "E:\\H10A\\E.TXT");
    file("prep", "E:\\E0.TXT");

    /* a. Current drive and directory. */
    h10_dirs("a.inicio");
    h10_dir("a.inicio", "dir_0", 0);
    h10_dir("a.inicio", "dir_z", 26);
    h10_dir("a.inicio", "dir_27", 27);
    cd("a.base", "C:\\H10R1");
    short_buffer("a.corto0", 0);
    short_buffer("a.corto1", 1);
    short_buffer("a.corto5", 5);
    short_buffer("a.corto6", 6);
    cd("a.mayus", "c:\\h10r1\\a\\SUB");
    cd("a.mayus2", "C:\\H10R1\\a\\sub");
    cd("a.punto", ".");
    cd("a.puntopunto", "..");
    cd("a.rel", "Sub");
    cd("a.rel_arriba", "..\\..\\H10R1\\A");
    cd("a.raiz", "\\");
    cd("a.raiz_arriba", "..");
    cd("a.noexiste", "C:\\H10R1\\NOEXISTE");
    cd("a.noexiste2", "C:\\H10R1\\NOEXISTE\\X");
    cd("a.archivo", "C:\\H10R1\\A\\FILE.TXT");
    cd("a.barra", "C:/H10R1/A");
    cd("a.barra_final", "C:\\H10R1\\A\\");
    cd("a.vacio", "");
    cd("a.otra", "E:\\H10A");
    cd("a.otra_rel", "E:..");
    cd("a.otra_rel2", "E:H10A");
    disk("a.disco_e", 5);
    disk("a.disco_0", 0);
    disk("a.disco_27", 27);
    disk("a.disco_c", 3);

    /* a. Inheritance: C: \H10R1\A, E: \H10A, C: current. */
    cd("a.her_prep", "C:\\H10R1\\A");
    cd("a.her_prep", "E:\\H10A");
    kid("a.hijo_sync", EXEC_SYNC, "dir a.hijo_sync_k");
    kid("a.hijo_async", EXEC_ASYNCRESULT, "dir a.hijo_async_k");
    disk("a.her_e", 5);
    kid("a.hijo_e", EXEC_SYNC, "dir a.hijo_e_k");
    disk("a.her_c", 3);
    kid("a.hijo_cambia", EXEC_SYNC, "cd a.hijo_cambia_k C:\\H10R1\\A\\Sub 5");
    kid("a.hijo_cambia_e", EXEC_SYNC, "cd a.hijo_cambia_e_k E:\\ 3");

    /* b. DosOpen with relative names: C: \H10R1\A, E: \H10A, C: current. */
    cd("b.prep", "C:\\H10R1\\A");
    cd("b.prep", "E:\\H10A");
    open_rel("b.rel", "FILE.TXT");
    open_rel("b.punto", ".\\FILE.TXT");
    open_rel("b.arriba", "..\\B.TXT");
    open_rel("b.unidad", "E:E.TXT");
    open_rel("b.unidad_arriba", "E:..\\E0.TXT");
    open_rel("b.unidad_raiz", "E:\\E0.TXT");
    open_rel("b.barra", "C:/H10R1/B.TXT");
    open_rel("b.barra_rel", "../B.TXT");
    open_rel("b.raiz", "\\H10R1\\B.TXT");
    open_rel("b.mixto", "C:\\H10R1\\.\\A\\..\\B.TXT");
    open_rel("b.arriba_raiz", "\\..\\H10R1\\B.TXT");
    open_rel("b.barra_final", "C:\\H10R1\\B.TXT\\");
    open_rel("b.directorio", "C:\\H10R1\\A");
    open_rel("b.minusculas", "file.txt");
    create_rel("b.crear", "NUEVO.TXT", "C:\\H10R1\\A\\NUEVO.TXT");
    create_rel("b.crear_e", "E:NUEVOE.TXT", "E:\\H10A\\NUEVOE.TXT");
    cd("b.fin", "C:\\H10R1");
    s0_dec("fin", "ok", 1);
    return 0;
}
