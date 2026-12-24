/*
 * H10DE.EXE (Spec H10, H10d, d2, part 2 e and f; section 5, levels 2 and 3;
 * test/h10de/README.md): the guest of the test image h10de, run once by the
 * startup list from the bootfs, in B only. It sets the signal focus, links
 * one handler on thread 1 and runs the cases of the stop points P1 to P9.
 *
 * A stop point is armed with DosAcknowledgeSignalException(MAGIC | point);
 * the test build of the monitor (P1, P3, P5) or of os2 (the rest) takes that
 * value and, at the point, makes os2 attend one key of the session in the
 * same turn. Nothing is synchronized by time: a thread that must wait for
 * another waits for a byte of a pipe, for the end of a thread or for a
 * counter of the handler.
 *
 * Every result goes to handle 1 (COM1), one «S0 H10DE.<case> <field>=<value>»
 * line per datum, written by thread 1 only (lib/s0.c builds each line in one
 * shared buffer). The handler only counts. The fields of a case:
 *   rc      the APIRET of the call at the point
 *   d       the deliveries of signals to the handler during the case
 *   antes   1 if the first delivery ran before the next instruction after
 *           the call (I6: «after INTERRUPTED, the program runs no instruction
 *           before its signal»), 0 otherwise
 *   tipo    ExceptionInfo[0] of the last delivery (1 XCPT_SIGNAL_INTR)
 *   prof    the deepest nesting of the handler during the case
 *
 * p1.write and p3.write (d3, step 1): DosWrite blocked in a full pipe. Not
 * observed in ArcaOS; rule 6 cites no observation for DosWrite.
 *
 * Every count of DosRead and DosWrite starts at 0xEEEEEEEE (NADA) before the
 * call (Spec H10, «Difference found in d3»): DosRead with 95 writes 0 (D-128,
 * precision of 24 December 2026); DosWrite with 95 does not write it.
 *
 * Cases marked «wait=1» need keys of the test (scripts/h10c.py, VNC on
 * 127.0.0.1): p3.con a line, k1, k2 and k3 a Ctrl+C, k2b a line, k3b the
 * key k.
 *
 * With an argument, H10DE.EXE is the child of a case: «hijo <mode> <n>».
 *
 * Signatures and constants: docs/fuentes.md, the rows of test/s0/lib/s0.h and
 * test/h10/h10.h.
 */

#include "h10.h"
#include "text32.h"

#define MAGIC 0x5E5E0000u
#define PR_P1 0x01u
#define PR_P2 0x02u
#define PR_P3 0x03u
#define PR_P5 0x05u
#define PR_P7_BEFORE 0x07u
#define PR_P8_BEFORE 0x08u
#define PR_P9_BEFORE 0x09u
#define PR_KEY 0x10u
#define PR_P7_AFTER 0x17u
#define PR_P8_AFTER 0x18u
#define PR_P9_AFTER 0x19u
#define PR_REPORT 0x20u
#define PR_P7X_BEFORE 0x27u
#define PR_P7X_AFTER 0x37u

#define XCPT_PROCESS_TERMINATE 0xC0010001u
#define DCWA_PROCESS 0u
#define CTX_EIP_WORD (0x9Cu / 4u)     /* CONTEXTRECORD: ctx_RegEip (bsexcpt.h) */
#define FPU_ROUNDS 100u               /* interruptions of case f1 */
#define FPU_TERMS 2000u               /* terms of one sum of case f1 */

/* What the handler does with a signal. */
enum mode {
    M_CONTINUE,          /* count and continue */
    M_KEY_BEFORE_ACK,    /* at the first delivery of the case: one key, then the acknowledgement */
    M_KEY_AFTER_ACK,     /* at the first delivery of the case: the acknowledgement, then one key */
    M_KEY_NO_ACK,        /* at the first delivery of the case: one key, no acknowledgement */
    M_FPU,               /* count, use the x87 and continue */
    M_SEARCH,            /* XCPT_CONTINUE_SEARCH (child n3) */
    M_FAULT_ON_END,      /* XCPT_CONTINUE_SEARCH, and a fault at XCPT_PROCESS_TERMINATE (child x1) */
};

