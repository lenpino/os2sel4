/*
 * H10PIPE2.EXE (Spec H10, ArcaOS session before H10c, item 1; R1 report,
 * section 10, item 2): H10PIPE of R1 corrected. The cases are those of
 * test/h10/h10pipe.c, with the same child (H10KID.EXE of R1, unchanged).
 * The correction: its own lines never go through handle 1 while handle 1
 * points to the pipe. At the start it duplicates handle 1 into a new handle,
 * not inherited, and writes every line of its own there (s0_salida). The
 * child that writes reports on handle 2: during its start, handle 2 points
 * to that same output, so the report reaches the file without redirecting
 * handle 2 of H10PIPE2, and the screen keeps its notices. Run from C:\H10PC:
 *   H10PIPE2 > C:\H10PC\PIPE2.TXT
 */

#include "h10pc.h"

#define KID "C:\\H10PC\\H10KID.EXE"

static unsigned char buf[4096];
static ULONG out = NEWHANDLE;

static ULONG start(const char *caso, const char *args)
{
    char fail[PC_FAIL];
    RESULTCODES r;
    APIRET rc;
    rc = pc_exec(EXEC_ASYNCRESULT, KID, args, &r, fail, PC_FAIL - 1);
    s0_texto(caso, "start", args, 100);
    s0_dec(caso, "exec_rc", rc);
    return rc == 0 ? r.codeTerminate : 0;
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

/* Duplicates h onto target, keeping a copy of target in *saved. */
static void over(ULONG target, ULONG h, ULONG *saved)
{
    ULONG t = target;
    *saved = NEWHANDLE;
    DosDupHandle(target, saved);
    DosSetFHState(*saved, OPEN_FLAGS_NOINHERIT);
    DosDupHandle(h, &t);
}

static void back(ULONG target, ULONG saved)
{
    ULONG t = target;
    DosDupHandle(saved, &t);
    DosClose(saved);
}

/* Starts a writer child: handle 1 is the write end w, handle 2 the output. */
static ULONG start_writer(const char *caso, const char *args, ULONG w)
{
    ULONG s1, s2, pid;
    over(1, w, &s1);
    over(2, out, &s2);
    pid = start(caso, args);
    back(2, s2);
    back(1, s1);
    return pid;
}

static void two(void)
{
    const char *c = "i.dos";
    ULONG r, w, s, pw, pr;
    s0_dec(c, "pipe_rc", DosCreatePipe(&r, &w, 4096));
    DosSetFHState(r, OPEN_FLAGS_NOINHERIT);
    DosSetFHState(w, OPEN_FLAGS_NOINHERIT);
    pw = start_writer(c, "w i.dos_w 70000", w);
    DosClose(w);
    /* The reader writes its lines on its handle 1, the output of H10PIPE2. */
    over(0, r, &s);
    pr = start(c, "r i.dos_r");
    back(0, s);
    DosClose(r);
    wait(c, pr);
    wait(c, pw);
}

static void parent_reads(const char *c, const char *args, int inherit_w)
{
    ULONG r, w, pid, total = 0, reads = 0, got, t0;
    APIRET rc;
    s0_dec(c, "pipe_rc", DosCreatePipe(&r, &w, 4096));
    DosSetFHState(r, OPEN_FLAGS_NOINHERIT);
    if (!inherit_w)
        DosSetFHState(w, OPEN_FLAGS_NOINHERIT);
    s0_hex(c, "write_end", w);
    pid = start_writer(c, args, w);
    DosClose(w);
    t0 = h10_ms();
    for (;;) {
        got = NADA;
        rc = DosRead(r, buf, sizeof buf, &got);
        reads++;
        if (rc != 0 || got == 0 || got == NADA)
            break;
        total += got;
    }
    s0_dec(c, "parent_reads", reads);
    s0_dec(c, "parent_bytes", total);
    s0_dec(c, "parent_last_rc", rc);
    s0_hex(c, "parent_last_pcb", got);
    s0_dec(c, "parent_ms", h10_ms() - t0);
    got = NADA;
    s0_dec(c, "again_rc", DosRead(r, buf, sizeof buf, &got));
    s0_hex(c, "again_pcb", got);
    DosClose(r);
    wait(c, pid);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    APIRET rc;
    (void)e;
    h10_screen("H10PIPE2: start (no keys needed)");
    rc = DosDupHandle(1, &out);
    if (rc != 0) {
        h10_screen("H10PIPE2: DosDupHandle of handle 1 failed; nothing is run");
        return 1;
    }
    DosSetFHState(out, OPEN_FLAGS_NOINHERIT);
    s0_salida(out);
    s0_ini("H10PIPE2");
    s0_dec("i.salida", "dup_rc", rc);
    two();
    parent_reads("i.padre", "w i.padre_w 70000", 0);
    parent_reads("i.vacio", "w i.vacio_w 0", 0);
    parent_reads("i.heredado", "w i.heredado_w 5000", 1);
    s0_dec("fin", "ok", 1);
    h10_screen("H10PIPE2: end");
    return 0;
}
