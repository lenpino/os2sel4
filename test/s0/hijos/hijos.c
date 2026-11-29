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
 *   A      the same as G with the mark file HIJOS.MKA (Spec H7, R2: a mark of
 *          its own, since DosDelete is provisional in os2sel4 and the mark of
 *          «nieto» stays there)
 *   R      (Spec H7, R2; decision 4 of the stop of R2) writes, in the output
 *          of its parent, argv0 (the first string of pArg), the text after
 *          its environment block and the path of DosQueryModuleName; ends
 *          with 0
 *   V      writes the first string of its environment and whether it has
 *          PATH; ends with 0
 *   W <c>  writes, as case <c>, the value of HIJOSVAR in its environment;
 *          ends with 0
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
 *   async_vivo  (Spec H7, R1; pending of R0 before R2) EXEC_ASYNC, child A:
 *               DosWaitChild(WAIT) on its PID right after DosExecPgm; on
 *               return, whether the mark file HIJOS.MKA exists (1: the wait
 *               lasted until the child ended; 0: it returned while the child
 *               lived); then DosWaitChild(NOWAIT) on the same PID
 *   rutas       (Spec H7, R2; decision 4) EXEC_SYNC of «HIJOS.EXE», a name
 *               without path, child R: the pName of the parent, then the
 *               lines of the child (argv0, text after the environment, path
 *               of the module), kept apart
 *   entorno     (Spec H7, R2; decision 1) EXEC_SYNC with pEnv «HIJOSENV=1»,
 *               without PATH, child V: the EXE is still found (the PATH of
 *               the parent), and the child sees only the given environment
 *   vigente     (Spec H7, R2; D-290, 2; D-291, 1) the parent changes HIJOSVAR
 *               of its own environment block from «0» to «1» in place, and
 *               runs child W with pEnv = 0 from thread 1 and from a second
 *               thread: what the child sees is the current content (1) or a
 *               copy of the start (0); then HIJOSVAR goes back to «0».
 *               S0.CMD sets HIJOSVAR=0; without it, «falta» = 1
 *   entorno_path       (Spec H7, R2; decision 1; decision of 29 November
 *               2026) HIJOSP.EXE, a copy of this probe that is only in a
 *               directory of the PATH of the parent (S0.CMD adds Y:\S0\SUB;
 *               in os2sel4, D:\ with the current directory C:\): first,
 *               whether that name opens in the current directory (110: it is
 *               not there); then EXEC_SYNC with pEnv without PATH, child X 31:
 *               it is expected to be found
 *   entorno_hijo_path  the same check for HIJOSN.EXE, only in <directory of
 *               this EXE>\SUBN, which is only in the PATH of the pEnv given
 *               to the child: it is expected not to be found (the APIRET).
 *               ArcaOS only: the image h7 has no subdirectories
 *               (test/s0/hijos/reglas.txt)
 */

#include "s0.h"

#define ERROR_CHILD_NOT_COMPLETE 129u
#define NADA 0xEEEEEEEEu
#define MARCA "HIJOS.MRK"
#define MARCA_A "HIJOS.MKA"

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

static APIRET exec_env(ULONG flag, const char *prog, const char *a, const char *env, RESULTCODES *r)
{
    s0_llenar(objeto, 0, sizeof objeto);
    r->codeTerminate = r->codeResult = NADA;
    return DosExecPgm(objeto, sizeof objeto, flag, armar(prog, a), env, r, prog);
}

