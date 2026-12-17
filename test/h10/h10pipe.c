/*
 * H10PIPE.EXE (Spec H10, R1, item 3i; D-337, 4): a pipe between two
 * processes, in ArcaOS, the way the interpreter makes «a | b». Run from
 * C:\H10R1 with both handles redirected (the writer reports on handle 2):
 *   H10PIPE > C:\H10R1\PIPE.TXT 2>&1
 * Cases:
 *   i.dos       writer and reader children (H10KID «w» and «r»), started
 *               with EXEC_ASYNCRESULT; the parent closes both ends and waits
 *   i.padre     a writer child; the parent reads until pcbActual is 0
 *   i.vacio     the same with a writer that writes nothing
 *   i.heredado  as i.padre, but the write end is not marked
 *               OPEN_FLAGS_NOINHERIT, so the child also inherits it under its
 *               own number
 * The ends are marked OPEN_FLAGS_NOINHERIT (except in i.heredado) and reach
 * the children only as handles 0 and 1 (DosDupHandle).
 */

#include "h10.h"

#define KID "C:\\H10R1\\H10KID.EXE"
#define NEW 0xFFFFFFFFu

static unsigned char buf[4096];

static ULONG start(const char *caso, const char *args)
{
    char a[120];
    char fail[100];
    RESULTCODES r;
    ULONG i = 0, j;
    APIRET rc;
    for (j = 0; "H10KID"[j]; j++)
        a[i++] = "H10KID"[j];
    a[i++] = 0;
    for (j = 0; args[j] && i < sizeof a - 2; j++)
        a[i++] = args[j];
    a[i++] = 0;
    a[i] = 0;
    r.codeTerminate = r.codeResult = NADA;
    rc = DosExecPgm(fail, sizeof fail, EXEC_ASYNCRESULT, a, 0, &r, KID);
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
    *saved = NEW;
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

static void two(void)
{
    const char *c = "i.dos";
    ULONG r, w, s, pw, pr;
    s0_dec(c, "pipe_rc", DosCreatePipe(&r, &w, 4096));
    DosSetFHState(r, OPEN_FLAGS_NOINHERIT);
    DosSetFHState(w, OPEN_FLAGS_NOINHERIT);
    over(1, w, &s);
    pw = start(c, "w i.dos_w 70000");
    back(1, s);
    DosClose(w);
    over(0, r, &s);
    pr = start(c, "r i.dos_r");
    back(0, s);
    DosClose(r);
    wait(c, pr);
    wait(c, pw);
}

static void parent_reads(const char *c, const char *args, int inherit_w)
{
    ULONG r, w, s, pid, total = 0, reads = 0, got, t0;
    APIRET rc;
    s0_dec(c, "pipe_rc", DosCreatePipe(&r, &w, 4096));
    DosSetFHState(r, OPEN_FLAGS_NOINHERIT);
    if (!inherit_w)
        DosSetFHState(w, OPEN_FLAGS_NOINHERIT);
    s0_hex(c, "write_end", w);
    over(1, w, &s);
    pid = start(c, args);
    back(1, s);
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
    (void)e;
    s0_ini("H10PIPE");
    two();
    parent_reads("i.padre", "w i.padre_w 70000", 0);
    parent_reads("i.vacio", "w i.vacio_w 0", 0);
    parent_reads("i.heredado", "w i.heredado_w 5000", 1);
    s0_dec("fin", "ok", 1);
    return 0;
}