static volatile ULONG nsig, depth, maxdepth, last_type, after, seen_after, first_seen, flag, inside;
static volatile ULONG mode;
static unsigned char buf[64];
static char objname[80];

/* fpu.asm */
void __syscall fpu_sum(ULONG n, double *out);
void __syscall fpu_dirty(void);
void __syscall fpu_sum_end(void);   /* a label, the end of fpu_sum */

static void arm(ULONG point)
{
    (void)DosAcknowledgeSignalException(MAGIC | point);
}

static void key(void)
{
    (void)DosAcknowledgeSignalException(MAGIC | PR_KEY);
}

static ULONG base;

static ULONG __syscall handler(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx, void *disp)
{
    ULONG once;
    ULONG eip = ((ULONG *)ctx)[CTX_EIP_WORD];

    (void)reg;
    (void)disp;
    if (r->ExceptionNum == XCPT_PROCESS_TERMINATE && mode == M_FAULT_ON_END)
        *(volatile ULONG *)0 = 1;
    if (r->ExceptionNum != XCPT_SIGNAL)
        return XCPT_CONTINUE_SEARCH;
    nsig++;
    if (!first_seen) {
        first_seen = 1;
        seen_after = after;
    }
    last_type = r->ExceptionInfo[0];
    if (mode == M_SEARCH || mode == M_FAULT_ON_END)
        return XCPT_CONTINUE_SEARCH;
    depth++;
    if (depth > maxdepth)
        maxdepth = depth;
    once = nsig == base + 1;   /* the keys of P6 only at the first delivery of the case */
    if (mode == M_FPU) {
        if (eip >= (ULONG)fpu_sum && eip < (ULONG)fpu_sum_end)
            inside++;
        fpu_dirty();
    } else if (once && mode == M_KEY_BEFORE_ACK) {
        key();
        (void)DosAcknowledgeSignalException(last_type);
    } else if (once && mode == M_KEY_AFTER_ACK) {
        (void)DosAcknowledgeSignalException(last_type);
        key();
    } else if (once && mode == M_KEY_NO_ACK) {
        key();
    }
    depth--;
    flag = 1;
    return XCPT_CONTINUE_EXECUTION;
}

/* The record lives in the frame of the caller, on the stack of thread 1, as
 * OS/2 requires; that frame stays until the program ends. */
static void link_handler(EXCEPTIONREGISTRATIONRECORD *reg)
{
    reg->prev_structure = 0;
    reg->ExceptionHandler = handler;
    (void)DosSetExceptionHandler(reg);
}

static void focus(void)
{
    ULONG times = 0;

    (void)DosSetSignalExceptionFocus(SIG_SETFOCUS, &times);
}

/* --- One case ---------------------------------------------------------------------- */

static void begin(void)
{
    base = nsig;
    maxdepth = 0;
    first_seen = 0;
    seen_after = 0;
    after = 0;
    flag = 0;
}

/* The fields of a case after its call returned rc (after = 1 was already set). */
static void result(const char *c, APIRET rc)
{
    s0_dec(c, "rc", rc);
    s0_dec(c, "d", nsig - base);
    s0_dec(c, "antes", first_seen && seen_after == 0);
    s0_dec(c, "tipo", last_type);
    s0_dec(c, "prof", maxdepth);
}

/* --- Children and threads ---------------------------------------------------------- */