static APIRET exec(ULONG flag, const char *prog, const char *a, RESULTCODES *r)
{
    return exec_env(flag, prog, a, 0, r);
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

/* Writes the mark file of the child; G and A differ only in its name. */
static ULONG escribir_marca(const char *entorno, const char *archivo, ULONG codigo)
{
    ULONG h, accion, n;

    DosSleep(2000);
    if (DosOpen(s0_temporal(entorno, archivo), &h, &accion, 0, FILE_NORMAL,
                OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0) == 0) {
        DosWrite(h, "G", 1, &n);
        DosClose(h);
    }
    return codigo;
}

/* The text after the environment block: past its two final zeros (D-38). */
static const char *tras_entorno(const char *entorno)
{
    const char *p = entorno;

    while (p[0] || p[1])
        p++;
    return p + 2;
}

static ULONG hijo(const char *m, const S0_ENTRADA *e)
{
    RESULTCODES r;
    char nombre[260];
    const char *v;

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
    case 'G':
        return escribir_marca(e->entorno, MARCA, 22);
    case 'A':
        return escribir_marca(e->entorno, MARCA_A, 22);
    case 'R':
        s0_nombre("HIJOS");
        s0_texto("rutas", "hijo_argv0", e->linea, 260);
        s0_texto("rutas", "hijo_tras_entorno", tras_entorno(e->entorno), 260);
        s0_llenar(nombre, 0, sizeof nombre);
        s0_dec("rutas", "hijo_modulo_apiret", DosQueryModuleName(e->hmod, sizeof nombre, nombre));
        s0_texto("rutas", "hijo_modulo", nombre, sizeof nombre);
        return 0;
    case 'V':
        s0_nombre("HIJOS");
        s0_texto("entorno", "hijo_primera", e->entorno, 260);
        s0_dec("entorno", "hijo_con_path", s0_entorno(e->entorno, "PATH") != 0);
        return 0;
    case 'W':
        s0_nombre("HIJOS");
        for (v = m + 1; *v == ' '; v++)
            ;
        s0_texto(v, "hijo_hijosvar", s0_entorno(e->entorno, "HIJOSVAR") != 0 ? s0_entorno(e->entorno, "HIJOSVAR")
                                                                             : "falta", 16);
        return 0;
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

static APIRET marca_de(const char *entorno, const char *archivo)
{
    ULONG h, accion;
    APIRET rc;

    rc = DosOpen(s0_temporal(entorno, archivo), &h, &accion, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY, 0);
    if (rc == 0)
        DosClose(h);
    return rc;
}

static APIRET marca(const char *entorno)
{
    return marca_de(entorno, MARCA);
}

/* APIRET of opening a relative name in the current directory: 110 if it is not there (S12). */
static APIRET en_actual(const char *archivo)
{
    ULONG h, accion;
    APIRET rc;

    rc = DosOpen(archivo, &h, &accion, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY, 0);
    if (rc == 0)
        DosClose(h);
    return rc;
}

/* «PATH=<directory of this EXE>\SUBN\0HIJOSENV=1\0\0» in env: a directory that only the child's PATH names. */
static char entorno_subn[300];

static const char *armar_subn(ULONG hmod)
{
    static const char resto[] = "\\SUBN\0HIJOSENV=1\0";
    char *d = entorno_subn, *barra = 0;
    ULONG i;

    s0_llenar(entorno_subn, 0, sizeof entorno_subn);
    for (i = 0; i < 5; i++)
        *d++ = "PATH="[i];
    if (DosQueryModuleName(hmod, 260, d) != 0)
        *d = 0;
    for (; *d; d++)
        if (*d == '\\')
            barra = d;
    if (barra != 0)
        d = barra;
    for (i = 0; i < sizeof resto; i++)
        *d++ = resto[i];
    *d = 0;
    return entorno_subn;
}

/* «vigente» from a second thread: the same DosExecPgm with pEnv = 0 (D-291, 1). */
static RESULTCODES r_hilo;
static APIRET rc_hilo;

static void __syscall hilo_vigente(ULONG param)
{
    (void)param;
    rc_hilo = exec(EXEC_SYNC, "HIJOS.EXE", "H W vigente_hilo", &r_hilo);
}

/* HIJOSVAR of the own environment block, writable in place, or 0 (S0.CMD sets it). */
static char *hijosvar(const char *entorno)
{
    return (char *)s0_entorno(entorno, "HIJOSVAR");
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    const char *a = s0_args(e->linea);
    RESULTCODES r, w;
    ULONG pid, pid2, ppid, ppid2;
    APIRET rc;

    if (a[0] == 'H' && a[1] == ' ')
        return hijo(a + 2, e);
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

    DosDelete(s0_temporal(e->entorno, MARCA_A));
    rc = exec(EXEC_ASYNC, "HIJOS.EXE", "H A", &r);
    s0_dec("async_vivo", "exec", rc);
    pid = r.codeTerminate;
    if (esperar("async_vivo", "espera", DCWA_PROCESS, DCWW_WAIT, pid, &w, &ppid) == 0) {
        codigos("async_vivo", &w);
        s0_dec("async_vivo", "mismo_pid", ppid == pid);
    }
    s0_dec("async_vivo", "marca_al_volver", marca_de(e->entorno, MARCA_A) == 0);
    esperar("async_vivo", "nowait", DCWA_PROCESS, DCWW_NOWAIT, pid, &w, &ppid);
    DosSleep(3000);   /* cleanup only, no expectation: a child still alive writes its mark before it goes */
    DosDelete(s0_temporal(e->entorno, MARCA_A));

    /* rutas: the pName of the parent apart from what the child sees (decision 4 of R2). */
    s0_texto("rutas", "pname", "HIJOS.EXE", 260);
    rc = exec(EXEC_SYNC, "HIJOS.EXE", "H R", &r);
    s0_dec("rutas", "exec", rc);
    codigos("rutas", &r);

    /* entorno: pEnv without PATH; the EXE is found with the PATH of the parent (decision 1 of R2). */
    rc = exec_env(EXEC_SYNC, "HIJOS.EXE", "H V", "HIJOSENV=1\0", &r);
    s0_dec("entorno", "exec", rc);
    codigos("entorno", &r);

    /* vigente: the current content of the environment of the parent (D-290, 2; D-291, 1). */
    {
        char *v = hijosvar(e->entorno);
        ULONG tid = 0;

        s0_dec("vigente", "falta", v == 0);
        if (v != 0) {
            *v = '1';
            rc = exec(EXEC_SYNC, "HIJOS.EXE", "H W vigente", &r);
            s0_dec("vigente", "exec", rc);
            codigos("vigente", &r);
            rc_hilo = NADA;
            s0_dec("vigente", "crear_hilo", DosCreateThread(&tid, hilo_vigente, 0, 0, 0x8000));
            s0_dec("vigente", "esperar_hilo", DosWaitThread(&tid, DCWW_WAIT));
            s0_dec("vigente", "hilo_exec", rc_hilo);
            codigos("vigente_hilo", &r_hilo);
            *v = '0';
        }
    }

    /* entorno_path: found through the PATH of the parent, not of pEnv (decision 1 of R2). */
    s0_dec("entorno_path", "no_en_actual", en_actual("HIJOSP.EXE"));
    rc = exec_env(EXEC_SYNC, "HIJOSP.EXE", "H X 31", "HIJOSENV=1\0", &r);
    s0_dec("entorno_path", "exec", rc);
    codigos("entorno_path", &r);

    /* entorno_hijo_path: the PATH of pEnv is not searched (ArcaOS only). */
    s0_dec("entorno_hijo_path", "no_en_actual", en_actual("HIJOSN.EXE"));
    rc = exec_env(EXEC_SYNC, "HIJOSN.EXE", "H X 32", armar_subn(e->hmod), &r);
    s0_dec("entorno_hijo_path", "exec", rc);
    if (rc == 0)
        codigos("entorno_hijo_path", &r);
    return 0;
}
