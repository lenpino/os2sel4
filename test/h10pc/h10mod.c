/*
 * H10MOD.EXE (Spec H10, ArcaOS session before H10c, item 2d; D-343, 6 and
 * 7): how long a DLL in use stays protected against writing, and the four
 * DLL cases of D-343 (7). No keys needed. Run from C:\H10PC:
 *   H10MOD > C:\H10PC\MOD.TXT
 * The modules are builds of h10m.c (ordinal 1 their id, ordinal 2 a count
 * of calls in the data of the module), one module name per group:
 *   l  H10MA in MA            lifetime of the hold: DosLoadModule and
 *                             DosFreeModule, a static import (H10MI.EXE),
 *                             two users, a process that ends without
 *                             DosFreeModule
 *   b  H10MB in MB1 (id 1) and MB2 (id 2)   the same name in two directories
 *   c  H10MC in MC1 (id 1) and MC2 (id 2)   a full path, then LIBPATH, and
 *                                           the reverse
 *   d  H10MD in MD            two processes with the same DLL
 *   e  H10ME in ME (id 1); ME2 has id 2     a DLL replaced on disk
 * ArcaOS has «.» first in LIBPATH (R1, LIBPATH.TXT): a bare name is looked
 * for in the current directory first. The program is its own second process:
 *   H10MOD hijo <case> <module> <ms> <free>
 * loads <module>, writes what it got, sleeps <ms> and frees it if <free> is 1.
 */

#include "h10pc.h"

#define D "C:\\H10PC\\"

static char self[300];
static char fail[260];
static char name[300];

/* DosLoadModule(mod): «load_rc», «fail», «hmod», «module», «id» and «count»
 * (ordinals 1 and 2). Returns the handle, or 0. */
static ULONG load(const char *caso, const char *mod)
{
    ULONG h = 0;
    APIRET rc;
    void *fn = 0;
    s0_texto(caso, "mod", mod, 200);
    s0_llenar(fail, 0, sizeof fail);
    rc = DosLoadModule(fail, sizeof fail, mod, &h);
    s0_dec(caso, "load_rc", rc);
    if (rc != 0) {
        s0_texto(caso, "fail", fail, sizeof fail - 1);
        return 0;
    }
    s0_hex(caso, "hmod", h);
    s0_llenar(name, 0, sizeof name);
    s0_dec(caso, "module_rc", DosQueryModuleName(h, sizeof name, name));
    s0_texto(caso, "module", name, sizeof name - 1);
    if (DosQueryProcAddr(h, 1, 0, &fn) == 0)
        s0_dec(caso, "id", ((ULONG (__syscall *)(void))fn)());
    if (DosQueryProcAddr(h, 2, 0, &fn) == 0)
        s0_dec(caso, "count", ((ULONG (__syscall *)(void))fn)());
    return h;
}

static void freem(const char *caso, ULONG h)
{
    if (h != 0)
        s0_dec(caso, "free_rc", DosFreeModule(h));
}

static void cd(const char *caso, const char *d)
{
    s0_texto(caso, "cd", d, 200);
    s0_dec(caso, "cd_rc", DosSetCurrentDir(d));
}

/* The three opens of a DLL file: read/write and deny none, read and deny
 * none, read and deny write (the modes of ABREEXE, H7 R0). */
static void opens(const char *caso, const char *file)
{
    pc_open(caso, "open_rw", file, OPEN_RW_DENYNONE);
    pc_open(caso, "open_r", file, OPEN_R_DENYNONE);
    pc_open(caso, "open_rdw", file, OPEN_R_DENYWRITE);
}

/* Starts exe asynchronously with args; returns its PID, or 0. */
static ULONG start(const char *caso, const char *exe, const char *args)
{
    char f[PC_FAIL];
    RESULTCODES r;
    APIRET rc = pc_exec(EXEC_ASYNCRESULT, exe, args, &r, f, PC_FAIL - 1);
    s0_texto(caso, "start", args, 100);
    s0_dec(caso, "exec_rc", rc);
    if (rc != 0)
        s0_texto(caso, "exec_fail", f, PC_FAIL - 1);
    return rc == 0 ? r.codeTerminate : 0;
}

/* Runs exe synchronously with args. */
static void run(const char *caso, const char *exe, const char *args)
{
    char f[PC_FAIL];
    RESULTCODES r;
    APIRET rc = pc_exec(EXEC_SYNC, exe, args, &r, f, PC_FAIL - 1);
    s0_texto(caso, "run", args, 100);
    s0_dec(caso, "run_rc", rc);
    if (rc != 0)
        s0_texto(caso, "run_fail", f, PC_FAIL - 1);
    s0_hex(caso, "code_terminate", r.codeTerminate);
    s0_hex(caso, "code_result", r.codeResult);
}