static ULONG exec_child(const char *mode_arg, ULONG n, ULONG flags, RESULTCODES *r)
{
    static const char name[] = "D:\\H10DE.EXE";
    char args[60];
    char *d = args;
    const char *s = name;

    while ((*d++ = *s++) != 0)
        ;
    s = "hijo ";
    while (*s != 0)
        *d++ = *s++;
    s = mode_arg;
    while (*s != 0)
        *d++ = *s++;
    *d++ = ' ';
    if (n >= 10)
        *d++ = (char)('0' + n / 10);
    *d++ = (char)('0' + n % 10);
    *d++ = 0;
    *d = 0;
    s0_llenar(objname, 0, sizeof objname);
    r->codeTerminate = r->codeResult = NADA;
    return DosExecPgm(objname, sizeof objname, flags, args, 0, r, name);
}

static ULONG pr2, pw2, pr3, pw3, ready_r, ready_w, mtx;

static void __syscall thread_read(ULONG h)
{
    ULONG got = 0;

    (void)DosRead(h, buf + 32, 1, &got);
}

static void __syscall thread_owner(ULONG unused)
{
    ULONG got = 0;

    (void)unused;
    (void)DosRequestMutexSem(mtx, SEM_INDEFINITE_WAIT);
    (void)DosWrite(ready_w, "r", 1, &got);
    (void)DosRead(pr3, buf + 40, 1, &got);
    (void)DosReleaseMutexSem(mtx);
}

static void __syscall thread_quit(ULONG unused)
{
    (void)unused;
}

static void __syscall thread_key(ULONG unused)
{
    (void)unused;
    key();
}

static void write_byte(ULONG h)
{
    ULONG got = 0;

    (void)DosWrite(h, "x", 1, &got);
}

static void wait_ready(void)
{
    ULONG got = 0;

    (void)DosRead(ready_r, buf + 48, 1, &got);
}

/* --- The waits of P1, P2 and P3 ---------------------------------------------------- */

static ULONG pr, pw;

/* The wait w at point pt (P1, P2 or P3), with its setup and its cleanup. */
static void wait_case(const char *c, ULONG pt, char w)
{
    RESULTCODES r;
    ULONG got = 0, pid = 0, tid = 0, cpid = 0;
    APIRET rc = NADA;

    switch (w) {
    case 'c':   /* console: no key (P1), or the line of the test (P3) */
        if (pt == PR_P3)
            s0_dec(c, "wait", 1);
        begin();
        arm(pt);
        got = NADA;
        rc = DosRead(0, buf, 16, &got);
        after = 1;
        result(c, rc);
        s0_dec(c, "n", got);
        break;
    case 'p':   /* pipe: empty (P1), or with one byte (P3) */
        if (pt == PR_P3)
            write_byte(pw);
        begin();
        arm(pt);
        got = NADA;
        rc = DosRead(pr, buf, 1, &got);
        after = 1;
        result(c, rc);
        s0_dec(c, "n", got);
        break;
    case 's':   /* DosSleep: 60 s (P1), or 1 ms (P3) */
        begin();
        arm(pt);
        rc = DosSleep(pt == PR_P3 ? 1 : 60000);
        after = 1;
        result(c, rc);
        break;
    case 'h':   /* DosWaitChild: a child blocked in a pipe (P1, P2), or one that ends at once (P3) */
        (void)exec_child(pt == PR_P3 ? "salir" : "leer", pt == PR_P3 ? 6 : pr2, EXEC_ASYNCRESULT, &r);
        cpid = r.codeTerminate;
        begin();
        arm(pt);
        rc = DosWaitChild(DCWA_PROCESS, DCWW_WAIT, &r, &pid, cpid);
        after = 1;
        result(c, rc);
        if (rc != 0) {
            write_byte(pw2);
            rc = DosWaitChild(DCWA_PROCESS, DCWW_WAIT, &r, &pid, cpid);
        }
        s0_dec(c, "fin_rc", rc);
        s0_dec(c, "fin_result", r.codeResult);
        break;
    case 't':   /* DosWaitThread: a thread blocked in a pipe (P1, P2), or one that ends at once (P3) */
        (void)DosCreateThread(&tid, pt == PR_P3 ? thread_quit : thread_read, pr2, CREATE_READY, 0x4000);
        begin();
        arm(pt);
        rc = DosWaitThread(&tid, DCWW_WAIT);
        after = 1;
        result(c, rc);
        if (rc != 0) {
            write_byte(pw2);
            rc = DosWaitThread(&tid, DCWW_WAIT);
        }
        s0_dec(c, "fin_rc", rc);
        break;
    case 'm':   /* mutex: owned by thread 3 (P1, P2), or free (P3) */
        if (pt != PR_P3) {
            (void)DosCreateThread(&tid, thread_owner, 0, CREATE_READY, 0x4000);
            wait_ready();
        }
        begin();
        arm(pt);
        rc = DosRequestMutexSem(mtx, SEM_INDEFINITE_WAIT);
        after = 1;
        result(c, rc);
        if (rc != 0) {
            write_byte(pw3);
            rc = DosRequestMutexSem(mtx, SEM_INDEFINITE_WAIT);
            (void)DosWaitThread(&tid, DCWW_WAIT);
        }
        s0_dec(c, "fin_rc", rc);
        (void)DosReleaseMutexSem(mtx);
        break;
    }
}

