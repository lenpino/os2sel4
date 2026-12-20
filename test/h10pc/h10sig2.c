/*
 * H10SIG2.EXE (Spec H10, ArcaOS session before H10c, items 1, 2a and 2b; R1
 * report, sections 4 and 10; D-327, 2): Ctrl+C with a child in the
 * foreground, the signal focus, DosAcknowledgeSignalException and the
 * behaviour without a handler. It replaces H10SIG of R1 for the case «loop,
 * child with a handler», whose outcome R1 could not tell apart: a lost
 * signal or one that came late. Every record carries absolute times
 * (QSV_MS_COUNT, the same clock in every process): the child writes when it
 * showed «WAITING» and when its window ended, and each handler writes when
 * it saw each signal. After the child returns, the parent waits 5 s more
 * and records any signal that comes then. So a signal seen inside the window
 * is on time, one seen after it is late, and none at all is lost (if the key
 * was pressed inside the window, which the operator notes).
 *
 * The program is its own child. One case per run:
 *   H10SIG2 <case> >> C:\H10PC\SIG2.TXT
 * Handles 1 of parent and child go to the file; the instructions go to
 * handle 2, the screen, which is not redirected. Cases (P parent, K child;
 * «foco» is a handler that acknowledges and continues, plus
 * DosSetSignalExceptionFocus):
 *   m0  P foco, K none, busy loop                 when P sees the signal
 *   m1  P foco, K handler without focus, loop     the gap of R1
 *   m2  P foco, K handler, DosSleep               the same, sleeping
 *   m3  P foco, K handler, DosRead of the console the same, reading
 *   f1  P foco, K focus set twice and unset once  the focus counter
 *   f2  P foco, K focus set and unset             where the focus goes back
 *   f3  P foco, K takes the focus and ends        Ctrl+C asked after K ends
 *   f4  P handler without focus, K as f3          the same
 *   a1  P foco, K handler that acknowledges first and stays 8 s inside;
 *       a second Ctrl+C during that time          a nested signal
 *   a2  as a1, without acknowledging              the signal held
 *   n1  P foco, K focus without a handler, loop   no handler
 *   n2  as n1, K reading the console              no handler, DosRead
 *   n3  P foco, K handler that returns XCPT_CONTINUE_SEARCH, reading
 *   b1  P foco, K foco reading a pipe that P keeps open and empty
 *   b2  P foco, K none in a loop, P blocked in DosWaitChild
 *   auto  no keyboard: DosAcknowledgeSignalException without a signal and
 *       the counter of DosSetSignalExceptionFocus
 * The child: H10SIG2 hijo <case> <wait> <cfg>, wait bucle (busy until a
 * signal, at most 20 s), todo (busy 25 s), dormir, leer (handle 0) or ya
 * (none); cfg nada, manejador, foco, foco2, focou, focosin, busca, lentoack
 * or lento.
 */

#include "h10pc.h"

#define MAXSIG 6u
#define H_ACK 1u
#define H_SEARCH 2u
#define H_SLOW_ACK 3u
#define H_SLOW 4u

static volatile ULONG nsig, depth;
static volatile ULONG sig_num[MAXSIG], sig_t[MAXSIG], sig_depth[MAXSIG], sig_ack[MAXSIG];
static ULONG kind;
static const char *who = "PARENT";
static const char *rec_case = "?";
static const char *rec_prefix = "parent";
static char self[300];
static unsigned char buf[256];

/* Copies the strings of the list, up to a null pointer, into out. */
static const char *join(char *out, ULONG max, const char *a, const char *b, const char *c, const char *d)
{
    const char *parts[4];
    ULONG i, n = 0;
    parts[0] = a;
    parts[1] = b;
    parts[2] = c;
    parts[3] = d;
    for (i = 0; i < 4 && parts[i] != 0; i++) {
        const char *s = parts[i];
        while (*s && n < max - 1)
            out[n++] = *s++;
    }
    out[n] = 0;
    return out;
}

