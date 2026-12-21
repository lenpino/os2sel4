/*
 * H10SIG3.EXE (Spec H10, ArcaOS session before H10c, second round; report
 * docs/investigacion/h10/2026-12-20-pre-h10c/, sections 4.2, 5.1, 5.2 and
 * 5.4): the questions on Ctrl+C that the first round left open. It follows
 * H10SIG2 (test/h10pc/h10sig2.c), with three changes:
 *   - The slow handler asks for one more Ctrl+C only on its first entry (the
 *     defect of h10sig2.c:131), and records when it acknowledged, when it
 *     asked and when it returned. So the times alone say whether a second
 *     signal came nested or after the return.
 *   - «Thread» cases: a second thread of the parent runs the synchronous
 *     DosExecPgm while thread 1, with the handler and the focus, sleeps. A
 *     signal for the parent then shows when the key was pressed, which the
 *     cases m0 to m2 could not show.
 *   - The console read of the child has a timer thread that shows «type z
 *     and Enter» 6 s after «WAITING», so the operator never has to judge
 *     whether «nothing happened».
 * Every record carries absolute times (QSV_MS_COUNT, the same clock in every
 * process). One case per run:
 *   H10SIG3 <case> >> C:\H10PC\SIG3.TXT
 * Cases (P parent, K child; «foco» is a handler that acknowledges and
 * continues, plus DosSetSignalExceptionFocus; sync is P's thread 1 in
 * DosExecPgm, thread is P's thread 2 in DosExecPgm):
 *   a3  P foco sync, K focus and a handler that acknowledges at once, asks
 *       for a second Ctrl+C and stays 8 s inside       nested after an ack?
 *   a4  as a3, but the handler never acknowledges       held until return?
 *   a5  as a3, but the handler asks first, acknowledges after 5 s and stays
 *       4 s more                                        released by the ack?
 *   m4  P foco thread, K handler without focus, loop   when the key comes
 *   f5  P foco thread, K focus set and unset, loop     the delay of f2
 *   f6  P foco sync, as f2 of H10SIG2                   f2 again
 *   r1  P foco sync, K handler without focus, console read with the timer
 *                                                       m3 again
 *   r2  P foco sync, K foco, console read with the timer  read interrupted?
 *   r3  P foco thread, as r1                            r1 with the key time
 * The child: H10SIG3 hijo <case> <wait> <cfg>, wait todo (busy 25 s), bucle
 * (busy until a signal, at most 20 s) or leerp (handle 0 with the timer);
 * cfg manejador, foco, focou, ack1, noack or ackt.
 */

#include "h10pc2.h"

#define MAXSIG 6u
#define H_ACK 1u
#define H_ACK1 2u
#define H_NOACK 3u
#define H_ACKT 4u

static volatile ULONG nsig, depth, t_first_ack, t_prompt, t_leave, read_done;
static volatile ULONG sig_num[MAXSIG], sig_t[MAXSIG], sig_depth[MAXSIG], sig_ack[MAXSIG];
static ULONG kind;
static const char *who = "PARENT";
static const char *rec_case = "?";
static const char *rec_prefix = "parent";
static char self[300];
static unsigned char buf[256];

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
    if (t_prompt != 0) {
        s0_dec(rec_case, join(f, sizeof f, rec_prefix, "_first_t_ack", 0, 0), t_first_ack);
        s0_dec(rec_case, join(f, sizeof f, rec_prefix, "_first_t_prompt", 0, 0), t_prompt);
        s0_dec(rec_case, join(f, sizeof f, rec_prefix, "_first_t_leave", 0, 0), t_leave);
    }
}

static void spin(ULONG ms)
{
    ULONG t0 = h10_ms();
    while (h10_ms() - t0 < ms)
        ;
}

static APIRET ack(ULONG i, ULONG num)
{
    APIRET a = DosAcknowledgeSignalException(num);
    if (i < MAXSIG)
        sig_ack[i] = a;
    return a;
}