/* --- DosWrite blocked in a full pipe (d3, step 1) --------------------------------- */

#define WP_SIZE 64u     /* the size asked of DosCreatePipe */
#define WP_EXTRA 8u     /* bytes beyond the size, taken one by one by thread 2 */

static ULONG wpr, wpw;
static unsigned char wbuf[WP_SIZE + WP_EXTRA], wread[WP_SIZE + WP_EXTRA];

/* Thread 2 of p3.write: WP_EXTRA reads of one byte each. */
static void __syscall thread_take(ULONG unused)
{
    ULONG i, got = 0;

    (void)unused;
    for (i = 0; i < WP_EXTRA; i++)
        (void)DosRead(wpr, wread + i, 1, &got);
}

/* After the case: one byte z must come back alone, so the pipe held nothing else. */
static void check_empty(const char *c)
{
    ULONG got = NADA;

    (void)DosWrite(wpw, "z", 1, &got);
    got = NADA;
    (void)DosRead(wpr, buf, 16, &got);
    s0_dec(c, "sig_n", got);
    s0_hex(c, "sig", got == 1 ? buf[0] : NADA);
}

/*
 * p1.write: the pipe is full (WP_SIZE bytes f); the write of WP_EXTRA bytes
 * would wait, so the signal at P1 gives 95 (rule 6) and nothing enters. The
 * pipe is drained and must hold only the bytes f.
 * p3.write: the pipe is empty; thread 2 takes WP_EXTRA bytes one by one and
 * thread 1 writes WP_SIZE + WP_EXTRA. The server handles a write in one turn
 * and at most one read of one byte waits then, so the write waits in any
 * order of the two threads. At P3 the write has finished: rc 0 and every
 * byte, once.
 */