/* Prints the signals recorded by the handler of this process. */
static void print_signals(void)
{
    char f[40];
    ULONG i;
    s0_dec(rec_case, join(f, sizeof f, rec_prefix, "_signals", 0, 0), nsig);
    for (i = 0; i < nsig && i < MAXSIG; i++) {
        const char *k = pc_dec(i + 1);
        s0_dec(rec_case, join(f, sizeof f, rec_prefix, "_sig", k, "_num"), sig_num[i]);
        s0_dec(rec_case, join(f, sizeof f, rec_prefix, "_sig", k, "_t"), sig_t[i]);
        s0_dec(rec_case, join(f, sizeof f, rec_prefix, "_sig", k, "_depth"), sig_depth[i]);
        s0_hex(rec_case, join(f, sizeof f, rec_prefix, "_sig", k, "_ack"), sig_ack[i]);
    }
}

static void spin(ULONG ms)
{
    ULONG t0 = h10_ms();
    while (h10_ms() - t0 < ms)
        ;
}

static ULONG __syscall on_signal(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx,
                                 void *disp)
{
    ULONG i, num;
    (void)reg;
    (void)ctx;
    (void)disp;
    if (r->fHandlerFlags & (EH_UNWINDING | EH_EXIT_UNWIND))
        return XCPT_CONTINUE_SEARCH;
    if (r->ExceptionNum != XCPT_SIGNAL)
        return XCPT_CONTINUE_SEARCH;
    num = r->ExceptionInfo[0];
    depth++;
    i = nsig++;
    if (i < MAXSIG) {
        sig_num[i] = num;
        sig_t[i] = h10_ms();
        sig_depth[i] = depth;
        sig_ack[i] = NADA;
    }
    {
        char m[60];
        h10_screen(join(m, sizeof m, who, ": signal received, number ", pc_dec(num), 0));
    }
    if (kind == H_ACK || kind == H_SLOW_ACK) {
        APIRET a = DosAcknowledgeSignalException(num);
        if (i < MAXSIG)
            sig_ack[i] = a;
    }
    if ((kind == H_SLOW_ACK || kind == H_SLOW) && depth == 1) {
        h10_screen("KID: inside the handler for 8 s. Press Ctrl+C once more NOW.");
        spin(8000);
        h10_screen("KID: leaving the handler. Do not press anything.");
    }
    depth--;
    if (kind == H_SEARCH) {
        /* The process may end after this return: the record is written now;
         * the main code is blocked in DosRead, not inside the s0 library. */
        print_signals();
        s0_dec(rec_case, "kid_search_t", h10_ms());
        return XCPT_CONTINUE_SEARCH;
    }
    return XCPT_CONTINUE_EXECUTION;
}

/* --- Child ------------------------------------------------------------------- */

static void focus(const char *caso, const char *campo, ULONG flag)
{
    char f[40];
    ULONG times = NADA;
    APIRET rc = DosSetSignalExceptionFocus(flag, &times);
    s0_dec(caso, join(f, sizeof f, campo, "_rc", 0, 0), rc);
    s0_hex(caso, join(f, sizeof f, campo, "_times", 0, 0), times);
}

