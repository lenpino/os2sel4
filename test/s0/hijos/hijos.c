/*
 * HIJOS.EXE (Spec H7, R0; S0 group L; D-26, D-286): child processes. Dual:
 * the same binary runs in ArcaOS and, once its imports are in the map, in
 * os2sel4. It writes no PID: only APIRET values, termination and result
 * codes, and relations between PIDs (mismo_pid, cualquiera.pids). The
 * expectations come from the constants of bsedos.h and bseerr.h, never from
 * timing; the only timed case (antes) gives its child 2 s to end.
 *
 * Without arguments it is the parent. «HIJOS.EXE H <mode>» is a child, run
 * by the parent and silent (it writes nothing: its handle 1 is the output of
 * the parent):
 *   X <n>  DosExit(EXIT_PROCESS, n)
 *   E      waits until it is killed
 *   F      writes at address 0x10 without an exception handler
 *   D      divides by zero without an exception handler
 *   T      DosExit(EXIT_THREAD, 13) from thread 1, the only thread
 *   N      runs «H G» with EXEC_ASYNCRESULT and ends at once with 21
 *   G      (grandchild) waits 2 s, writes the mark file HIJOS.MRK and ends
 *          with 22
 *   S      waits until the parent creates HIJOS.SEN (checks every 100 ms) and
 *          ends with 7; after 10 s without it, ends with 8
 * Cases of the parent, in this order:
 *   sync        EXEC_SYNC, child X 42
 *   async       EXEC_ASYNC, child X 7; then DosWaitChild(WAIT) on its PID
 *   asyncres    EXEC_ASYNCRESULT, child X 9; DosWaitChild(WAIT) on its PID
 *   vivo        EXEC_ASYNCRESULT, child E: DosWaitChild(NOWAIT), then
 *               DosKillProcess(DKP_PROCESS), DosWaitChild(WAIT) and a
 *               second DosKillProcess on the PID already collected
 *   antes       EXEC_ASYNCRESULT, child X 5; 2 s; DosWaitChild(NOWAIT)
 *   cualquiera  two children X 11 and X 12; DosWaitChild(pid 0, WAIT) twice
 *               (results written as the smaller and the larger, since the
 *               order depends on timing); a third DosWaitChild(NOWAIT)
 *   sin_hijos   DosWaitChild(NOWAIT) and (WAIT) with no child
 *   pid_ajeno   DosWaitChild(NOWAIT) on PID 1 and on 0x7FFF, not children
 *   invalidos   action 2 and option 2
 *   acceso      EXEC_SYNC, child F (codes of an unhandled access violation)
 *   division    EXEC_SYNC, child D
 *   harderror   EXEC_SYNC, EXERNOM.EXE (imports a name that does not exist)
 *   hilo1       EXEC_SYNC, child T
 *   nieto       EXEC_ASYNCRESULT, child N: its codes; the mark file right
 *               after (the grandchild still waits); DosWaitChild with
 *               DCWA_PROCESSTREE on the child; DosWaitChild(pid 0, NOWAIT);
 *               4 s later, the mark file again
 *   async_vivo  (Spec H7, R1; pending of R0 before R2) EXEC_ASYNC, child S,
 *               alive until the parent creates HIJOS.SEN: DosWaitChild(NOWAIT)
 *               on its PID while it lives, then the signal and
 *               DosWaitChild(WAIT) on its PID; the result tells whether the
 *               wait ended with the child (7) or without waiting
 */

#include "s0.h"

#define ERROR_CHILD_NOT_COMPLETE 129u
#define NADA 0xEEEEEEEEu
#define MARCA "HIJOS.MRK"
#define SENAL "HIJOS.SEN"

static char objeto[64];
static char args[64];

/* "<prog>\0<arguments>\0\0" in args. */
static const char *armar(const char *prog, const char *a)
{
    char *d = args;

    while ((*d++ = *prog++) != 0)
        ;
    while ((*d++ = *a++) != 0)
        ;
    *d = 0;
    return args;
}

static APIRET exec(ULONG flag, const char *prog, const char *a, RESULTCODES *r)
{
    s0_llenar(objeto, 0, sizeof objeto);
    r->codeTerminate = r->codeResult = NADA;
    return DosExecPgm(objeto, sizeof objeto, flag, armar(prog, a), 0, r, prog);
}

static ULONG numero(const char *s)
{
    ULONG n = 0;

    while (*s == ' ')
        s++;
    while (*s >= '0' && *s <= '9')
        n = n * 10 + (ULONG)(*s++ - '0');
    return n;
}

/* --- Child ----------------------------------------------------------------- */

static volatile ULONG cero;