static void write_cases(void)
{
    ULONG i, got = 0, ok, tid = 0;
    APIRET rc;

    for (i = 0; i < WP_SIZE; i++)
        wbuf[i] = 'f';
    got = NADA;
    (void)DosWrite(wpw, wbuf, WP_SIZE, &got);
    s0_dec("p1.write", "lleno", got);
    for (i = 0; i < WP_EXTRA; i++)
        wbuf[i] = (unsigned char)('a' + i);
    begin();
    arm(PR_P1);
    got = NADA;   /* with 95 DOSCALLS does not write it: not observed in ArcaOS (D-128) */
    rc = DosWrite(wpw, wbuf, WP_EXTRA, &got);
    after = 1;
    result("p1.write", rc);
    s0_dec("p1.write", "n", got);
    got = NADA;
    (void)DosRead(wpr, wread, WP_SIZE, &got);
    for (i = 0, ok = got == WP_SIZE; ok && i < got; i++)
        ok = ok && wread[i] == 'f';
    s0_dec("p1.write", "vaciado", got);
    s0_dec("p1.write", "solo_f", ok);
    check_empty("p1.write");

    for (i = 0; i < WP_SIZE + WP_EXTRA; i++)
        wbuf[i] = (unsigned char)('A' + i % 26);
    (void)DosCreateThread(&tid, thread_take, 0, CREATE_READY, 0x4000);
    begin();
    arm(PR_P3);
    got = NADA;
    rc = DosWrite(wpw, wbuf, WP_SIZE + WP_EXTRA, &got);
    after = 1;
    result("p3.write", rc);
    s0_dec("p3.write", "n", got);
    (void)DosWaitThread(&tid, DCWW_WAIT);
    got = NADA;
    (void)DosRead(wpr, wread + WP_EXTRA, WP_SIZE, &got);
    for (i = 0, ok = got == WP_SIZE; i < WP_SIZE + WP_EXTRA; i++)
        ok = ok && wread[i] == wbuf[i];
    s0_dec("p3.write", "leidos", WP_EXTRA + got);
    s0_dec("p3.write", "iguales", ok);
    check_empty("p3.write");
}

static void points_1_to_3(void)
{
    static const char waits[] = "cpshtm";
    static const char *const n1[] = { "p1.con", "p1.pipe", "p1.sleep", "p1.child", "p1.thread", "p1.mutex" };
    static const char *const n3[] = { "p3.con", "p3.pipe", "p3.sleep", "p3.child", "p3.thread", "p3.mutex" };
    ULONG i;

    for (i = 0; i < 6; i++)
        wait_case(n1[i], PR_P1, waits[i]);
    /* P2 inside os2: the waits that os2 defers itself. */
    wait_case("p2.child", PR_P2, 'h');
    wait_case("p2.thread", PR_P2, 't');
    wait_case("p2.mutex", PR_P2, 'm');
    for (i = 0; i < 6; i++)
        wait_case(n3[i], PR_P3, waits[i]);
    write_cases();
}

/* --- P4 to P6 ---------------------------------------------------------------------- */

/* Thread 1 in a loop with no call; thread 2 asks for the key. */
static void loop_with_key(const char *c)
{
    ULONG tid = 0;

    (void)DosCreateThread(&tid, thread_key, 0, CREATE_READY, 0x4000);
    while (!flag)
        ;
    after = 1;
    (void)DosWaitThread(&tid, DCWW_WAIT);
    result(c, 0);
}

static void points_4_to_6(void)
{
    begin();
    loop_with_key("p4.loop");
    /* P5: a second key between the exit with reason 7 and signal_take: merged. */
    begin();
    arm(PR_P5);
    loop_with_key("p5.merge");
    arm(PR_REPORT);
    /* P6: keys inside the handler, before and after the acknowledgement, and without it. */
    mode = M_KEY_BEFORE_ACK;
    begin();
    key();
    after = 1;
    result("p6.before_ack", 0);
    mode = M_KEY_AFTER_ACK;
    begin();
    key();
    after = 1;
    result("p6.after_ack", 0);
    mode = M_KEY_NO_ACK;
    begin();
    key();
    after = 1;
    result("p6.no_ack", 0);
    mode = M_CONTINUE;
}

/* --- P7 to P9 ---------------------------------------------------------------------- */

static void point_7(const char *c, ULONG pt)
{
    RESULTCODES r;
    ULONG pid = 0, cpid;
    APIRET rc;

    (void)exec_child("leer", pr2, EXEC_ASYNCRESULT, &r);
    cpid = r.codeTerminate;
    begin();
    arm(pt);
    rc = DosWaitChild(DCWA_PROCESS, DCWW_WAIT, &r, &pid, cpid);
    after = 1;
    result(c, rc);
    if (rc != 0)
        rc = DosWaitChild(DCWA_PROCESS, DCWW_WAIT, &r, &pid, cpid);
    s0_dec(c, "fin_rc", rc);
    s0_dec(c, "terminate", r.codeTerminate);
    s0_dec(c, "result", r.codeResult);
}