static ULONG child(const char *p)
{
    static char caso[40], wait[16], cfg[16];
    EXCEPTIONREGISTRATIONRECORD reg;
    ULONG t0, got = NADA, window;
    APIRET rc;
    int handler;
    h10_word(&p, caso, sizeof caso);
    h10_word(&p, wait, sizeof wait);
    h10_word(&p, cfg, sizeof cfg);
    s0_nombre("H10SIG2K");
    who = "KID";
    rec_case = caso;
    rec_prefix = "kid";
    s0_texto(caso, "kid_wait", wait, sizeof wait);
    s0_texto(caso, "kid_cfg", cfg, sizeof cfg);
    handler = !s0_es(cfg, "nada") && !s0_es(cfg, "focosin");
    kind = s0_es(cfg, "busca") ? H_SEARCH : s0_es(cfg, "lentoack") ? H_SLOW_ACK : s0_es(cfg, "lento") ? H_SLOW : H_ACK;
    if (handler) {
        reg.prev_structure = 0;
        reg.ExceptionHandler = on_signal;
        s0_dec(caso, "kid_handler_rc", DosSetExceptionHandler(&reg));
    }
    if (!s0_es(cfg, "nada") && !s0_es(cfg, "manejador"))
        focus(caso, "kid_focus1", SIG_SETFOCUS);
    if (s0_es(cfg, "foco2")) {
        focus(caso, "kid_focus2", SIG_SETFOCUS);
        focus(caso, "kid_unfocus1", SIG_UNSETFOCUS);
    }
    if (s0_es(cfg, "focou"))
        focus(caso, "kid_unfocus1", SIG_UNSETFOCUS);
    window = s0_es(wait, "todo") ? 25000u : 20000u;
    t0 = h10_ms();
    s0_dec(caso, "kid_t_wait", t0);
    if (!s0_es(wait, "ya")) {
        char m[100];
        join(m, sizeof m, "KID ", caso, ": WAITING. Press Ctrl+C once now. Window of ", pc_dec(window / 1000));
        pc_screen2(m, " s.");
    }
    if (s0_es(wait, "bucle")) {
        while (nsig == 0 && h10_ms() - t0 < window)
            ;
    } else if (s0_es(wait, "todo")) {
        while (h10_ms() - t0 < window)
            ;
    } else if (s0_es(wait, "dormir")) {
        rc = DosSleep(window);
        s0_dec(caso, "kid_sleep_rc", rc);
    } else if (s0_es(wait, "leer")) {
        s0_llenar(buf, 0xEE, sizeof buf);
        rc = DosRead(0, buf, 128, &got);
        s0_dec(caso, "kid_read_rc", rc);
        s0_hex(caso, "kid_read_pcb", got);
        if (rc == 0 && got != NADA && got <= 128)
            s0_bytes(caso, "kid_read", buf, got);
    }
    s0_dec(caso, "kid_t_end", h10_ms());
    s0_dec(caso, "kid_ms", h10_ms() - t0);
    if (!s0_es(wait, "ya"))
        pc_screen2(join((char *)buf, sizeof buf, "KID ", caso, 0, 0), ": window over. Do not press anything.");
    print_signals();
    if (handler)
        DosUnsetExceptionHandler(&reg);
    s0_dec(caso, "kid_end", 7);
    return 7;
}

/* --- Parent ------------------------------------------------------------------ */

#define F_SYNC 1u
#define F_ASK 2u
#define F_PIPE 3u
#define F_WAIT 4u

typedef struct {
    const char *name;
    const char *pcfg;   /* foco or manejador */
    const char *wait;
    const char *kcfg;
    ULONG flow;
} CASE;

static const CASE cases[] = {
    {"m0", "foco", "bucle", "nada", F_SYNC},
    {"m1", "foco", "bucle", "manejador", F_SYNC},
    {"m2", "foco", "dormir", "manejador", F_SYNC},
    {"m3", "foco", "leer", "manejador", F_SYNC},
    {"f1", "foco", "bucle", "foco2", F_SYNC},
    {"f2", "foco", "bucle", "focou", F_SYNC},
    {"f3", "foco", "ya", "foco", F_ASK},
    {"f4", "manejador", "ya", "foco", F_ASK},
    {"a1", "foco", "todo", "lentoack", F_SYNC},
    {"a2", "foco", "todo", "lento", F_SYNC},
    {"n1", "foco", "bucle", "focosin", F_SYNC},
    {"n2", "foco", "leer", "focosin", F_SYNC},
    {"n3", "foco", "leer", "busca", F_SYNC},
    {"b1", "foco", "leer", "foco", F_PIPE},
    {"b2", "foco", "bucle", "nada", F_WAIT},
};

static const char *kid_args(const CASE *c)
{
    static char a[60], b[30];
    join(b, sizeof b, " ", c->wait, " ", c->kcfg);
    return join(a, sizeof a, "hijo ", c->name, b, 0);
}

static void result(const char *caso, APIRET rc, RESULTCODES *r)
{
    s0_dec(caso, "exec_rc", rc);
    s0_hex(caso, "code_terminate", r->codeTerminate);
    s0_hex(caso, "code_result", r->codeResult);
    s0_dec(caso, "t_return", h10_ms());
}