static ULONG hijo(const char *m, const char *entorno)
{
    RESULTCODES r;
    ULONG h, accion, n;

    switch (*m) {
    case 'X':
        return numero(m + 1);
    case 'E':
        for (;;)
            DosSleep(1000);
    case 'F':
        *(volatile ULONG *)0x10 = 1;
        return 1;
    case 'D':
        return 100 / cero;
    case 'T':
        DosExit(EXIT_THREAD, 13);
        return 1;
    case 'N':
        exec(EXEC_ASYNCRESULT, "HIJOS.EXE", "H G", &r);
        return 21;
    case 'S':
        for (n = 0; n < 100; n++) {
            if (DosOpen(s0_temporal(entorno, SENAL), &h, &accion, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS,
                        OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY, 0) == 0) {
                DosClose(h);
                return 7;
            }
            DosSleep(100);
        }
        return 8;
    case 'G':
        DosSleep(2000);
        if (DosOpen(s0_temporal(entorno, MARCA), &h, &accion, 0, FILE_NORMAL,
                    OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                    OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0) == 0) {
            DosWrite(h, "G", 1, &n);
            DosClose(h);
        }
        return 22;
    }
    return 2;
}

/* --- Parent ---------------------------------------------------------------- */

static void codigos(const char *c, const RESULTCODES *r)
{
    s0_dec(c, "terminate", r->codeTerminate);
    s0_dec(c, "result", r->codeResult);
}

/* DosWaitChild on pid; writes its APIRET and, if 0, the codes and whether the PID is the one asked. */
static APIRET esperar(const char *c, const char *campo, ULONG accion, ULONG opcion, ULONG pid, RESULTCODES *r,
                      ULONG *ppid)
{
    APIRET rc;

    r->codeTerminate = r->codeResult = NADA;
    *ppid = NADA;
    rc = DosWaitChild(accion, opcion, r, ppid, pid);
    s0_dec(c, campo, rc);
    return rc;
}