static void wait(const char *caso, ULONG pid)
{
    RESULTCODES r;
    ULONG got = 0;
    if (pid == 0)
        return;
    r.codeTerminate = r.codeResult = NADA;
    s0_dec(caso, "wait_rc", DosWaitChild(DCWA_PROCESS, DCWW_WAIT, &r, &got, pid));
    s0_hex(caso, "code_terminate", r.codeTerminate);
    s0_hex(caso, "code_result", r.codeResult);
}

static const char *kid(const char *caso, const char *mod, const char *ms, const char *fr)
{
    static char a[200];
    ULONG n = 0;
    const char *parts[8];
    ULONG i;
    parts[0] = "hijo ";
    parts[1] = caso;
    parts[2] = " ";
    parts[3] = mod;
    parts[4] = " ";
    parts[5] = ms;
    parts[6] = " ";
    parts[7] = fr;
    for (i = 0; i < 8; i++) {
        const char *s = parts[i];
        while (*s && n < sizeof a - 1)
            a[n++] = *s++;
    }
    a[n] = 0;
    return a;
}

/* --- l: lifetime of the hold ----------------------------------------------- */

static void group_l(void)
{
    const char *f = D "MA\\H10MA.DLL";
    ULONG h, h2, pid;
    opens("l1.antes", f);
    h = load("l2.cargada", f);
    opens("l2.cargada", f);
    freem("l3.liberada", h);
    opens("l3.liberada", f);
    DosSleep(1000);
    opens("l3.liberada_1s", f);
    /* A static import: H10MI.EXE runs 4 s with H10MA, found through «.». */
    cd("l4.estatica", D "MA");
    pid = start("l4.estatica", D "H10MI.EXE", "l4.mi 4000");
    DosSleep(1500);
    opens("l4.durante", f);
    wait("l4.estatica", pid);
    opens("l4.despues", f);
    /* Two users: this process and H10MI; this one frees first. */
    h = load("l5.dos", f);
    pid = start("l5.dos", D "H10MI.EXE", "l5.mi 4000");
    DosSleep(1500);
    freem("l5.dos", h);
    opens("l5.solo_hijo", f);
    wait("l5.dos", pid);
    opens("l5.ninguno", f);
    /* A process that ends without DosFreeModule. */
    run("l6.sin_free", self, kid("l6.hijo", f, "0", "0"));
    opens("l6.despues", f);
    /* Loaded twice by this process, freed once. */
    h = load("l7.dos_cargas", f);
    h2 = load("l7.dos_cargas", f);
    s0_dec("l7.dos_cargas", "same_handle", h != 0 && h == h2);
    freem("l7.una", h);
    opens("l7.una", f);
    freem("l7.dos", h2);
    opens("l7.dos", f);
    cd("l.fin", "C:\\H10PC");
}

/* --- b: the same name in two directories ----------------------------------- */

static void group_b(void)
{
    ULONG h1, h2;
    cd("b1.mb1", D "MB1");
    h1 = load("b1.mb1", "H10MB");
    cd("b1.mb2", D "MB2");
    h2 = load("b1.mb2", "H10MB");
    s0_dec("b1.mb2", "same_handle", h1 != 0 && h1 == h2);
    /* Another process, in MB2, while this one keeps H10MB of MB1. */
    run("b2.hijo_mb2", self, kid("b2.hijo", "H10MB", "0", "1"));
    cd("b3.hijo_mb1", D "MB1");
    run("b3.hijo_mb1", self, kid("b3.hijo", "H10MB", "0", "1"));
    freem("b4.libera1", h1);
    freem("b4.libera2", h2);
    /* After both are freed, the bare name from MB2. */
    cd("b5.mb2", D "MB2");
    h2 = load("b5.mb2", "H10MB");
    freem("b5.mb2", h2);
    /* An explicit path of MB2 while H10MB of MB1 is loaded by name. */
    cd("b6.mb1", D "MB1");
    h1 = load("b6.mb1", "H10MB");
    h2 = load("b6.ruta_mb2", D "MB2\\H10MB.DLL");
    s0_dec("b6.ruta_mb2", "same_handle", h1 != 0 && h1 == h2);
    freem("b6.libera1", h1);
    freem("b6.libera2", h2);
    cd("b.fin", "C:\\H10PC");
}

/* --- c: a full path, then LIBPATH, and the reverse ------------------------- */