/* The parent waits ms more, in short sleeps, for a late signal. */
static void grace(const char *caso, ULONG ms)
{
    char m[80];
    ULONG t0 = h10_ms();
    join(m, sizeof m, "PARENT: the child has returned. Do not press anything for ", pc_dec(ms / 1000), " s.", 0);
    h10_screen(m);
    while (h10_ms() - t0 < ms)
        DosSleep(100);
    s0_dec(caso, "t_grace_end", h10_ms());
}

static void run_sync(const CASE *c)
{
    char fail[PC_FAIL];
    RESULTCODES r;
    APIRET rc;
    s0_dec(c->name, "t_exec", h10_ms());
    rc = pc_exec(EXEC_SYNC, self, kid_args(c), &r, fail, PC_FAIL - 1);
    result(c->name, rc, &r);
    if (c->flow == F_ASK) {
        ULONG t0, seen = 0;
        h10_screen("PARENT: the child has ended. Press Ctrl+C once now. Window of 15 s.");
        t0 = h10_ms();
        s0_dec(c->name, "t_ask", t0);
        while (h10_ms() - t0 < 15000u) {
            if (nsig != 0 && seen == 0)
                seen = h10_ms();
            if (seen != 0 && h10_ms() - seen > 2000u)
                break;
        }
        s0_dec(c->name, "t_ask_end", h10_ms());
        h10_screen("PARENT: window over. Do not press anything.");
    }
    grace(c->name, 5000);
}

/* b1: the child reads handle 0, the read end of a pipe whose write end the
 * parent keeps open and empty. The parent polls the child for 30 s, then
 * closes the write end (the end of the data) and waits for it. */
static void run_pipe(const CASE *c)
{
    char fail[PC_FAIL];
    RESULTCODES r, w;
    ULONG rd, wr, saved = NEWHANDLE, t = 0, pid = 0, t0, done = 0;
    APIRET rc;
    s0_dec(c->name, "pipe_rc", DosCreatePipe(&rd, &wr, 4096));
    DosSetFHState(rd, OPEN_FLAGS_NOINHERIT);
    DosSetFHState(wr, OPEN_FLAGS_NOINHERIT);
    DosDupHandle(0, &saved);
    DosSetFHState(saved, OPEN_FLAGS_NOINHERIT);
    DosDupHandle(rd, &t);
    s0_dec(c->name, "t_exec", h10_ms());
    rc = pc_exec(EXEC_ASYNCRESULT, self, kid_args(c), &r, fail, PC_FAIL - 1);
    t = 0;
    DosDupHandle(saved, &t);
    DosClose(saved);
    DosClose(rd);
    s0_dec(c->name, "exec_rc", rc);
    if (rc == 0) {
        pid = r.codeTerminate;
        t0 = h10_ms();
        while (h10_ms() - t0 < 30000u) {
            ULONG got = 0;
            w.codeTerminate = w.codeResult = NADA;
            rc = DosWaitChild(DCWA_PROCESS, DCWW_NOWAIT, &w, &got, pid);
            if (rc == 0) {
                done = 1;
                break;
            }
            DosSleep(100);
        }
        s0_dec(c->name, "poll_done", done);
        s0_dec(c->name, "t_poll_end", h10_ms());
        DosClose(wr);
        if (!done) {
            ULONG got = 0;
            w.codeTerminate = w.codeResult = NADA;
            rc = DosWaitChild(DCWA_PROCESS, DCWW_WAIT, &w, &got, pid);
        }
        s0_dec(c->name, "wait_rc", rc);
        s0_hex(c->name, "code_terminate", w.codeTerminate);
        s0_hex(c->name, "code_result", w.codeResult);
    } else {
        DosClose(wr);
    }
    grace(c->name, 5000);
}

/* b2: the parent, with the focus, blocked in DosWaitChild on a child in a
 * loop. A wait that does not end with 0 is repeated once. */