static APIRET marca(const char *entorno)
{
    ULONG h, accion;
    APIRET rc;

    rc = DosOpen(s0_temporal(entorno, MARCA), &h, &accion, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY, 0);
    if (rc == 0)
        DosClose(h);
    return rc;
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    const char *a = s0_args(e->linea);
    RESULTCODES r, w;
    ULONG pid, pid2, ppid, ppid2;
    APIRET rc;

    if (a[0] == 'H' && a[1] == ' ')
        return hijo(a + 2, e->entorno);
    s0_ini("HIJOS");

    rc = exec(EXEC_SYNC, "HIJOS.EXE", "H X 42", &r);
    s0_dec("sync", "exec", rc);
    codigos("sync", &r);

    rc = exec(EXEC_ASYNC, "HIJOS.EXE", "H X 7", &r);
    s0_dec("async", "exec", rc);
    s0_dec("async", "pid_no_cero", r.codeTerminate != 0 && r.codeTerminate != NADA);
    s0_hex("async", "result_campo", r.codeResult);
    pid = r.codeTerminate;
    if (esperar("async", "espera", DCWA_PROCESS, DCWW_WAIT, pid, &w, &ppid) == 0) {
        codigos("async", &w);
        s0_dec("async", "mismo_pid", ppid == pid);
    }

    rc = exec(EXEC_ASYNCRESULT, "HIJOS.EXE", "H X 9", &r);
    s0_dec("asyncres", "exec", rc);
    s0_dec("asyncres", "pid_no_cero", r.codeTerminate != 0 && r.codeTerminate != NADA);
    s0_hex("asyncres", "result_campo", r.codeResult);
    pid = r.codeTerminate;
    if (esperar("asyncres", "espera", DCWA_PROCESS, DCWW_WAIT, pid, &w, &ppid) == 0) {
        codigos("asyncres", &w);
        s0_dec("asyncres", "mismo_pid", ppid == pid);
    }

    rc = exec(EXEC_ASYNCRESULT, "HIJOS.EXE", "H E", &r);
    s0_dec("vivo", "exec", rc);
    pid = r.codeTerminate;
    esperar("vivo", "nowait", DCWA_PROCESS, DCWW_NOWAIT, pid, &w, &ppid);
    s0_hex("vivo", "nowait_terminate", w.codeTerminate);
    s0_dec("vivo", "kill", DosKillProcess(DKP_PROCESS, pid));
    if (esperar("vivo", "espera", DCWA_PROCESS, DCWW_WAIT, pid, &w, &ppid) == 0) {
        codigos("vivo", &w);
        s0_dec("vivo", "mismo_pid", ppid == pid);
    }
    s0_dec("vivo", "kill_recogido", DosKillProcess(DKP_PROCESS, pid));

    rc = exec(EXEC_ASYNCRESULT, "HIJOS.EXE", "H X 5", &r);
    s0_dec("antes", "exec", rc);
    pid = r.codeTerminate;
    DosSleep(2000);
    if (esperar("antes", "nowait", DCWA_PROCESS, DCWW_NOWAIT, pid, &w, &ppid) == 0) {
        codigos("antes", &w);
        s0_dec("antes", "mismo_pid", ppid == pid);
    }

    rc = exec(EXEC_ASYNCRESULT, "HIJOS.EXE", "H X 11", &r);
    s0_dec("cualquiera", "exec1", rc);
    pid = r.codeTerminate;
    rc = exec(EXEC_ASYNCRESULT, "HIJOS.EXE", "H X 12", &r);
    s0_dec("cualquiera", "exec2", rc);
    pid2 = r.codeTerminate;
    esperar("cualquiera", "espera1", DCWA_PROCESS, DCWW_WAIT, 0, &r, &ppid);
    esperar("cualquiera", "espera2", DCWA_PROCESS, DCWW_WAIT, 0, &w, &ppid2);
    s0_dec("cualquiera", "terminate1", r.codeTerminate);
    s0_dec("cualquiera", "terminate2", w.codeTerminate);
    s0_dec("cualquiera", "result_menor", r.codeResult < w.codeResult ? r.codeResult : w.codeResult);
    s0_dec("cualquiera", "result_mayor", r.codeResult < w.codeResult ? w.codeResult : r.codeResult);
    s0_dec("cualquiera", "pids", (ppid == pid && ppid2 == pid2) || (ppid == pid2 && ppid2 == pid));
    s0_dec("cualquiera", "pid_con_su_result",
           (ppid == pid && r.codeResult == 11) || (ppid == pid2 && r.codeResult == 12));
    esperar("cualquiera", "espera3", DCWA_PROCESS, DCWW_NOWAIT, 0, &r, &ppid);

    esperar("sin_hijos", "nowait", DCWA_PROCESS, DCWW_NOWAIT, 0, &r, &ppid);
    esperar("sin_hijos", "wait", DCWA_PROCESS, DCWW_WAIT, 0, &r, &ppid);

    esperar("pid_ajeno", "pid1", DCWA_PROCESS, DCWW_NOWAIT, 1, &r, &ppid);
    esperar("pid_ajeno", "pid7fff", DCWA_PROCESS, DCWW_NOWAIT, 0x7FFF, &r, &ppid);

    esperar("invalidos", "accion2", 2, DCWW_NOWAIT, 0, &r, &ppid);
    esperar("invalidos", "opcion2", DCWA_PROCESS, 2, 0, &r, &ppid);

    rc = exec(EXEC_SYNC, "HIJOS.EXE", "H F", &r);
    s0_dec("acceso", "exec", rc);
    codigos("acceso", &r);
    rc = exec(EXEC_SYNC, "HIJOS.EXE", "H D", &r);
    s0_dec("division", "exec", rc);
    codigos("division", &r);
    rc = exec(EXEC_SYNC, "EXERNOM.EXE", "", &r);
    s0_dec("harderror", "exec", rc);
    codigos("harderror", &r);
    rc = exec(EXEC_SYNC, "HIJOS.EXE", "H T", &r);
    s0_dec("hilo1", "exec", rc);
    codigos("hilo1", &r);

    DosDelete(s0_temporal(e->entorno, MARCA));
    rc = exec(EXEC_ASYNCRESULT, "HIJOS.EXE", "H N", &r);
    s0_dec("nieto", "exec", rc);
    pid = r.codeTerminate;
    if (esperar("nieto", "espera", DCWA_PROCESS, DCWW_WAIT, pid, &w, &ppid) == 0)
        codigos("nieto", &w);
    s0_dec("nieto", "marca_antes", marca(e->entorno));
    esperar("nieto", "arbol", DCWA_PROCESSTREE, DCWW_NOWAIT, pid, &w, &ppid);
    esperar("nieto", "cualquiera", DCWA_PROCESS, DCWW_NOWAIT, 0, &w, &ppid);
    DosSleep(4000);
    s0_dec("nieto", "marca_despues", marca(e->entorno));
    DosDelete(s0_temporal(e->entorno, MARCA));

    DosDelete(s0_temporal(e->entorno, SENAL));
    rc = exec(EXEC_ASYNC, "HIJOS.EXE", "H S", &r);
    s0_dec("async_vivo", "exec", rc);
    pid = r.codeTerminate;
    esperar("async_vivo", "nowait", DCWA_PROCESS, DCWW_NOWAIT, pid, &w, &ppid);
    {
        ULONG h = 0, accion;

        s0_dec("async_vivo", "senal", DosOpen(s0_temporal(e->entorno, SENAL), &h, &accion, 0, FILE_NORMAL,
                                              OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                                              OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0));
        DosClose(h);
    }
    if (esperar("async_vivo", "espera", DCWA_PROCESS, DCWW_WAIT, pid, &w, &ppid) == 0) {
        codigos("async_vivo", &w);
        s0_dec("async_vivo", "mismo_pid", ppid == pid);
    }
    DosSleep(1500);   /* without a wait, the child ends with the signal: let it go before the file goes */
    DosDelete(s0_temporal(e->entorno, SENAL));
    return 0;
}