static ULONG __syscall on_signal(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx,
                                 void *disp)
{
    ULONG i, num;
    char m[60];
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
    h10_screen(join(m, sizeof m, who, ": signal received, number ", pc_dec(num), 0));
    if (i != 0 || kind == H_ACK) {
        /* Not the first entry of a slow handler: acknowledge at once, except
         * in a4, which never acknowledges. */
        if (kind != H_NOACK)
            ack(i, num);
    } else {
        if (kind == H_ACK1) {
            ack(i, num);
            t_first_ack = h10_ms();
        }
        t_prompt = h10_ms();
        h10_screen(kind == H_ACKT ? "KID: inside the handler for 9 s. Press Ctrl+C once more NOW, only once."
                                  : "KID: inside the handler for 8 s. Press Ctrl+C once more NOW, only once.");
        if (kind == H_ACKT) {
            spin(5000);
            ack(i, num);
            t_first_ack = h10_ms();
            spin(4000);
        } else {
            spin(8000);
        }
        t_leave = h10_ms();
        h10_screen("KID: leaving the handler. Do not press anything more.");
    }
    depth--;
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

static const char *timer_case;
static ULONG timer_t0, timer_t;

/* The timer of «leerp»: 6 s after WAITING, if the read has not returned,
 * it asks for a line. */
static void __syscall timer(ULONG arg)
{
    char m[80];
    (void)arg;
    while (!read_done && h10_ms() - timer_t0 < 6000u)
        DosSleep(100);
    if (!read_done) {
        timer_t = h10_ms();
        h10_screen(join(m, sizeof m, "KID ", timer_case, ": now type z and Enter.", 0));
    }
}

static ULONG child(const char *p)
{
    static char caso[40], wait[16], cfg[16];
    EXCEPTIONREGISTRATIONRECORD reg;
    ULONG t0, got = NADA, tid = 0;
    APIRET rc;
    h10_word(&p, caso, sizeof caso);
    h10_word(&p, wait, sizeof wait);
    h10_word(&p, cfg, sizeof cfg);
    s0_nombre("H10SIG3K");
    who = "KID";
    rec_case = caso;
    rec_prefix = "kid";
    s0_texto(caso, "kid_wait", wait, sizeof wait);
    s0_texto(caso, "kid_cfg", cfg, sizeof cfg);
    kind = s0_es(cfg, "ack1") ? H_ACK1 : s0_es(cfg, "noack") ? H_NOACK : s0_es(cfg, "ackt") ? H_ACKT : H_ACK;
    reg.prev_structure = 0;
    reg.ExceptionHandler = on_signal;
    s0_dec(caso, "kid_handler_rc", DosSetExceptionHandler(&reg));
    if (!s0_es(cfg, "manejador"))
        focus(caso, "kid_focus1", SIG_SETFOCUS);
    if (s0_es(cfg, "focou"))
        focus(caso, "kid_unfocus1", SIG_UNSETFOCUS);
    t0 = h10_ms();
    s0_dec(caso, "kid_t_wait", t0);
    {
        char m[100];
        join(m, sizeof m, "KID ", caso, ": WAITING. Press Ctrl+C once now. Window of ",
             s0_es(wait, "todo") ? "25" : "20");
        pc_screen2(m, " s.");
    }
    if (s0_es(wait, "bucle")) {
        while (nsig == 0 && h10_ms() - t0 < 20000u)
            ;
    } else if (s0_es(wait, "todo")) {
        while (h10_ms() - t0 < 25000u)
            ;
    } else if (s0_es(wait, "leerp")) {
        timer_case = caso;
        timer_t0 = t0;
        s0_dec(caso, "kid_timer_rc", DosCreateThread(&tid, timer, 0, CREATE_READY | STACK_COMMITTED, 0x8000));
        s0_llenar(buf, 0xEE, sizeof buf);
        rc = DosRead(0, buf, 128, &got);
        read_done = 1;
        s0_dec(caso, "kid_read_rc", rc);
        s0_hex(caso, "kid_read_pcb", got);
        if (rc == 0 && got != NADA && got <= 128)
            s0_bytes(caso, "kid_read", buf, got);
        if (tid != 0)
            DosWaitThread(&tid, DCWW_WAIT);
        s0_dec(caso, "kid_t_timer", timer_t);
    }
    s0_dec(caso, "kid_t_end", h10_ms());
    pc_screen2(join((char *)buf, sizeof buf, "KID ", caso, 0, 0), ": window over. Do not press anything.");
    print_signals();
    DosUnsetExceptionHandler(&reg);
    s0_dec(caso, "kid_end", 7);
    return 7;
}

/* --- Parent ------------------------------------------------------------------ */

#define F_SYNC 1u
#define F_THREAD 2u

typedef struct {
    const char *name;
    const char *wait;
    const char *kcfg;
    ULONG flow;
} CASE;

static const CASE cases[] = {
    {"a3", "todo", "ack1", F_SYNC},
    {"a4", "todo", "noack", F_SYNC},
    {"a5", "todo", "ackt", F_SYNC},
    {"m4", "bucle", "manejador", F_THREAD},
    {"f5", "bucle", "focou", F_THREAD},
    {"f6", "bucle", "focou", F_SYNC},
    {"r1", "leerp", "manejador", F_SYNC},
    {"r2", "leerp", "foco", F_SYNC},
    {"r3", "leerp", "manejador", F_THREAD},
};

static const char *kid_args(const CASE *c)
{
    static char a[60], b[30];
    join(b, sizeof b, " ", c->wait, " ", c->kcfg);
    return join(a, sizeof a, "hijo ", c->name, b, 0);
}

static const CASE *th_case;
static RESULTCODES th_r;
static volatile APIRET th_rc;
static volatile ULONG th_done, th_t_exec, th_t_return;

/* Thread 2 of the parent in the thread cases: the synchronous DosExecPgm. */
static void __syscall th_exec(ULONG arg)
{
    static char fail[PC_FAIL];
    (void)arg;
    th_t_exec = h10_ms();
    th_rc = pc_exec(EXEC_SYNC, self, kid_args(th_case), &th_r, fail, PC_FAIL - 1);
    th_t_return = h10_ms();
    th_done = 1;
}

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

static void run(const CASE *c)
{
    char fail[PC_FAIL];
    RESULTCODES r;
    APIRET rc;
    if (c->flow == F_SYNC) {
        s0_dec(c->name, "t_exec", h10_ms());
        rc = pc_exec(EXEC_SYNC, self, kid_args(c), &r, fail, PC_FAIL - 1);
        s0_dec(c->name, "t_return", h10_ms());
    } else {
        ULONG tid = 0, sleeps = 0, interrupted = 0;
        th_case = c;
        s0_dec(c->name, "thread_rc", DosCreateThread(&tid, th_exec, 0, CREATE_READY | STACK_COMMITTED, 0x8000));
        while (!th_done) {
            if (DosSleep(100) != 0)
                interrupted++;
            sleeps++;
        }
        s0_dec(c->name, "wait_thread_rc", DosWaitThread(&tid, DCWW_WAIT));
        s0_dec(c->name, "t_exec", th_t_exec);
        s0_dec(c->name, "t_return", th_t_return);
        s0_dec(c->name, "sleeps", sleeps);
        s0_dec(c->name, "sleeps_interrupted", interrupted);
        rc = th_rc;
        r = th_r;
    }
    s0_dec(c->name, "exec_rc", rc);
    s0_hex(c->name, "code_terminate", r.codeTerminate);
    s0_hex(c->name, "code_result", r.codeResult);
    grace(c->name, 5000);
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
    s0_ini("H10SIG3");
    s0_dec("prep", "module_rc", DosQueryModuleName(e->hmod, sizeof self, self));
    s0_texto("prep", "module", self, sizeof self);
    for (i = 0; i < sizeof cases / sizeof cases[0]; i++)
        if (s0_es(name, cases[i].name))
            c = &cases[i];
    if (c == 0) {
        s0_texto("prep", "unknown_case", name, sizeof name);
        h10_screen("H10SIG3: unknown case");
        return 1;
    }
    rec_case = c->name;
    kind = H_ACK;
    pc_screen2("H10SIG3: case ", c->name);
    s0_texto(c->name, "kid", kid_args(c), 100);
    s0_dec(c->name, "flow", c->flow);
    reg.prev_structure = 0;
    reg.ExceptionHandler = on_signal;
    s0_dec(c->name, "parent_handler_rc", DosSetExceptionHandler(&reg));
    focus(c->name, "parent_focus", SIG_SETFOCUS);
    run(c);
    print_signals();
    DosUnsetExceptionHandler(&reg);
    pc_screen2("H10SIG3: end of case ", c->name);
    s0_dec("fin", "ok", 1);
    return 0;
}