static void point_7x(const char *c, ULONG pt)
{
    RESULTCODES r;
    APIRET rc;

    begin();
    arm(pt);
    rc = exec_child("salir", 9, EXEC_SYNC, &r);
    after = 1;
    result(c, rc);
    s0_dec(c, "terminate", r.codeTerminate);
    s0_dec(c, "result", r.codeResult);
}

/* A child that runs mode; EXEC_SYNC. */
static void child_case(const char *c, const char *m, ULONG n)
{
    RESULTCODES r;
    APIRET rc;

    begin();
    rc = exec_child(m, n, EXEC_SYNC, &r);
    after = 1;
    result(c, rc);
    s0_dec(c, "terminate", r.codeTerminate);
    s0_dec(c, "result", r.codeResult);
}

static void point_9(const char *c, ULONG pt)
{
    RESULTCODES r;
    ULONG pid = 0, cpid;
    APIRET rc;

    (void)exec_child("focoleer", ready_w, EXEC_ASYNCRESULT, &r);
    cpid = r.codeTerminate;
    wait_ready();   /* the child has the focus */
    begin();
    arm(pt);
    rc = DosKillProcess(DKP_PROCESS, cpid);
    after = 1;
    result(c, rc);
    rc = DosWaitChild(DCWA_PROCESS, DCWW_WAIT, &r, &pid, cpid);
    s0_dec(c, "fin_rc", rc);
    s0_dec(c, "terminate", r.codeTerminate);
    s0_dec(c, "result", r.codeResult);
}

static void points_7_to_9(void)
{
    point_7("p7.wait_before", PR_P7_BEFORE);
    point_7("p7.wait_after", PR_P7_AFTER);
    point_7x("p7.exec_before", PR_P7X_BEFORE);
    point_7x("p7.exec_after", PR_P7X_AFTER);
    child_case("p8.before", "p8", PR_P8_BEFORE);
    child_case("p8.after", "p8", PR_P8_AFTER);
    point_9("p9.before", PR_P9_BEFORE);
    point_9("p9.after", PR_P9_AFTER);
}

/* --- Rule 7 and BUG-014: children with the focus ----------------------------------- */

static void rule_7(void)
{
    child_case("n1.none", "nada", 0);
    child_case("n3.search", "busca", 0);
    child_case("x1.nested", "falla", 0);
}

/* --- Real keys of the test (VNC) --------------------------------------------------- */

static void real_keys(void)
{
    ULONG got = 0;
    APIRET rc;

    begin();
    s0_dec("k1.loop", "wait", 1);
    while (!flag)
        ;
    after = 1;
    result("k1.loop", 0);
    begin();
    s0_dec("k2.read", "wait", 1);
    got = NADA;
    rc = DosRead(0, buf, 16, &got);
    after = 1;
    result("k2.read", rc);
    s0_dec("k2.read", "n", got);
    s0_llenar(buf, 0xEE, sizeof buf);
    s0_dec("k2b.read", "wait", 1);
    got = NADA;
    rc = DosRead(0, buf, 16, &got);
    s0_dec("k2b.read", "rc", rc);
    s0_bytes("k2b.read", "bytes", buf, got <= 16 ? got : 16);
    /* KbdCharIn (Spec H10, «Expectations that change in d2»): Ctrl+C during
     * the wait gives 95 [PROV]; the next KbdCharIn gets a normal key. */
    begin();
    s0_dec("k3.kbd", "wait", 1);
    rc = KbdCharIn(buf, IO_WAIT, 0);
    after = 1;
    result("k3.kbd", rc);
    s0_llenar(buf, 0, sizeof buf);
    s0_dec("k3b.kbd", "wait", 1);
    rc = KbdCharIn(buf, IO_WAIT, 0);
    s0_dec("k3b.kbd", "rc", rc);
    s0_bytes("k3b.kbd", "info", buf, KBDKEYINFO_CB);
}