static void group_c(void)
{
    ULONG h1, h2, h3;
    /* c1: the full path of MC2, then the bare name from MC1. */
    h2 = load("c1.ruta_mc2", D "MC2\\H10MC.DLL");
    cd("c1.nombre_mc1", D "MC1");
    h1 = load("c1.nombre_mc1", "H10MC");
    s0_dec("c1.nombre_mc1", "same_handle", h1 != 0 && h1 == h2);
    /* c1b: the bare name from MC2, where the module loaded by path is. */
    cd("c1b.nombre_mc2", D "MC2");
    h3 = load("c1b.nombre_mc2", "H10MC");
    s0_dec("c1b.nombre_mc2", "same_as_path", h3 != 0 && h3 == h2);
    s0_dec("c1b.nombre_mc2", "same_as_name", h3 != 0 && h3 == h1);
    freem("c1.libera", h1);
    freem("c1.libera", h2);
    freem("c1.libera", h3);
    /* c2: the bare name from MC1, then the full path of MC1 and of MC2. */
    cd("c2.nombre_mc1", D "MC1");
    h1 = load("c2.nombre_mc1", "H10MC");
    cd("c2.raiz", "C:\\H10PC");
    h2 = load("c2.ruta_mc1", D "MC1\\H10MC.DLL");
    s0_dec("c2.ruta_mc1", "same_handle", h1 != 0 && h1 == h2);
    h3 = load("c2.ruta_mc2", D "MC2\\H10MC.DLL");
    s0_dec("c2.ruta_mc2", "same_handle", h1 != 0 && h1 == h3);
    freem("c2.libera", h1);
    freem("c2.libera", h2);
    freem("c2.libera", h3);
    cd("c.fin", "C:\\H10PC");
}

/* --- d: two processes with the same DLL ------------------------------------ */

static void group_d(void)
{
    const char *f = D "MD\\H10MD.DLL";
    ULONG h, h2;
    h = load("d1.padre", f);
    h2 = load("d1.padre_otra", f);
    s0_dec("d1.padre_otra", "same_handle", h != 0 && h == h2);
    freem("d1.padre_otra", h2);
    run("d2.hijo_ruta", self, kid("d2.hijo", f, "0", "1"));
    cd("d3.hijo_nombre", D "MD");
    run("d3.hijo_nombre", self, kid("d3.hijo", "H10MD", "0", "1"));
    cd("d3.raiz", "C:\\H10PC");
    /* The count of this process after the children. */
    h2 = load("d4.padre_otra", f);
    freem("d4.padre_otra", h2);
    freem("d5.libera", h);
}

/* --- e: a DLL replaced on disk --------------------------------------------- */

static void group_e(void)
{
    const char *f = D "ME\\H10ME.DLL";
    const char *f2 = D "ME2\\H10ME.DLL";
    const char *old = D "ME\\H10MEOLD.DLL";
    ULONG h, h2, h3;
    APIRET mv;
    h = load("e1.cargada", f);
    s0_dec("e1.cargada", "copy_rc", h10_copy(f2, f));
    s0_dec("e1.cargada", "delete_rc", DosDelete(f));
    mv = DosMove(f, old);
    s0_dec("e1.cargada", "move_rc", mv);
    if (mv == 0) {
        /* The file of the loaded module now has another name. */
        s0_dec("e2.movida", "copy_rc", h10_copy(f2, f));
        cd("e2.nombre", D "ME");
        h2 = load("e2.nombre", "H10ME");
        s0_dec("e2.nombre", "same_handle", h != 0 && h == h2);
        h3 = load("e2.ruta", f);
        s0_dec("e2.ruta", "same_handle", h != 0 && h == h3);
        run("e2.hijo_nombre", self, kid("e2.hijo", "H10ME", "0", "1"));
        run("e2.hijo_ruta", self, kid("e2.hijo_ruta", f, "0", "1"));
        cd("e2.raiz", "C:\\H10PC");
        freem("e2.libera", h2);
        freem("e2.libera", h3);
    }
    freem("e3.libera", h);
    /* With no user left, the file named H10ME.DLL in ME. */
    if (mv != 0)
        s0_dec("e3.copia", "copy_rc", h10_copy(f2, f));
    h = load("e3.ruta", f);
    freem("e3.ruta", h);
    if (mv == 0) {
        /* The old file, renamed, loaded by its new path. */
        h = load("e4.vieja", old);
        freem("e4.vieja", h);
    }
}

static ULONG child(const char *p)
{
    static char caso[40], mod[200], ms[12], fr[4];
    ULONG h;
    h10_word(&p, caso, sizeof caso);
    h10_word(&p, mod, sizeof mod);
    h10_word(&p, ms, sizeof ms);
    h10_word(&p, fr, sizeof fr);
    s0_nombre("H10MODK");
    h = load(caso, mod);
    if (h10_num(ms) != 0)
        DosSleep(h10_num(ms));
    if (h != 0 && fr[0] == '1')
        freem(caso, h);
    s0_dec(caso, "kid_end", 7);
    return 7;
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    const char *p = s0_args(e->linea);
    static char w[8];
    if (s0_es(p, "hijo")) {
        h10_word(&p, w, sizeof w);
        return child(p);
    }
    h10_screen("H10MOD: start (no keys needed)");
    s0_ini("H10MOD");
    s0_dec("prep", "module_rc", DosQueryModuleName(e->hmod, sizeof self, self));
    s0_texto("prep", "module", self, sizeof self);
    group_l();
    group_b();
    group_c();
    group_d();
    group_e();
    s0_dec("fin", "ok", 1);
    h10_screen("H10MOD: end");
    return 0;
}