static void run_wait(const CASE *c)
{
    char fail[PC_FAIL];
    RESULTCODES r, w;
    ULONG pid, got = 0, t0;
    APIRET rc;
    s0_dec(c->name, "t_exec", h10_ms());
    rc = pc_exec(EXEC_ASYNCRESULT, self, kid_args(c), &r, fail, PC_FAIL - 1);
    s0_dec(c->name, "exec_rc", rc);
    if (rc != 0)
        return;
    pid = r.codeTerminate;
    t0 = h10_ms();
    w.codeTerminate = w.codeResult = NADA;
    rc = DosWaitChild(DCWA_PROCESS, DCWW_WAIT, &w, &got, pid);
    s0_dec(c->name, "wait1_rc", rc);
    s0_dec(c->name, "wait1_ms", h10_ms() - t0);
    s0_dec(c->name, "wait1_t", h10_ms());
    if (rc != 0) {
        w.codeTerminate = w.codeResult = NADA;
        rc = DosWaitChild(DCWA_PROCESS, DCWW_WAIT, &w, &got, pid);
        s0_dec(c->name, "wait2_rc", rc);
        s0_dec(c->name, "wait2_t", h10_ms());
    }
    s0_hex(c->name, "code_terminate", w.codeTerminate);
    s0_hex(c->name, "code_result", w.codeResult);
    grace(c->name, 5000);
}

static void run_auto(void)
{
    static const ULONG acks[5] = {1, 3, 4, 0, 5};
    ULONG i;
    const char *c = "auto";
    char f[40];
    for (i = 0; i < 5; i++) {
        APIRET rc = DosAcknowledgeSignalException(acks[i]);
        s0_dec(c, join(f, sizeof f, "ack_", pc_dec(acks[i]), "_rc", 0), rc);
    }
    focus(c, "unset0", SIG_UNSETFOCUS);
    focus(c, "set1", SIG_SETFOCUS);
    focus(c, "set2", SIG_SETFOCUS);
    focus(c, "unset1", SIG_UNSETFOCUS);
    focus(c, "unset2", SIG_UNSETFOCUS);
    focus(c, "unset3", SIG_UNSETFOCUS);
    focus(c, "flag2", 2);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    EXCEPTIONREGISTRATIONRECORD reg;
    const char *p = s0_args(e->linea);
    static char name[16];
    const CASE *c = 0;
    ULONG i;
    if (s0_es(p, "hijo")) {
        h10_word(&p, name, sizeof name);
        return child(p);
    }
    h10_word(&p, name, sizeof name);
    s0_ini("H10SIG2");
    s0_dec("prep", "module_rc", DosQueryModuleName(e->hmod, sizeof self, self));
    s0_texto("prep", "module", self, sizeof self);
    if (s0_es(name, "auto")) {
        run_auto();
        s0_dec("fin", "ok", 1);
        return 0;
    }
    for (i = 0; i < sizeof cases / sizeof cases[0]; i++)
        if (s0_es(name, cases[i].name))
            c = &cases[i];
    if (c == 0) {
        s0_texto("prep", "unknown_case", name, sizeof name);
        h10_screen("H10SIG2: unknown case");
        return 1;
    }
    rec_case = c->name;
    kind = H_ACK;
    pc_screen2("H10SIG2: case ", c->name);
    s0_texto(c->name, "parent_cfg", c->pcfg, 20);
    s0_texto(c->name, "kid", kid_args(c), 100);
    reg.prev_structure = 0;
    reg.ExceptionHandler = on_signal;
    s0_dec(c->name, "parent_handler_rc", DosSetExceptionHandler(&reg));
    if (s0_es(c->pcfg, "foco"))
        focus(c->name, "parent_focus", SIG_SETFOCUS);
    if (c->flow == F_PIPE)
        run_pipe(c);
    else if (c->flow == F_WAIT)
        run_wait(c);
    else
        run_sync(c);
    print_signals();
    DosUnsetExceptionHandler(&reg);
    pc_screen2("H10SIG2: end of case ", c->name);
    s0_dec("fin", "ok", 1);
    return 0;
}
