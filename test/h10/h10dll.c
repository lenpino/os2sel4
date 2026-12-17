/*
 * H10DLL.EXE (Spec H10, R1, item 3g; D-340): DosLoadModule and LIBPATH in
 * ArcaOS. C:\H10R1\G1\H10DA.DLL and C:\H10R1\G2\H10DA.DLL are two builds of
 * the same module (h10da.c) whose ordinal 1 returns 1 and 2. Run from
 * C:\H10R1:
 *   H10DLL > C:\H10R1\DLL.TXT
 * The LIBPATH line of C:\CONFIG.SYS is recorded by the instructions. Each
 * load writes «load_rc», «fail» (the failing name), «module» (the full name
 * of the loaded module) and «id» (the value of its ordinal 1).
 */

#include "h10.h"

static char fail[260];
static char name[300];

static ULONG load(const char *caso, const char *mod)
{
    ULONG h = 0;
    APIRET rc;
    void *fn = 0;
    s0_texto(caso, "mod", mod, 200);
    s0_llenar(fail, 0, sizeof fail);
    rc = DosLoadModule(fail, sizeof fail, mod, &h);
    s0_dec(caso, "load_rc", rc);
    s0_texto(caso, "fail", fail, sizeof fail - 1);
    if (rc != 0)
        return 0;
    s0_llenar(name, 0, sizeof name);
    s0_dec(caso, "module_rc", DosQueryModuleName(h, sizeof name, name));
    s0_texto(caso, "module", name, sizeof name - 1);
    rc = DosQueryProcAddr(h, 1, 0, &fn);
    s0_dec(caso, "proc_rc", rc);
    if (rc == 0)
        s0_dec(caso, "id", ((ULONG (__syscall *)(void))fn)());
    return h;
}

static void cd(const char *caso, const char *d)
{
    s0_texto(caso, "cd", d, 200);
    s0_dec(caso, "cd_rc", DosSetCurrentDir(d));
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG h1, h2;
    (void)e;
    s0_ini("H10DLL");
    cd("g.punto", "C:\\H10R1\\G1");
    h1 = load("g.punto", "H10DA");
    if (h1 != 0)
        s0_dec("g.punto", "free_rc", DosFreeModule(h1));
    cd("g.sin", "C:\\H10R1");
    load("g.sin", "H10DA");
    cd("g.ext", "C:\\H10R1\\G1");
    h1 = load("g.ext", "H10DA.DLL");
    if (h1 != 0)
        s0_dec("g.ext", "free_rc", DosFreeModule(h1));
    cd("g.rel", "C:\\H10R1");
    h1 = load("g.rel", "G1\\H10DA.DLL");
    if (h1 != 0)
        s0_dec("g.rel", "free_rc", DosFreeModule(h1));
    /* Module already loaded: G2 by its full name, then the bare name from G1. */
    h2 = load("g.cargado_ruta", "C:\\H10R1\\G2\\H10DA.DLL");
    cd("g.cargado", "C:\\H10R1\\G1");
    h1 = load("g.cargado", "H10DA");
    s0_dec("g.cargado", "same_handle", h1 != 0 && h1 == h2);
    if (h1 != 0)
        s0_dec("g.cargado", "free1_rc", DosFreeModule(h1));
    if (h2 != 0)
        s0_dec("g.cargado", "free2_rc", DosFreeModule(h2));
    /* After both are freed, the bare name from G1 again. */
    h1 = load("g.liberado", "H10DA");
    if (h1 != 0)
        s0_dec("g.liberado", "free_rc", DosFreeModule(h1));
    cd("g.fin", "C:\\H10R1");
    s0_dec("fin", "ok", 1);
    return 0;
}
