/*
 * H10B.EXE (Spec H10, H10b; D-344, 7, and its precisions of 18 December
 * 2026): the guest of the contrast image h10b, run once by the startup list
 * from the bootfs. As the session of H10 R1 in ArcaOS
 * (docs/investigacion/h10/2026-12-17-r1/arcaos.md: «C:», «CD \H10R1», then
 * each probe), it makes C: the current drive and \H10R1 its current
 * directory, and runs H10DIR.EXE, H10FIND.EXE and H10EXEC.EXE of C:\H10R1
 * with DosExecPgm (EXEC_SYNC), by their relative names. H10EXEC.EXE receives
 * PATH=C:\H10R1\F\SUB;D:\ (in R1, «SET PATH=C:\H10R1\F\SUB;%PATH%»). The
 * probes write their lines on the handle 1 they inherit (COM1); after each
 * one H10B.EXE writes «S0 H10B.<probe> exec_rc=...».
 *
 * Then the case «letras» (precision 1 of D-344): C: and E: name the same
 * volume, so they reach the same files with the same identities and the same
 * sharing restrictions. C:\H10R1\B.TXT, which H10DIR.EXE creates, is opened
 * through C: with deny-write; through E: an open for writing gives 32 and an
 * open for reading works. C:\H10R1\H10KID.EXE is opened for writing through
 * C:; DosExecPgm of E:\H10R1\H10KID.EXE gives 32 (D-343, 5), and after the
 * close it runs. Last, «S0 H10B.fin ok=1».
 * H10DLL.EXE is not run: DosLoadModule is out of H10b (precision 4).
 * Constants: docs/fuentes.md, the rows of test/s0/lib/s0.h and of H10 R1.
 */

#include "h10.h"

static char objeto[80];

/* "<prog>\0\0" in a: the probes take no arguments. */
static const char *armar(char *a, const char *prog)
{
    char *d = a;

    while ((*d++ = *prog++) != 0)
        ;
    *d = 0;
    return a;
}

static void ejecutar(const char *caso, const char *ruta, const char *env)
{
    char a[32];
    RESULTCODES r;
    APIRET rc;

    s0_llenar(objeto, 0, sizeof objeto);
    r.codeTerminate = r.codeResult = 0xEEEEEEEEu;
    rc = DosExecPgm(objeto, sizeof objeto, EXEC_SYNC, armar(a, ruta), env, &r, ruta);
    s0_dec(caso, "exec_rc", rc);
    s0_texto(caso, "objeto", objeto, sizeof objeto - 1);
    s0_hex(caso, "code_terminate", r.codeTerminate);
    s0_hex(caso, "code_result", r.codeResult);
}

static APIRET abrir(const char *ruta, ULONG modo, ULONG *h)
{
    ULONG accion;

    return DosOpen(ruta, h, &accion, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS | OPEN_ACTION_FAIL_IF_NEW, modo, 0);
}

static void letras(void)
{
    ULONG hc = 0, he = 0;
    APIRET rc;

    rc = abrir("C:\\H10R1\\B.TXT", OPEN_SHARE_DENYWRITE | OPEN_ACCESS_READWRITE, &hc);
    s0_dec("letras", "open_c_rc", rc);
    s0_dec("letras", "open_e_write_rc", abrir("E:\\H10R1\\B.TXT", OPEN_SHARE_DENYNONE | OPEN_ACCESS_WRITEONLY, &he));
    rc = abrir("E:\\H10R1\\B.TXT", OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY, &he);
    s0_dec("letras", "open_e_read_rc", rc);
    if (rc == 0)
        DosClose(he);
    s0_dec("letras", "close_c_rc", DosClose(hc));
    rc = abrir("C:\\H10R1\\H10KID.EXE", OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, &hc);
    s0_dec("letras", "open_exe_rc", rc);
    ejecutar("letras_exe", "E:\\H10R1\\H10KID.EXE", 0);
    if (rc == 0)
        s0_dec("letras", "close_exe_rc", DosClose(hc));
    ejecutar("letras_exe_despues", "E:\\H10R1\\H10KID.EXE", 0);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    (void)e;
    s0_ini("H10B");
    s0_dec("prep", "disk_rc", DosSetDefaultDisk(3));
    s0_dec("prep", "dir_rc", DosSetCurrentDir("\\H10R1"));
    ejecutar("h10dir", "H10DIR.EXE", 0);
    ejecutar("h10find", "H10FIND.EXE", 0);
    ejecutar("h10exec", "H10EXEC.EXE", "PATH=C:\\H10R1\\F\\SUB;D:\\\0");
    letras();
    s0_dec("fin", "ok", 1);
    return 0;
}