/* --- Floating point (part 2 f) ----------------------------------------------------- */

static volatile ULONG fpu_done;

static void __syscall thread_fpu(ULONG unused)
{
    ULONG i, seen;

    (void)unused;
    for (i = 0; i < FPU_ROUNDS; i++) {
        seen = nsig;
        key();
        while (nsig == seen)
            (void)DosSleep(0);
    }
    fpu_done = 1;
}

static void floating_point(void)
{
    double ref, got;
    ULONG tid = 0, rounds = 0, bad = 0;

    fpu_sum(FPU_TERMS, &ref);
    mode = M_FPU;
    inside = 0;
    fpu_done = 0;
    begin();
    (void)DosCreateThread(&tid, thread_fpu, 0, CREATE_READY, 0x4000);
    while (!fpu_done) {
        fpu_sum(FPU_TERMS, &got);
        rounds++;
        if (got != ref)
            bad++;
    }
    (void)DosWaitThread(&tid, DCWW_WAIT);
    mode = M_CONTINUE;
    s0_dec("f1.x87", "d", nsig - base);
    s0_dec("f1.x87", "distintas", bad);
    s0_dec("f1.x87", "dentro_min", inside > 0);
    s0_dec("f1.x87", "vueltas_min", rounds > 0);
}

/* --- The child --------------------------------------------------------------------- */

static void __syscall thread_exit_process(ULONG code)
{
    DosExit(1, code);   /* EXIT_PROCESS */
}

static ULONG child(const char *m, ULONG n)
{
    EXCEPTIONREGISTRATIONRECORD reg;
    ULONG got = 0, tid = 0;

    if (s0_es(m, "salir"))
        return n;
    if (s0_es(m, "leer")) {
        (void)DosRead(n, buf, 1, &got);
        return 7;
    }
    focus();
    if (s0_es(m, "focoleer")) {
        link_handler(&reg);
        write_byte(n);
        (void)DosRead(0, buf, 1, &got);   /* never comes: the parent kills it */
        return 7;
    }
    if (s0_es(m, "p8")) {
        link_handler(&reg);
        arm(n);
        (void)DosCreateThread(&tid, thread_exit_process, 8, CREATE_READY, 0x4000);
        for (;;)
            (void)DosWaitThread(&tid, DCWW_WAIT);
    }
    if (s0_es(m, "busca"))
        mode = M_SEARCH;
    if (s0_es(m, "falla"))
        mode = M_FAULT_ON_END;
    if (!s0_es(m, "nada"))
        link_handler(&reg);
    key();
    return 5;   /* never reached: rule 7 ends it */
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    EXCEPTIONREGISTRATIONRECORD reg;
    const char *p = s0_args(e->linea);
    char word[20], m[20];

    h10_word(&p, word, sizeof word);
    if (s0_es(word, "hijo")) {
        h10_word(&p, m, sizeof m);
        h10_word(&p, word, sizeof word);
        return child(m, h10_num(word));
    }
    s0_ini("H10DE");
    focus();
    link_handler(&reg);
    (void)DosCreatePipe(&pr, &pw, 64);
    (void)DosCreatePipe(&pr2, &pw2, 64);
    (void)DosCreatePipe(&pr3, &pw3, 64);
    (void)DosCreatePipe(&ready_r, &ready_w, 64);
    (void)DosCreatePipe(&wpr, &wpw, WP_SIZE);
    (void)DosCreateMutexSem(0, &mtx, 0, 0);
    points_1_to_3();
    points_4_to_6();
    points_7_to_9();
    rule_7();
    floating_point();
    real_keys();
    arm(PR_REPORT);
    /* The record leaves the chain before its frame does. */
    s0_dec("fin", "unset_rc", DosUnsetExceptionHandler(&reg));
    s0_dec("fin", "ok", 1);
    return 0;
}
