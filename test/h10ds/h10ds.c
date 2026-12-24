/*
 * H10DS.EXE (Spec H10, H10d, section 6; d3, step 2 and step 3;
 * test/h10ds/README.md): the launcher of the test image h10ds, run once by
 * the startup list, in B only. It starts, one at a time and with EXEC_SYNC,
 * the probes H10SIG2.EXE and H10SIG3.EXE with the bytes that ran in ArcaOS,
 * one case per run, as CMD.EXE did there; then H10SH.EXE, from the root of
 * D:, for criterion 7.
 *
 * It never takes the signal focus: with H10SH.EXE in its place, which takes
 * it, case f4 would have another target. Around each program it links one
 * handler, with the record on its stack, that continues only XCPT_SIGNAL of
 * type 3 (rule 3 sends KILLPROC to every OS/2 process of the session when no
 * process holds the focus); any other exception goes on with the search, as
 * H10C.EXE does around H10LEE.EXE.
 *
 * Its own lines, «S0 H10DS.<program>.<case> <field>=<value>», go to handle 1
 * (COM1); the probes write theirs to the same handle. Signatures and
 * constants: docs/fuentes.md, the rows of test/s0/lib/s0.h and
 * test/h10/h10.h.
 */

#include "h10.h"

static volatile ULONG signals, last_type;
static char objname[80];

static ULONG __syscall killproc_only(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx,
                                     void *disp)
{
    (void)reg;
    (void)ctx;
    (void)disp;
    if (r->ExceptionNum != XCPT_SIGNAL || r->ExceptionInfo[0] != XCPT_SIGNAL_KILLPROC)
        return XCPT_CONTINUE_SEARCH;
    signals++;
    last_type = r->ExceptionInfo[0];
    return XCPT_CONTINUE_EXECUTION;
}

/* Copies s to d and returns the end of the copy, after its null. */
static char *copy(char *d, const char *s)
{
    while ((*d++ = *s++) != 0)
        ;
    return d;
}

/* One program: «<path>\0<argument>\0\0», EXEC_SYNC; c names its lines. */
static void run(const char *c, const char *path, const char *argument)
{
    EXCEPTIONREGISTRATIONRECORD reg;
    char a[64];
    char *d;
    RESULTCODES r;
    APIRET rc;

    d = copy(a, path);
    if (argument[0] != 0)
        d = copy(d, argument);
    *d = 0;
    signals = 0;
    last_type = 0;
    reg.prev_structure = 0;
    reg.ExceptionHandler = killproc_only;
    s0_dec(c, "set_rc", DosSetExceptionHandler(&reg));
    s0_llenar(objname, 0, sizeof objname);
    r.codeTerminate = r.codeResult = NADA;
    rc = DosExecPgm(objname, sizeof objname, EXEC_SYNC, a, 0, &r, path);
    s0_dec(c, "exec_rc", rc);
    s0_hex(c, "code_terminate", r.codeTerminate);
    s0_hex(c, "code_result", r.codeResult);
    s0_dec(c, "signals", signals);
    s0_dec(c, "signal_type", last_type);
    s0_dec(c, "unset_rc", DosUnsetExceptionHandler(&reg));
}

/* The cases of section 6 and of the borrador of d3, in the order of the
 * ArcaOS sessions; a1, a2 and m3 are left out (test/h10ds/README.md). */
static const char *const sig2[] = { "auto", "m0", "m1", "m2", "f1", "f2", "f3", "f4", "n1", "n2", "n3", "b1",
                                    "b2" };
static const char *const sig3[] = { "a3", "a4", "a5", "m4", "f5", "f6", "r1", "r2", "r3" };

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    char c[24];
    ULONG i;

    (void)e;
    s0_ini("H10DS");
    for (i = 0; i < sizeof sig2 / sizeof sig2[0]; i++) {
        copy(copy(c, "sig2.") - 1, sig2[i]);
        run(c, "D:\\H10SIG2.EXE", sig2[i]);
    }
    for (i = 0; i < sizeof sig3 / sizeof sig3[0]; i++) {
        copy(copy(c, "sig3.") - 1, sig3[i]);
        run(c, "D:\\H10SIG3.EXE", sig3[i]);
    }
    /* Criterion 7: H10SH.EXE from the root of D:, where H10KID.EXE is. */
    s0_dec("sh", "disk_rc", DosSetDefaultDisk(4));
    s0_dec("sh", "dir_rc", DosSetCurrentDir("\\"));
    run("sh", "D:\\H10SH.EXE", "");
    s0_dec("fin", "ok", 1);
    return 0;
}
