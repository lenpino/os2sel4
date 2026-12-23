/*
 * Host test of level 1 of H10d, stage d1 (Spec H10, H10d, section 5 and its
 * precision of 23 December 2026): the interruption protocol over the real
 * cores of the three servers that implement interrupt.
 *
 *  - console: lib/consola/reads.c and line.c (the reads), and the router of
 *    lib/consola/consola.c for the break key (text.break_subscribe and
 *    text.break_take);
 *  - pipes: lib/pipes/pipes.c;
 *  - time: servers/time/plazos.c (the decision of a wait and the life of the
 *    mark live there, not in time.c);
 *  - the marks of the three: lib/marks/marks.c.
 *
 * The os2 side sits behind driver.h; in d1 the driver of driver.c plays it.
 * The test plays thread 1 of every process (its scripts, its handler, its
 * exit routines) and the world (keys, data, deadlines, children, the end of a
 * process).
 *
 * The walk. Every enabled step of every actor is a choice: an event of the
 * world, a step of a thread, one message served by a server (any message of
 * its inbox), one message taken or one effect executed by os2. Nothing is
 * assumed about priorities or cores. The walk is a depth-first search over
 * the whole state (the memory of the cores, of os2 and of the test, hashed
 * with 128 bits): a state already seen is not walked again. The number of
 * orders is the number of maximal paths of the graph of states, computed
 * over the memoized states.
 *
 * Two reductions keep every reachable result:
 *  1. A call of os2 to a server is one step (sent and served). os2 waits for
 *     the reply, so nothing of os2 moves meanwhile, and the message in the
 *     inbox commutes with every other step until it is served: any other
 *     message of that inbox may still be served before or after it.
 *  2. A call of os2 (raise, clear, drain, exit) to a server that the process
 *     never uses in any of its scripts runs as soon as it is the next effect:
 *     it touches only the marks of that process in that server, which no
 *     other step reads before os2 goes on (an ample set of one step).
 * The requests of thread 1 keep their two steps (sent, served): a
 * notification may come between them, which is the race of the mark.
 *
 * The invariants (section 3) are checked after every step, and at the final
 * states (no step enabled):
 *  I1 every blocked call is answered or dropped exactly once;
 *  I2 no reply after a drop;
 *  I3 no thread 1 stays blocked with a deliverable signal;
 *  I4 no mark survives the delivery, the thread or the process;
 *  I5 no process receives more deliveries than keys;
 *  I6 after INTERRUPTED, the program runs no instruction before its signal;
 *  I7 data given to nobody stays in the server.
 *
 * Usage: h10d                      walk, named cases and os2-side mutants
 *        h10d --named              named cases and raise against xfer.drain only
 *        h10d --sweep N            one sweep, script by script (to measure)
 *        h10d --sin-limite --sweep 0  the single-server sweep without the limit
 *        h10d --expect-violation L a server-side mutant L (built by mutar.py)
 *                                  must be detected
 */

#include <setjmp.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "consola.h"
#include "driver.h"
#include "marks.h"
#include "os_tipos.h"
#include "pipes.h"
#include "plazos.h"
#include "reads.h"

/* --- Sizes ---------------------------------------------------------------------------- */

#define MAXP 4u          /* PID indexes 0 to 3: slot 0 is 1, slot 1 is 2, the world is 3 */
#define MAXT 4u
#define TID 1u           /* thread 1 */
#define PID_WORLD 3u
#define KIND_OS2 1u      /* GEN_KIND_OS2 */
#define KIND_SERVER 3u   /* GEN_KIND_SERVER */
#define OS2_ID 0u        /* the server id of os2 for text.break_subscribe */
#define NOPS 4u          /* the bank: two OS/2 threads and the writer and the reader of the world */
#define NTOK 32u
#define NIN 12u
#define NWORK 32u
#define NFR 4u
#define NKQ 16u
#define MAXKEYS 4u
#define LEN_LINE 16u
#define PERIOD 10u       /* ns of a deadline of DosSleep */

#define WHO_WRITER 2u    /* the world: a writer and a reader of the pipe */
#define WHO_READER 3u

static const char *const SERVER_NAME[H10D_SERVERS] = { "console", "pipes", "time" };

/* Messages to a server: requests of thread 1 (their letter in the scripts),
 * calls of os2 and events of the world. */
#define M_LINE 'C'       /* io.read of the console */
#define M_KEY 'K'        /* text.key_read with a wait (KbdCharIn) */
#define M_PREAD 'P'      /* io.read of a pipe, 1 byte */
#define M_PWRITE 'Q'     /* io.write of a pipe, 1 byte */
#define M_SLEEP 'S'      /* time.wait_for (DosSleep) */
#define M_RAISE 'r'
#define M_CLEAR 'c'
#define M_DRAIN 'd'
#define M_EXIT 'e'
#define M_IRQ 'i'        /* console: keys came; time: the deadline expired */
#define M_WWRITE 'w'     /* the writer of the world writes 1 byte */
#define M_WREAD 'v'      /* the reader of the world reads 1 byte */

#define TOK_WAITING 1u
#define TOK_ANSWERED 2u
#define TOK_DROPPED 3u

/* --- Scripts -------------------------------------------------------------------------- */

/*
 * The script of a walk. Letters of the scripts of thread 1: C K P Q S
 * (requests to the servers, above), W (DosWaitChild) and X (a synchronous
 * DosExecPgm), waits inside os2 that the driver plays, and A (the handler
 * acknowledges its signal).
 */
struct config {
    const char *name;
    uint8_t nprocs;
    const char *main[H10D_MAX_PROCS];
    const char *handler;
    const char *exitp;       /* exit routines after the stop (D-251) */
    const char *reuse;       /* a new process with the same PID index after the end; 0 = none */
    uint8_t session[H10D_MAX_PROCS];
    uint8_t focus;
    uint8_t nkeys;
    uint8_t key_session[MAXKEYS];
    uint8_t lines, keydata, pdata, pspace, ticks;
    uint8_t childs[H10D_MAX_PROCS];
    uint8_t kill[H10D_MAX_PROCS];
    uint8_t prefill;         /* the pipe starts full (for the writes of Q) */
    uint8_t forbidden;       /* slot + 1 of a process that must never get a signal (filter); 0 = none */
};

/* --- The state ------------------------------------------------------------------------ */

struct msg {
    uint8_t k, p;
};

struct tok {
    uint8_t state, who, inc, server, op, from_handler;
};

struct frame {
    uint8_t s;               /* 0 main, 1 handler, 2 exit routines, 3 reused process */
    uint8_t pc, h;
};

struct thread {
    uint8_t live, ending, stopped, finished, returned;
    uint8_t gen, inc;        /* generation of the process; incarnation of the thread */
    struct frame fr[NFR];
    uint8_t nfr;
    uint8_t tw, tok, req_h;  /* what it waits for; its token; the request came from a handler */
    uint8_t notif, early;
    uint8_t lines, keys, pread, pwrote;
    uint8_t intr_data;       /* a request for data was interrupted */
};

struct world {
    uint8_t mkmem[H10D_SERVERS][MAXP * MAXT];
    struct marks mk[H10D_SERVERS];
    struct reads rd;
    struct reads_op rdops[NOPS];
    struct pipes pp;
    struct pipes_pipe pipe[1];
    struct pipes_ref refs[8];
    struct pipes_op pops[NOPS];
    uint8_t space[PIPES_BLOQUE];
    uint8_t used[1];
    os_objid_t obj;
    struct plazos pz;
    struct plazo pzm[NOPS];
    struct consola cons;
    struct consola_break brk;
    struct textses_tecla kq[NKQ];
    uint8_t kq_first, kq_n;
    uint64_t now;
    struct msg in[H10D_SERVERS][NIN];
    uint8_t in_n[H10D_SERVERS];
    struct h10d_in oin[NIN];
    uint8_t oin_n, brk_notif;
    struct h10d_effect work[NWORK];
    uint8_t work_n;
    uint8_t os2[H10D_OS2_STATE];
    struct thread t[H10D_MAX_PROCS];
    struct tok tk[NTOK];
    uint8_t tk_n;
    uint8_t keys_left, keys_sent, lines_left, keydata_left, pdata_left, pspace_left, ticks_left;
    uint8_t childs_left[H10D_MAX_PROCS], kill_left[H10D_MAX_PROCS];
    uint8_t writer_busy, reader_busy;
    uint16_t lines_pushed, keys_pushed, pbytes_in, pbytes_read;
    uint8_t cur_who, cur_server, cur_op;
};

static struct world W;
static const struct config *C;
static const struct h10d_os2_ops *OS2 = &h10d_driver;
static enum h10d_mutant MUTANT;

/* The sessions and the output of the router: never touched by the break key
 * with a subscriber, nor by the data, which comes through the queue kq. */
static struct textses dummy_ses[2];
static const struct consola_salida dummy_out = { 0, 0, 0 };
static const struct consola_salida *const dummy_outs[] = { &dummy_out };

/* --- Violations ----------------------------------------------------------------------- */

static jmp_buf bad_jmp;
static char bad_msg[512];

static void bad(const char *fmt, ...) __attribute__((noreturn, format(printf, 1, 2)));
static void bad(const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(bad_msg, sizeof bad_msg, fmt, ap);
    va_end(ap);
    longjmp(bad_jmp, 1);
}

/* --- Notes: what the walk saw ----------------------------------------------------------- */

enum note {
    N_PENDING_INTERRUPTED,
    N_ARRIVAL_INTERRUPTED,
    N_DATA_FIRST,
    N_SIGNAL_FIRST_DATA_KEPT,
    N_MERGED,
    N_HELD,
    N_THIRD_MERGED,
    N_NESTED,
    N_NEW_AFTER_RETURN,
    N_HANDLER_READ_WAITED,
    N_HANDLER_INTERRUPTED,
    N_REPLY_TO_STOPPED,
    N_DATA_TO_STOPPED,
    N_RESTART,
    N_REUSE,
    N_DRAIN_WITH_MARK,
    N_KEY_AFTER_KILL,
    N_OTHER_SESSION,
    N_EXIT_INTERRUPTED,
    N_REUSED_REQUEST,
    N_NOTES,
};

static const char *const NOTE_NAME[N_NOTES] = {
    "llamada pendiente respondida INTERRUPTED por raise",
    "petición llegada después de raise: INTERRUPTED al llegar",
    "dato y señal a la vez: la llamada devolvió el dato primero",
    "estado final con una lectura interrumpida y el dato guardado (I7)",
    "tecla fusionada con una señal aún no entregada",
    "tecla retenida durante el manejador",
    "tercera tecla fusionada con la retenida",
    "entrega anidada (en el reconocimiento)",
    "señal nueva después del retorno del manejador",
    "lectura del manejador diferida y respondida con datos",
    "lectura del manejador interrumpida",
    "respuesta sin datos a un hilo detenido, antes del drenaje (D-252, 4)",
    "línea, tecla o byte entregado a un hilo detenido, antes del drenaje: se pierde",
    "reinicio del hilo 1 sin marcas",
    "PID reutilizado sin marcas",
    "drenaje con una marca puesta",
    "tecla con el proceso terminando: ignorada",
    "proceso de otra sesión sin señal",
    "lectura de las rutinas de salida interrumpida",
    "petición del proceso que reutiliza el PID",
};

static uint64_t notes[N_NOTES];

static void note(enum note n)
{
    notes[n]++;
}

/* --- Small helpers ---------------------------------------------------------------------- */

static uint32_t pidx(unsigned p)
{
    return p + 1u;
}

static os_procid_t procid(unsigned p)
{
    return os_procid_make(pidx(p), W.t[p].gen);
}

static unsigned server_of(uint8_t op)
{
    switch (op) {
    case M_LINE:
    case M_KEY:
        return H10D_CONSOLE;
    case M_PREAD:
    case M_PWRITE:
        return H10D_PIPES;
    default:
        return H10D_TIME;
    }
}

static void send(unsigned s, uint8_t k, uint8_t p)
{
    if (W.in_n[s] >= NIN)
        bad("interno: bandeja de %s llena", SERVER_NAME[s]);
    W.in[s][W.in_n[s]].k = k;
    W.in[s][W.in_n[s]].p = p;
    W.in_n[s]++;
}

static void to_os2(uint8_t kind, uint8_t p)
{
    if (W.oin_n >= NIN)
        bad("interno: bandeja de os2 llena");
    memset(&W.oin[W.oin_n], 0, sizeof W.oin[0]);
    W.oin[W.oin_n].kind = kind;
    W.oin[W.oin_n].proc = p;
    W.oin_n++;
}

static void push_key(uint8_t ch)
{
    struct textses_tecla *t;

    if (W.kq_n >= NKQ)
        bad("interno: cola de teclas llena");
    t = &W.kq[(W.kq_first + W.kq_n) % NKQ];
    memset(t, 0, sizeof *t);
    t->caracter = ch;
    W.kq_n++;
}

static int marked(unsigned s, unsigned p)
{
    return marks_test(&W.mk[s], pidx(p), TID);
}

static int in_handler(const struct thread *th)
{
    unsigned i;

    for (i = 0; i < th->nfr; i++)
        if (th->fr[i].h)
            return 1;
    return 0;
}

static const char *script_of(unsigned p, unsigned s)
{
    switch (s) {
    case 0:
        return C->main[p] ? C->main[p] : "";
    case 1:
        return C->handler ? C->handler : "";
    case 2:
        return C->exitp ? C->exitp : "";
    default:
        return C->reuse ? C->reuse : "";
    }
}

/* --- Replies to thread 1 ---------------------------------------------------------------- */

/* A server answers a call of who (incarnation inc) with token f (0: at once). */
static void to_thread(unsigned who, unsigned inc, uint64_t f, uint8_t op, int intr, unsigned units)
{
    struct thread *th;

    if (who == WHO_WRITER) {
        W.pbytes_in += units;
        W.writer_busy = 0;
        return;
    }
    if (who == WHO_READER) {
        W.pbytes_read += units;
        W.reader_busy = 0;
        return;
    }
    th = &W.t[who];
    if (th->stopped) {
        /* seL4 drops the reply to a stopped thread (D-200): what it carried is lost. */
        note(!intr && units > 0 && op != M_SLEEP && op != M_PWRITE ? N_DATA_TO_STOPPED : N_REPLY_TO_STOPPED);
        return;
    }
    if (th->inc != inc) {
        bad("I2: una respuesta de %s llega al hilo 1 reiniciado, para una llamada anterior al reinicio",
            SERVER_NAME[server_of(op)]);
    }
    if (th->tw != op || th->tok != f)
        bad("I1: %s responde al hilo 1, que no espera esa respuesta (respuesta doble)", SERVER_NAME[server_of(op)]);
    th->tw = 0;
    th->tok = 0;
    if (intr) {
        th->early = 1;
        if (th->req_h)
            note(N_HANDLER_INTERRUPTED);
        if (th->ending)
            note(N_EXIT_INTERRUPTED);
        if (op != M_PWRITE)
            th->intr_data = 1;
        if (op == M_PWRITE)
            th->pwrote += units;
        note(f ? N_PENDING_INTERRUPTED : N_ARRIVAL_INTERRUPTED);
        return;
    }
    if (OS2->pending(W.os2, who) && units > 0)
        note(N_DATA_FIRST);
    if (th->req_h && f)
        note(N_HANDLER_READ_WAITED);
    switch (op) {
    case M_LINE:
        th->lines += units > 0;
        break;
    case M_KEY:
        th->keys++;
        break;
    case M_PREAD:
        th->pread += units;
        break;
    case M_PWRITE:
        th->pwrote += units;
        break;
    }
}

static uint64_t tok_new(void)
{
    struct tok *t;

    if (W.tk_n >= NTOK)
        bad("interno: demasiadas fichas");
    t = &W.tk[W.tk_n++];
    t->state = TOK_WAITING;
    t->who = W.cur_who;
    t->inc = W.cur_who < H10D_MAX_PROCS ? W.t[W.cur_who].inc : 0;
    t->server = W.cur_server;
    t->op = W.cur_op;
    t->from_handler = W.cur_who < H10D_MAX_PROCS ? W.t[W.cur_who].req_h : 0;
    if (W.cur_who < H10D_MAX_PROCS)
        W.t[W.cur_who].tok = W.tk_n;
    return W.tk_n;
}

static struct tok *tok_answer(uint64_t f)
{
    struct tok *t;

    if (f == 0 || f > W.tk_n)
        bad("interno: ficha desconocida");
    t = &W.tk[f - 1];
    if (t->state == TOK_DROPPED)
        bad("I2: %s responde una llamada que ya descartó", SERVER_NAME[t->server]);
    if (t->state == TOK_ANSWERED)
        bad("I1: %s responde dos veces la misma llamada", SERVER_NAME[t->server]);
    t->state = TOK_ANSWERED;
    return t;
}

static void cb_drop(void *ctx, uint64_t f)
{
    struct tok *t;

    (void)ctx;
    if (f == 0 || f > W.tk_n)
        bad("interno: ficha desconocida");
    t = &W.tk[f - 1];
    if (t->state != TOK_WAITING)
        bad("I1: %s descarta una llamada %s", SERVER_NAME[t->server],
            t->state == TOK_ANSWERED ? "ya respondida" : "dos veces");
    if (t->who < H10D_MAX_PROCS) {
        const struct thread *th = &W.t[t->who];

        if (th->inc == t->inc && !th->stopped && th->tw && th->tok == f)
            bad("I1: %s descarta la llamada de un hilo que sigue vivo", SERVER_NAME[t->server]);
    }
    t->state = TOK_DROPPED;
}

/* --- console: the reads ----------------------------------------------------------------- */

static int cb_key(void *ctx, struct textses_tecla *t)
{
    (void)ctx;
    if (W.kq_n == 0)
        return 0;
    *t = W.kq[W.kq_first];
    W.kq_first = (uint8_t)((W.kq_first + 1u) % NKQ);
    W.kq_n--;
    return 1;
}

static uint64_t cb_defer(void *ctx)
{
    (void)ctx;
    return tok_new();
}

static void cb_answer_line(void *ctx, uint64_t f, const uint8_t *data, uint32_t n)
{
    struct tok *t = tok_answer(f);

    (void)ctx;
    (void)data;
    to_thread(t->who, t->inc, f, M_LINE, 0, n);
}

static void cb_answer_key(void *ctx, uint64_t f, const struct textses_tecla *k)
{
    struct tok *t = tok_answer(f);

    (void)ctx;
    (void)k;
    to_thread(t->who, t->inc, f, M_KEY, 0, 1);
}

static void cb_answer_interrupted(void *ctx, uint64_t f, uint32_t kind)
{
    struct tok *t = tok_answer(f);

    (void)ctx;
    to_thread(t->who, t->inc, f, kind == READS_LINE ? M_LINE : M_KEY, 1, 0);
}

static void cb_echo(void *ctx, const uint8_t *b, uint32_t n)
{
    (void)ctx;
    (void)b;
    (void)n;
}

static uint32_t cb_column(void *ctx)
{
    (void)ctx;
    return 0;
}

static const struct reads_fn RFN = {
    0, cb_key, cb_defer, cb_answer_line, cb_answer_key, cb_drop, cb_answer_interrupted, { 0, cb_echo, cb_column },
};

static void cb_break(void *ctx, uint32_t server)
{
    (void)ctx;
    if (server != OS2_ID)
        bad("interno: la tecla de ruptura avisa a otro servidor");
    W.brk_notif = 1;   /* a notification: one bit, however many keys */
}

/* --- pipes ------------------------------------------------------------------------------ */

static void cb_p_write(void *ctx, uint64_t f, enum os_status st, uint32_t esc)
{
    struct tok *t = tok_answer(f);

    (void)ctx;
    if (st != OS_OK)
        bad("interno: escritura de tubo con estado %d", (int)st);
    to_thread(t->who, t->inc, f, M_PWRITE, 0, esc);
}

static void cb_p_read(void *ctx, uint64_t f, const uint8_t *data, uint32_t n)
{
    struct tok *t = tok_answer(f);

    (void)ctx;
    (void)data;
    to_thread(t->who, t->inc, f, M_PREAD, 0, n);
}

static void cb_p_interrupted(void *ctx, uint64_t f, uint32_t lado, uint32_t esc)
{
    struct tok *t = tok_answer(f);

    (void)ctx;
    if (t->who >= H10D_MAX_PROCS)
        bad("interno: un actor del mundo interrumpido");
    to_thread(t->who, t->inc, f, lado == PIPES_ESCRITURA ? M_PWRITE : M_PREAD, 1, esc);
}

static const struct pipes_fn PFN = { 0, cb_defer, cb_p_write, cb_p_read, cb_drop, cb_p_interrupted };

/* --- Servers ---------------------------------------------------------------------------- */

static void direct(unsigned p, uint8_t op, enum os_status st, int deferred, unsigned units)
{
    if (deferred)
        return;
    if (st == OS_INTERRUPTED)
        to_thread(p, W.t[p].inc, 0, op, 1, 0);
    else if (st == OS_OK)
        to_thread(p, W.t[p].inc, 0, op, 0, units);
    else
        bad("interno: %c devolvió el estado %d", op, (int)st);
}

static void serve_console(struct msg m)
{
    uint8_t buf[LEN_LINE];
    uint32_t n = 0;
    int deferred = 0, got = 0;
    struct textses_tecla k;
    enum os_status st;

    switch (m.k) {
    case M_LINE:
        reads_advance(&W.rd);   /* tras_peticion of console.c */
        st = reads_line(&W.rd, pidx(m.p), TID, buf, LEN_LINE, 0, 0, LEN_LINE, &n, &deferred);
        direct(m.p, M_LINE, st, deferred, n);
        break;
    case M_KEY:
        reads_advance(&W.rd);
        st = reads_key(&W.rd, pidx(m.p), TID, 1, &k, &got, &deferred);
        direct(m.p, M_KEY, st, deferred, 1);
        break;
    case M_RAISE:
        reads_raise(&W.rd, pidx(m.p), TID);
        break;
    case M_CLEAR:
        reads_clear(&W.rd, pidx(m.p), TID);
        break;
    case M_DRAIN:
        reads_drain(&W.rd, pidx(m.p), TID);
        break;
    case M_EXIT:
        reads_exit(&W.rd, pidx(m.p));
        break;
    case M_IRQ:
        reads_advance(&W.rd);
        break;
    }
}

static void serve_pipes(struct msg m)
{
    static const uint8_t one[1] = { 'y' };
    uint8_t buf[1];
    uint32_t n = 0;
    int deferred = 0;
    enum os_status st;

    switch (m.k) {
    case M_PREAD:
        st = pipes_leer(&W.pp, pidx(m.p), TID, os_handle(1), buf, 1, 0, 0, &n, &deferred);
        direct(m.p, M_PREAD, st, deferred, n);
        break;
    case M_PWRITE:
        st = pipes_escribir(&W.pp, pidx(m.p), TID, os_handle(2), one, 1, 0, &n, &deferred);
        direct(m.p, M_PWRITE, st, deferred, n);
        break;
    case M_WWRITE:
        st = pipes_escribir(&W.pp, PID_WORLD, 1, os_handle(2), one, 1, 0, &n, &deferred);
        if (!deferred && st != OS_OK)
            bad("interno: el escritor del mundo recibió %d", (int)st);
        if (!deferred) {
            W.pbytes_in += n;
            W.writer_busy = 0;
        }
        break;
    case M_WREAD:
        st = pipes_leer(&W.pp, PID_WORLD, 2, os_handle(1), buf, 1, 0, 0, &n, &deferred);
        if (!deferred && st != OS_OK)
            bad("interno: el lector del mundo recibió %d", (int)st);
        if (!deferred) {
            W.pbytes_read += n;
            W.reader_busy = 0;
        }
        break;
    case M_RAISE:
        pipes_raise(&W.pp, pidx(m.p), TID);
        break;
    case M_CLEAR:
        pipes_clear(&W.pp, pidx(m.p), TID);
        break;
    case M_DRAIN:
        pipes_drenar(&W.pp, pidx(m.p), TID);
        break;
    case M_EXIT:
        pipes_salir(&W.pp, procid(m.p));
        break;
    }
}

/* units = 1 for an expiry: the event of a wait, as the byte of a read. */
static void time_reply(const struct plazo *e, int intr)
{
    struct tok *t = tok_answer(e->ficha);

    to_thread(t->who, t->inc, e->ficha, M_SLEEP, intr, !intr);
}

static void serve_time(struct msg m)
{
    struct plazo e;
    uint64_t vence;

    switch (m.k) {
    case M_SLEEP:
        vence = W.now + PERIOD;
        switch (plazos_decidir(&W.mk[H10D_TIME], KIND_SERVER, KIND_OS2, pidx(m.p), TID, vence, W.now)) {
        case MARKS_ANSWER:
            direct(m.p, M_SLEEP, OS_OK, 0, 0);
            break;
        case MARKS_INTERRUPTED:
            direct(m.p, M_SLEEP, OS_INTERRUPTED, 0, 0);
            break;
        case MARKS_WAIT:
            memset(&e, 0, sizeof e);
            e.vence = vence;
            e.ficha = tok_new();
            e.kind = KIND_OS2;
            e.pid = pidx(m.p);
            e.tid = TID;
            if (plazos_agregar(&W.pz, &e) != OS_OK)
                bad("interno: cola de plazos llena");
            break;
        }
        break;
    case M_IRQ:
        W.now += PERIOD;
        while (plazos_sacar_vencido(&W.pz, W.now, &e))
            time_reply(&e, 0);
        break;
    case M_RAISE:
        if (plazos_raise(&W.pz, &W.mk[H10D_TIME], KIND_SERVER, pidx(m.p), TID, &e))
            time_reply(&e, 1);
        break;
    case M_CLEAR:
        plazos_clear(&W.mk[H10D_TIME], pidx(m.p), TID);
        break;
    case M_DRAIN:
        plazos_descartar_hilo(&W.pz, &W.mk[H10D_TIME], KIND_SERVER, pidx(m.p), TID, cb_drop, 0);
        break;
    case M_EXIT:
        plazos_salir(&W.pz, &W.mk[H10D_TIME], KIND_SERVER, pidx(m.p), cb_drop, 0);
        break;
    }
}

static void serve_msg(unsigned s, struct msg m)
{
    W.cur_who = m.k == M_WWRITE ? WHO_WRITER : m.k == M_WREAD ? WHO_READER : m.p;
    W.cur_server = (uint8_t)s;
    W.cur_op = m.k;
    if (m.k == M_DRAIN && marked(s, m.p))
        note(N_DRAIN_WITH_MARK);
    if (s == H10D_CONSOLE)
        serve_console(m);
    else if (s == H10D_PIPES)
        serve_pipes(m);
    else
        serve_time(m);
}

static void serve(unsigned s, unsigned i)
{
    struct msg m = W.in[s][i];

    memmove(&W.in[s][i], &W.in[s][i + 1], (W.in_n[s] - i - 1) * sizeof W.in[s][0]);
    W.in_n[s]--;
    serve_msg(s, m);
}

/* --- Thread 1 ---------------------------------------------------------------------------- */

static void check_no_mark(unsigned p, const char *what)
{
    unsigned s;

    for (s = 0; s < H10D_SERVERS; s++)
        if (marked(s, p))
            bad("I4: una marca sobrevive %s (servidor %s)", what, SERVER_NAME[s]);
}

static void thread_step(unsigned p)
{
    struct thread *th = &W.t[p];
    struct frame *f;
    const char *txt;

    if (th->notif) {
        th->notif = 0;
        th->tw = 'T';
        to_os2(H10D_IN_TAKE, (uint8_t)p);
        return;
    }
    if (th->early)
        bad("I6: tras INTERRUPTED, el programa ejecuta una instrucción sin recibir su señal");
    f = &th->fr[th->nfr - 1];
    txt = script_of(p, f->s);
    if (f->pc < strlen(txt)) {
        uint8_t op = (uint8_t)txt[f->pc++];

        th->req_h = f->h;
        switch (op) {
        case 'W':
            th->tw = 'W';
            to_os2(H10D_IN_WAIT, (uint8_t)p);
            break;
        case 'X':
            th->tw = 'X';
            to_os2(H10D_IN_EXEC, (uint8_t)p);
            break;
        case 'A':
            th->tw = 'A';
            to_os2(H10D_IN_ACK, (uint8_t)p);
            break;
        default:
            if (f->s == 3)
                note(N_REUSED_REQUEST);
            th->tw = op;
            send(server_of(op), op, (uint8_t)p);
            break;
        }
    } else if (f->h) {
        th->nfr--;
        th->tw = 'R';
        th->returned = 1;
        to_os2(H10D_IN_RETURN, (uint8_t)p);
    } else {
        th->nfr = 0;
        th->finished = 1;
        if (f->s == 2)
            to_os2(H10D_IN_END, (uint8_t)p);
    }
}

/* A reply of os2 to thread 1 of p. */
static void os2_reply(unsigned p, uint8_t r)
{
    struct thread *th = &W.t[p];

    if (th->stopped) {
        note(N_REPLY_TO_STOPPED);
        return;
    }
    switch (th->tw) {
    case 'T':
        check_no_mark(p, "a la entrega (signal_take)");
        if (r == H10D_DELIVER) {
            if (in_handler(th))
                note(N_NESTED);
            else if (th->returned)
                note(N_NEW_AFTER_RETURN);
            if (th->nfr >= NFR)
                bad("interno: demasiados manejadores anidados");
            th->fr[th->nfr].s = 1;
            th->fr[th->nfr].pc = 0;
            th->fr[th->nfr].h = 1;
            th->nfr++;
            th->early = 0;
        } else if (r != H10D_NOTHING) {
            bad("interno: respuesta %d a signal_take", r);
        }
        break;
    case 'A':
    case 'R':
        if (r != H10D_OK)
            bad("interno: respuesta %d a un reconocimiento", r);
        break;
    case 'W':
    case 'X':
        if (r == H10D_INTERRUPTED) {
            if (th->tw == 'X')
                bad("I6: un DosExecPgm síncrono fue interrumpido (D-346, 3)");
            th->early = 1;
        } else if (r != H10D_OK) {
            bad("interno: respuesta %d a una espera de os2", r);
        }
        break;
    default:
        bad("I1: os2 responde al hilo 1, que no espera su respuesta (respuesta doble)");
    }
    th->tw = 0;
}

static void stop_thread(unsigned p)
{
    struct thread *th = &W.t[p];
    unsigned s, i;

    th->stopped = 1;
    th->tw = 0;
    th->tok = 0;
    th->notif = 0;
    th->early = 0;
    th->nfr = 0;
    /* seL4 takes a stopped thread out of the queue of the endpoint it calls. */
    for (s = 0; s < H10D_SERVERS; s++)
        for (i = 0; i < W.in_n[s];) {
            uint8_t k = W.in[s][i].k;

            if (W.in[s][i].p == p && strchr("CKPQS", k) != 0) {
                memmove(&W.in[s][i], &W.in[s][i + 1], (W.in_n[s] - i - 1) * sizeof W.in[s][0]);
                W.in_n[s]--;
            } else {
                i++;
            }
        }
    for (i = 0; i < W.oin_n;) {
        uint8_t k = W.oin[i].kind;

        if (W.oin[i].proc == p && (k == H10D_IN_TAKE || k == H10D_IN_ACK || k == H10D_IN_RETURN ||
                                   k == H10D_IN_WAIT || k == H10D_IN_EXEC)) {
            memmove(&W.oin[i], &W.oin[i + 1], (W.oin_n - i - 1) * sizeof W.oin[0]);
            W.oin_n--;
        } else {
            i++;
        }
    }
}

static void add_refs(unsigned p)
{
    if (pipes_agregar(&W.pp, procid(p), os_handle(1), W.obj, PIPES_DERECHOS_LECTURA) != OS_OK ||
        pipes_agregar(&W.pp, procid(p), os_handle(2), W.obj, PIPES_DERECHOS_ESCRITURA) != OS_OK)
        bad("interno: referencias del tubo");
}

/* --- os2 --------------------------------------------------------------------------------- */

static void os2_handle(const struct h10d_in *m)
{
    struct h10d_effect e[H10D_MAX_EFFECTS + 8];
    unsigned n, i;

    if (m->kind == H10D_IN_BREAK && m->count > 0) {
        for (i = 0; i < C->nprocs; i++) {
            const struct thread *th = &W.t[i];
            int target = C->focus != H10D_NO_FOCUS ? i == C->focus : C->session[i] == m->session;

            if (!th->live)
                continue;
            if (!target) {
                note(N_OTHER_SESSION);
                continue;
            }
            if (th->ending) {
                note(N_KEY_AFTER_KILL);
                continue;
            }
            if (OS2->deliverable(W.os2, i))
                note(N_MERGED);
            else if (OS2->pending(W.os2, i))
                note(N_THIRD_MERGED);
            else if (in_handler(th))
                note(N_HELD);
        }
    }
    n = OS2->handle(W.os2, m, e);
    if (n > H10D_MAX_EFFECTS || W.work_n + n > NWORK)
        bad("interno: demasiados efectos de os2");
    for (i = 0; i < n; i++)
        W.work[W.work_n++] = e[i];
}

static void os2_work(void)
{
    struct h10d_effect e = W.work[0];
    unsigned p = e.proc;
    struct thread *th = &W.t[p];

    switch (e.kind) {
    default:
        break;
    }
    memmove(&W.work[0], &W.work[1], (W.work_n - 1u) * sizeof W.work[0]);
    W.work_n--;
    switch (e.kind) {
    case H10D_RAISE:
    case H10D_CLEAR:
    case H10D_DRAIN:
    case H10D_EXIT: {
        /* A synchronous call of os2: one step, sent and served (reduction 1
         * of the walk, above). */
        static const uint8_t K[] = { 0, 0, M_RAISE, M_CLEAR, M_DRAIN, M_EXIT };
        struct msg m;

        m.k = K[e.kind];
        m.p = (uint8_t)p;
        serve_msg(e.server, m);
        break;
    }
    case H10D_NOTIFY:
        if (!th->stopped && th->live)
            th->notif = 1;
        break;
    case H10D_REPLY:
        os2_reply(p, e.reply);
        break;
    case H10D_STOP:
        stop_thread(p);
        break;
    case H10D_RESTART:
        check_no_mark(p, "al hilo 1 (reinicio)");
        note(N_RESTART);
        th->stopped = 0;
        th->ending = 1;
        th->inc++;
        th->fr[0].s = 2;
        th->fr[0].pc = 0;
        th->fr[0].h = 0;
        th->nfr = 1;
        th->finished = 0;
        th->returned = 0;
        break;
    case H10D_REUSE: {
        unsigned s, t;

        for (s = 0; s < H10D_SERVERS; s++)
            for (t = 0; t < MAXT; t++)
                if (marks_test(&W.mk[s], pidx(p), t))
                    bad("I4: una marca sobrevive al proceso (servidor %s)", SERVER_NAME[s]);
        note(N_REUSE);
        memset(th, 0, sizeof *th);
        th->live = 1;
        th->gen = (uint8_t)(W.t[p].gen + 2u);
        th->inc = (uint8_t)(W.t[p].inc + 1u);
        if (C->reuse && C->reuse[0]) {
            th->fr[0].s = 3;
            th->nfr = 1;
        } else {
            th->finished = 1;
        }
        add_refs(p);
        break;
    }
    default:
        bad("interno: efecto %d", e.kind);
    }
}

/* --- Steps ------------------------------------------------------------------------------- */

enum act_kind {
    A_KEY = 1, A_LINE, A_KEYDATA, A_PDATA, A_PSPACE, A_TICK, A_CHILD, A_KILL, A_THREAD, A_SERVER, A_OS2_WORK,
    A_OS2_MSG, A_OS2_BREAK,
};

struct act {
    uint8_t kind, a, b;
};

#define MAXACT 48u

/* The process in slot p sends requests to server s in some script. */
static int uses(unsigned p, unsigned s)
{
    const char *sc[4];
    unsigned i;
    const char *c;

    sc[0] = script_of(p, 0);
    sc[1] = script_of(p, 1);
    sc[2] = script_of(p, 2);
    sc[3] = script_of(p, 3);
    for (i = 0; i < 4; i++)
        for (c = sc[i]; *c; c++)
            if (strchr("CKPQS", *c) != 0 && server_of((uint8_t)*c) == s)
                return 1;
    return 0;
}

static unsigned enabled(struct act *a)
{
    unsigned n = 0, p, s, i;

#define ADD(k, x, y) do { a[n].kind = (k); a[n].a = (uint8_t)(x); a[n].b = (uint8_t)(y); n++; } while (0)
    if (W.keys_left)
        ADD(A_KEY, 0, 0);
    if (W.lines_left)
        ADD(A_LINE, 0, 0);
    if (W.keydata_left)
        ADD(A_KEYDATA, 0, 0);
    if (W.pdata_left && !W.writer_busy)
        ADD(A_PDATA, 0, 0);
    if (W.pspace_left && !W.reader_busy)
        ADD(A_PSPACE, 0, 0);
    if (W.ticks_left)
        ADD(A_TICK, 0, 0);
    for (p = 0; p < C->nprocs; p++) {
        const struct thread *th = &W.t[p];

        if (W.childs_left[p])
            ADD(A_CHILD, p, 0);
        if (W.kill_left[p] && th->live && !th->ending)
            ADD(A_KILL, p, 0);
        if (th->live && !th->stopped && !th->finished && th->tw == 0 && th->nfr > 0)
            ADD(A_THREAD, p, 0);
    }
    for (s = 0; s < H10D_SERVERS; s++)
        for (i = 0; i < W.in_n[s]; i++)
            ADD(A_SERVER, s, i);
    if (W.work_n) {
        const struct h10d_effect *e = &W.work[0];

        /* Reduction 2 of the walk: a call of os2 to a server that the
         * process never uses commutes with every other step. */
        if (e->kind >= H10D_RAISE && e->kind <= H10D_EXIT && !uses(e->proc, e->server)) {
            n = 0;
            ADD(A_OS2_WORK, 0, 0);
            return n;
        }
        ADD(A_OS2_WORK, 0, 0);
    } else {
        for (i = 0; i < W.oin_n; i++)
            ADD(A_OS2_MSG, i, 0);
        if (W.brk_notif)
            ADD(A_OS2_BREAK, 0, 0);
    }
#undef ADD
    if (n > MAXACT)
        bad("interno: demasiadas acciones");
    return n;
}

static void label(const struct act *a, char *b, size_t n)
{
    static const char *const WORK[] = { "", "notify", "raise", "clear", "drain", "exit", "reply", "stop",
                                        "restart", "reuse" };
    static const char *const IN[] = { "", "break", "take", "ack", "return", "wait", "exec", "child", "kill",
                                      "end" };

    switch (a->kind) {
    case A_KEY: snprintf(b, n, "tecla"); break;
    case A_LINE: snprintf(b, n, "línea"); break;
    case A_KEYDATA: snprintf(b, n, "carácter"); break;
    case A_PDATA: snprintf(b, n, "byte-al-tubo"); break;
    case A_PSPACE: snprintf(b, n, "espacio-en-tubo"); break;
    case A_TICK: snprintf(b, n, "vence-plazo"); break;
    case A_CHILD: snprintf(b, n, "hijo-termina(%u)", a->a); break;
    case A_KILL: snprintf(b, n, "fin-proceso(%u)", a->a); break;
    case A_THREAD: snprintf(b, n, "hilo(%u)", a->a); break;
    case A_SERVER:
        snprintf(b, n, "%s:%c(%u)", SERVER_NAME[a->a], W.in[a->a][a->b].k, W.in[a->a][a->b].p);
        break;
    case A_OS2_WORK:
        snprintf(b, n, "os2:%s(%u%s%s)", W.work[0].kind < 10 ? WORK[W.work[0].kind] : "?", W.work[0].proc,
                 W.work[0].kind >= H10D_RAISE && W.work[0].kind <= H10D_EXIT ? "," : "",
                 W.work[0].kind >= H10D_RAISE && W.work[0].kind <= H10D_EXIT ? SERVER_NAME[W.work[0].server] : "");
        break;
    case A_OS2_MSG:
        snprintf(b, n, "os2<-%s(%u)", W.oin[a->a].kind < 10 ? IN[W.oin[a->a].kind] : "?", W.oin[a->a].proc);
        break;
    case A_OS2_BREAK: snprintf(b, n, "os2<-break_take"); break;
    default: snprintf(b, n, "?"); break;
    }
}

static void apply(const struct act *a)
{
    unsigned i;

    switch (a->kind) {
    case A_KEY: {
        struct textses_tecla cc;

        memset(&cc, 0, sizeof cc);
        cc.caracter = 0x03;
        cc.scan = 0x2E;
        W.cons.activa = C->key_session[W.keys_sent];
        W.keys_left--;
        W.keys_sent++;
        consola_entrada_tecla(&W.cons, &cc);
        break;
    }
    case A_LINE:
        W.lines_left--;
        push_key('x');
        push_key('\r');
        W.lines_pushed++;
        send(H10D_CONSOLE, M_IRQ, 0);
        break;
    case A_KEYDATA:
        W.keydata_left--;
        push_key('k');
        W.keys_pushed++;
        send(H10D_CONSOLE, M_IRQ, 0);
        break;
    case A_PDATA:
        W.pdata_left--;
        W.writer_busy = 1;
        send(H10D_PIPES, M_WWRITE, 0);
        break;
    case A_PSPACE:
        W.pspace_left--;
        W.reader_busy = 1;
        send(H10D_PIPES, M_WREAD, 0);
        break;
    case A_TICK:
        W.ticks_left--;
        send(H10D_TIME, M_IRQ, 0);
        break;
    case A_CHILD:
        W.childs_left[a->a]--;
        to_os2(H10D_IN_CHILD, a->a);
        break;
    case A_KILL:
        W.kill_left[a->a] = 0;
        to_os2(H10D_IN_KILL, a->a);
        break;
    case A_THREAD:
        thread_step(a->a);
        break;
    case A_SERVER:
        serve(a->a, a->b);
        break;
    case A_OS2_WORK:
        os2_work();
        break;
    case A_OS2_MSG: {
        struct h10d_in m = W.oin[a->a];

        memmove(&W.oin[a->a], &W.oin[a->a + 1], (W.oin_n - a->a - 1u) * sizeof W.oin[0]);
        W.oin_n--;
        os2_handle(&m);
        break;
    }
    case A_OS2_BREAK: {
        struct h10d_in m;
        uint32_t count, session;

        W.brk_notif = 0;
        if (consola_break_take(&W.cons, OS2_ID, &count, &session) != 0)
            bad("interno: os2 no es el suscriptor");
        memset(&m, 0, sizeof m);
        m.kind = H10D_IN_BREAK;
        m.count = (uint8_t)count;
        m.session = (uint8_t)session;
        os2_handle(&m);
        break;
    }
    }
    /* I5 and the filter by session, after every step. */
    for (i = 0; i < C->nprocs; i++) {
        if (OS2->deliveries(W.os2, i) > W.keys_sent)
            bad("I5: el proceso %u recibió %u entregas con %u teclas", i, OS2->deliveries(W.os2, i), W.keys_sent);
        if (C->forbidden == i + 1u && (OS2->pending(W.os2, i) || OS2->deliveries(W.os2, i) > 0 ||
                                       W.t[i].early || W.t[i].notif))
            bad("filtro: el proceso %u, de otra sesión o sin el foco, recibió una señal", i);
    }
}

/* --- Final states ------------------------------------------------------------------------- */

static void final_checks(void)
{
    unsigned p, s, i, kept, got;
    int any_kill = 0, intr = 0;

    for (p = 0; p < C->nprocs; p++) {
        const struct thread *th = &W.t[p];

        any_kill |= C->kill[p];
        intr |= th->intr_data;
        if (!th->live)
            continue;
        if (th->tw != 0 && !th->stopped && OS2->deliverable(W.os2, p))
            bad("I3: el hilo 1 del proceso %u queda bloqueado con una señal entregable", p);
        for (s = 0; s < H10D_SERVERS; s++)
            if (marked(s, p) && !OS2->pending(W.os2, p))
                bad("I4: una marca sobrevive sin señal pendiente (servidor %s, proceso %u)", SERVER_NAME[s], p);
    }
    for (i = 0; i < W.tk_n; i++) {
        const struct tok *t = &W.tk[i];

        if (t->state != TOK_WAITING || t->who >= H10D_MAX_PROCS)
            continue;
        if (!(W.t[t->who].inc == t->inc && !W.t[t->who].stopped && W.t[t->who].tw && W.t[t->who].tok == i + 1u))
            bad("I1: una llamada a %s nunca se responde ni se descarta", SERVER_NAME[t->server]);
    }
    if (any_kill)
        return;   /* I7 only without the end of a process: a stopped thread may have taken data (D-252, 4) */
    if (C->lines) {
        int32_t rest;
        uint32_t waiting;
        int editing;

        reads_counts(&W.rd, &waiting, &editing, &rest);
        kept = W.kq_n / 2u + (rest > 0);
        for (got = 0, p = 0; p < C->nprocs; p++)
            got += W.t[p].lines;
        if (W.lines_pushed != got + kept)
            bad("I7: líneas: %u llegaron, %u entregadas y %u guardadas", W.lines_pushed, got, kept);
    }
    if (C->keydata) {
        for (got = 0, p = 0; p < C->nprocs; p++)
            got += W.t[p].keys;
        if (W.keys_pushed != got + W.kq_n)
            bad("I7: teclas: %u llegaron, %u entregadas y %u guardadas", W.keys_pushed, got, W.kq_n);
    }
    if (C->pdata || C->pspace || C->prefill) {
        unsigned in = W.pbytes_in, out = W.pbytes_read + W.pipe[0].n;

        for (p = 0; p < C->nprocs; p++) {
            in += W.t[p].pwrote;
            out += W.t[p].pread;
        }
        if (in != out)
            bad("I7: tubo: %u bytes entraron y %u salieron o quedan", in, out);
    }
    if (intr && (C->lines || C->keydata || C->pdata))
        note(N_SIGNAL_FIRST_DATA_KEPT);
}

/* --- The walk ----------------------------------------------------------------------------- */

struct entry {
    uint64_t a, b;
    double paths;
    uint8_t done;
};

static struct entry *table;
static size_t table_cap, table_n;
static uint64_t transitions, finals;

static void table_reset(void)
{
    if (table == 0) {
        table_cap = (size_t)1 << 20;
        table = calloc(table_cap, sizeof *table);
        if (table == 0) {
            fprintf(stderr, "h10d: sin memoria\n");
            exit(2);
        }
    } else {
        memset(table, 0, table_cap * sizeof *table);
    }
    table_n = 0;
}

static struct entry *table_slot(struct entry *t, size_t cap, uint64_t a, uint64_t b)
{
    size_t i = (size_t)(a ^ (b >> 7)) & (cap - 1);

    while (t[i].a != 0 && (t[i].a != a || t[i].b != b))
        i = (i + 1) & (cap - 1);
    return &t[i];
}

static void table_grow(void)
{
    size_t cap = table_cap * 2, i;
    struct entry *t = calloc(cap, sizeof *t);

    if (t == 0) {
        fprintf(stderr, "h10d: sin memoria\n");
        exit(2);
    }
    for (i = 0; i < table_cap; i++)
        if (table[i].a != 0)
            *table_slot(t, cap, table[i].a, table[i].b) = table[i];
    free(table);
    table = t;
    table_cap = cap;
}

static void hash_world(uint64_t *ra, uint64_t *rb)
{
    const unsigned char *p = (const unsigned char *)&W;
    size_t n = sizeof W, i;
    uint64_t a = 0x243F6A8885A308D3u, b = 0x13198A2E03707344u;

    for (i = 0; i + 8 <= n; i += 8) {
        uint64_t w;

        memcpy(&w, p + i, 8);
        a = (a ^ w) * 0x9E3779B97F4A7C15u;
        a ^= a >> 29;
        b = (b + w) * 0xC2B2AE3D27D4EB4Fu;
        b = (b << 31) | (b >> 33);
    }
    for (; i < n; i++) {
        a = (a ^ p[i]) * 0x9E3779B97F4A7C15u;
        b = (b + p[i]) * 0xC2B2AE3D27D4EB4Fu;
    }
    *ra = a | 1u;   /* 0 marks an empty slot */
    *rb = b;
}

#define MAXDEPTH 400u
static char trace[MAXDEPTH][48];
static unsigned cur_depth;   /* depth of the step in course, for the path of a violation */
static struct world snaps[MAXDEPTH];   /* the state before the steps of each depth */

static double walk(unsigned depth)
{
    uint64_t a, b;
    struct entry *e;
    struct act acts[MAXACT];
    unsigned n, i;
    double paths = 0;
    struct world *snap = &snaps[depth];

    hash_world(&a, &b);
    e = table_slot(table, table_cap, a, b);
    if (e->a != 0) {
        if (!e->done)
            bad("interno: ciclo en el grafo de estados");
        return e->paths;
    }
    if (depth >= MAXDEPTH)
        bad("interno: profundidad máxima");
    e->a = a;
    e->b = b;
    table_n++;
    n = enabled(acts);
    if (n == 0) {
        cur_depth = depth ? depth - 1 : 0;
        final_checks();
        finals++;
        paths = 1;
    } else {
        *snap = W;
        for (i = 0; i < n; i++) {
            W = *snap;
            label(&acts[i], trace[depth], sizeof trace[depth]);
            cur_depth = depth;
            apply(&acts[i]);
            transitions++;
            paths += walk(depth + 1);
        }
    }
    if (table_n * 2 > table_cap)
        table_grow();
    e = table_slot(table, table_cap, a, b);   /* the table may have grown */
    e->paths = paths;
    e->done = 1;
    return paths;
}

static void reset_world(void)
{
    struct h10d_setup setup;
    uint32_t rr, rw, n;
    int deferred;
    unsigned p, s, i;

    memset(&W, 0, sizeof W);
    for (s = 0; s < H10D_SERVERS; s++)
        marks_init(&W.mk[s], W.mkmem[s], MAXP, MAXT);
    reads_init(&W.rd, W.rdops, NOPS, &RFN, &W.mk[H10D_CONSOLE]);
    pipes_init(&W.pp, W.pipe, 1, W.refs, 8, W.pops, NOPS, W.space, W.used, 1, &PFN, &W.mk[H10D_PIPES]);
    plazos_init(&W.pz, W.pzm, NOPS);
    consola_init(&W.cons, dummy_ses, 2, dummy_outs, 1);
    consola_break_init(&W.cons, &W.brk, cb_break, 0);
    consola_break_subscribe(&W.cons, OS2_ID, 1);
    for (p = 0; p < C->nprocs; p++) {
        struct thread *th = &W.t[p];

        th->live = 1;
        th->gen = 1;
        th->inc = 1;
        if (C->main[p] && C->main[p][0])
            th->nfr = 1;
        else
            th->finished = 1;
    }
    if (pipes_crear(&W.pp, procid(0), os_handle(1), os_handle(2), PIPES_BLOQUE, &W.obj, &rr, &rw) != OS_OK)
        bad("interno: crear el tubo");
    for (p = 1; p < C->nprocs; p++)
        add_refs(p);
    if (pipes_agregar(&W.pp, os_procid_make(PID_WORLD, 1), os_handle(1), W.obj, PIPES_DERECHOS_LECTURA) != OS_OK ||
        pipes_agregar(&W.pp, os_procid_make(PID_WORLD, 1), os_handle(2), W.obj, PIPES_DERECHOS_ESCRITURA) != OS_OK)
        bad("interno: referencias del mundo");
    if (C->prefill) {
        static const uint8_t one[1] = { 'z' };

        W.cur_who = WHO_WRITER;
        for (i = 0; i < PIPES_BLOQUE; i++) {
            deferred = 0;
            if (pipes_escribir(&W.pp, PID_WORLD, 1, os_handle(2), one, 1, 0, &n, &deferred) != OS_OK || deferred)
                bad("interno: llenar el tubo");
            W.pbytes_in += n;
        }
    }
    W.keys_left = C->nkeys;
    W.lines_left = C->lines;
    W.keydata_left = C->keydata;
    W.pdata_left = C->pdata;
    W.pspace_left = C->pspace;
    W.ticks_left = C->ticks;
    for (p = 0; p < H10D_MAX_PROCS; p++) {
        W.childs_left[p] = C->childs[p];
        W.kill_left[p] = C->kill[p];
    }
    memset(&setup, 0, sizeof setup);
    setup.nprocs = C->nprocs;
    setup.focus = C->focus;
    for (p = 0; p < C->nprocs; p++)
        setup.session[p] = C->session[p];
    OS2->reset(W.os2, &setup, MUTANT);
}

struct result {
    uint64_t states, transitions, finals;
    double orders;
    int violation;
};

/* Walks one script; on a violation prints it with its path and returns 1. */
static int explore(const struct config *c, struct result *r, int quiet)
{
    unsigned depth;

    C = c;
    table_reset();
    transitions = finals = 0;
    if (setjmp(bad_jmp)) {
        r->violation = 1;
        if (!quiet) {
            printf("    VIOLACIÓN en «%s»: %s\n      camino:", c->name, bad_msg);
            for (depth = 0; depth <= cur_depth && depth < MAXDEPTH; depth++)
                printf(" %s", trace[depth]);
            printf("\n");
        }
        return 1;
    }
    memset(trace, 0, sizeof trace);
    cur_depth = 0;
    reset_world();
    r->orders += walk(0);
    r->states += table_n;
    r->transitions += transitions;
    r->finals += finals;
    return 0;
}

/* --- Scripts of the walk -------------------------------------------------------------------- */

#define MAXCONF 4096u
static struct config confs[MAXCONF];
static char strings[MAXCONF][3][8];
static unsigned nconfs;

static struct config *new_conf(const char *name)
{
    struct config *c;

    if (nconfs >= MAXCONF) {
        fprintf(stderr, "h10d: demasiados guiones\n");
        exit(2);
    }
    c = &confs[nconfs++];
    memset(c, 0, sizeof *c);
    c->name = name;
    c->nprocs = 1;
    c->focus = H10D_NO_FOCUS;
    return c;
}

static const char *keep(unsigned k, const char *s)
{
    snprintf(strings[nconfs - 1][k], sizeof strings[0][0], "%s", s);
    return strings[nconfs - 1][k];
}

static void set_data(struct config *c, char op, uint8_t d)
{
    switch (op) {
    case 'C': c->lines = d; break;
    case 'K': c->keydata = d; break;
    case 'P': c->pdata = d; break;
    case 'Q': c->pspace = d; c->prefill = 1; break;
    case 'S': c->ticks = d; break;
    }
}

struct sweep {
    const char *name;
    unsigned first, n;
};

static struct sweep sweeps[4];
static unsigned nsweeps;
static int no_limit;   /* --sin-limite: the single-server sweep at the sizes of the model */

static void build_sweeps(void)
{
    static const char OPS[] = "CKPQS";
    static const char *const WMAIN[] = { "W", "X", "WC", "XC", "CW" };
    static const char *const WHAND[] = { "", "C", "A", "CA" };
    static const char *const TMAIN[] = { "CPS", "SPC" };
    static const char *const THAND[] = { "", "A", "S" };
    unsigned o, m, h, k, kill, d, i;
    char buf[8];

    /* 1. One server at a time, as the model (section 3, «Evidence»). */
    sweeps[nsweeps].name = "un servidor (C, K, P, Q, S)";
    sweeps[nsweeps].first = nconfs;
    for (o = 0; o < 5; o++) {
        char op = OPS[o];
        const char *mains[2];
        const char *hands[5];
        char s1[2] = { op, 0 }, s2[3] = { op, op, 0 }, h2[3] = { op, 'A', 0 }, h3[3] = { 'A', op, 0 };

        mains[0] = s1;
        mains[1] = s2;
        hands[0] = "";
        hands[1] = s1;
        hands[2] = "A";
        hands[3] = h2;
        hands[4] = h3;
        for (m = 0; m < 2; m++)
            for (h = 0; h < 5; h++)
                for (k = 1; k <= 3; k++)
                    for (kill = 0; kill <= 1; kill++)
                        for (d = 0; d <= 2; d++) {
                            struct config *c;

                            if (kill && k + d > 3 && !no_limit)
                                continue;   /* limit of the walk: with the end, keys and data at most 3 */
                            c = new_conf("un servidor");

                            c->main[0] = keep(0, mains[m]);
                            c->handler = keep(1, hands[h]);
                            c->exitp = keep(2, s1);
                            c->nkeys = (uint8_t)k;
                            c->kill[0] = (uint8_t)kill;
                            set_data(c, op, (uint8_t)d);
                        }
    }
    sweeps[nsweeps].n = nconfs - sweeps[nsweeps].first;
    nsweeps++;

    /* 2. Waits inside os2, played by the driver (the real ones go to d2). */
    sweeps[nsweeps].name = "esperas de os2 (W, X) con el driver";
    sweeps[nsweeps].first = nconfs;
    for (m = 0; m < 5; m++)
        for (h = 0; h < 4; h++)
            for (k = 1; k <= 3; k++)
                for (kill = 0; kill <= 1; kill++)
                    for (d = 0; d <= 1; d++) {
                        struct config *c;

                        if (k + d + kill > 3)
                            continue;   /* limit of the walk */
                        c = new_conf("esperas de os2");

                        c->main[0] = WMAIN[m];
                        c->handler = WHAND[h];
                        c->exitp = "C";
                        c->nkeys = (uint8_t)k;
                        c->kill[0] = (uint8_t)kill;
                        c->lines = (uint8_t)d;
                        c->childs[0] = 1;
                    }
    sweeps[nsweeps].n = nconfs - sweeps[nsweeps].first;
    nsweeps++;

    /* 3. The three servers in one thread. */
    sweeps[nsweeps].name = "tres servidores (C, P y S en un hilo)";
    sweeps[nsweeps].first = nconfs;
    for (m = 0; m < 2; m++)
        for (h = 0; h < 3; h++)
            for (k = 1; k <= 2; k++)
                for (kill = 0; kill <= 1; kill++) {
                    struct config *c;

                    if (k + kill > 2)
                        continue;   /* limit of the walk */
                    c = new_conf("tres servidores");

                    c->main[0] = TMAIN[m];
                    c->handler = THAND[h];
                    c->exitp = "S";
                    c->nkeys = (uint8_t)k;
                    c->kill[0] = (uint8_t)kill;
                    c->lines = 1;
                    c->pdata = 1;
                    c->ticks = 1;
                }
    sweeps[nsweeps].n = nconfs - sweeps[nsweeps].first;
    nsweeps++;

    /* 4. Two processes: sessions, focus and the reuse of a PID index. */
    sweeps[nsweeps].name = "dos procesos (sesiones, foco, PID reutilizado)";
    sweeps[nsweeps].first = nconfs;
    for (i = 0; i < 3; i++)                 /* sessions (0,0) without focus, (0,1) without focus, (0,0) focus on 1 */
        for (h = 0; h < 1; h++)
            for (k = 1; k <= 2; k++)
                for (kill = 0; kill <= 1; kill++) {
                    struct config *c;

                    if (k + kill > 2)
                        continue;   /* limit of the walk */
                    c = new_conf("dos procesos");
                    snprintf(buf, sizeof buf, "%s", "A");
                    c->nprocs = 2;
                    c->main[0] = "C";
                    c->main[1] = "C";
                    c->handler = keep(1, buf);
                    c->exitp = "";
                    c->reuse = "C";
                    c->session[1] = i == 1;
                    c->focus = i == 2 ? 1 : H10D_NO_FOCUS;
                    c->forbidden = i == 1 ? 2 : 0;   /* session 1: never a signal */
                    c->nkeys = (uint8_t)k;
                    c->kill[0] = (uint8_t)kill;
                    c->lines = 1;
                }
    sweeps[nsweeps].n = nconfs - sweeps[nsweeps].first;
    nsweeps++;
}

/* --- Named cases ---------------------------------------------------------------------------- */

struct named {
    const char *name;
    struct config c;
    int must[4];      /* notes that must be seen (-1: none) */
    int never[2];     /* notes that must never be seen (-1: none) */
};

static struct named named[24];
static unsigned nnamed;

static struct named *new_named(const char *name)
{
    struct named *n = &named[nnamed++];

    memset(n, 0, sizeof *n);
    n->name = name;
    n->c.name = name;
    n->c.nprocs = 1;
    n->c.focus = H10D_NO_FOCUS;
    n->must[0] = n->must[1] = n->must[2] = n->must[3] = -1;
    n->never[0] = n->never[1] = -1;
    return n;
}

static void build_named(void)
{
    static const char *const G2[3][2] = { { "C", "C" }, { "P", "P" }, { "S", "S" } };
    static const char *const G2N[3] = {
        "G2 una marca vieja no interrumpe la lectura del manejador: console (C, manejador C, 1 tecla)",
        "G2 una marca vieja no interrumpe la lectura del manejador: pipes (P, manejador P, 1 tecla)",
        "G2 una marca vieja no interrumpe la espera del manejador: time (S, manejador S, 1 tecla)",
    };
    static const char *const G4[3] = { "CC", "PP", "SS" };
    static const char *const G4N[3] = {
        "G4 dato y señal a la vez dan una sola respuesta: console (CC, 1 tecla, 1 línea)",
        "G4 dato y señal a la vez dan una sola respuesta: pipes (PP, 1 tecla, 1 byte)",
        "G4 vencimiento y señal a la vez dan una sola respuesta: time (SS, 1 tecla, 1 vencimiento)",
    };
    struct named *n;
    unsigned i;

    n = new_named("G1 ninguna petición en camino queda bloqueada tras clear (C, manejador C, 1 tecla, 1 línea)");
    n->c.main[0] = "C";
    n->c.handler = "C";
    n->c.nkeys = 1;
    n->c.lines = 1;
    n->must[0] = N_PENDING_INTERRUPTED;
    n->must[1] = N_ARRIVAL_INTERRUPTED;
    n->must[2] = N_HANDLER_READ_WAITED;

    for (i = 0; i < 3; i++) {
        n = new_named(G2N[i]);
        n->c.main[0] = G2[i][0];
        n->c.handler = G2[i][1];
        n->c.nkeys = 1;
        set_data(&n->c, G2[i][0][0], 1);
        n->must[0] = N_HANDLER_READ_WAITED;
        n->must[1] = N_PENDING_INTERRUPTED;
        n->never[0] = N_HANDLER_INTERRUPTED;
    }

    n = new_named("G3a el hilo 1 reiniciado no hereda la marca (C; fin del proceso con 2 teclas; salida C)");
    n->c.main[0] = "C";
    n->c.handler = "";
    n->c.exitp = "C";
    n->c.nkeys = 2;
    n->c.lines = 1;
    n->c.kill[0] = 1;
    n->must[0] = N_RESTART;
    n->must[1] = N_DRAIN_WITH_MARK;
    n->must[2] = N_KEY_AFTER_KILL;
    n->never[0] = N_EXIT_INTERRUPTED;

    n = new_named("G3b el PID reutilizado no hereda la marca (C; fin del proceso; el índice se reutiliza con C)");
    n->c.main[0] = "C";
    n->c.handler = "";
    n->c.exitp = "";
    n->c.reuse = "C";
    n->c.nkeys = 1;
    n->c.lines = 2;
    n->c.kill[0] = 1;
    n->must[0] = N_REUSE;
    n->must[1] = N_REUSED_REQUEST;
    n->must[2] = N_DRAIN_WITH_MARK;

    for (i = 0; i < 3; i++) {
        n = new_named(G4N[i]);
        n->c.main[0] = G4[i];
        n->c.handler = "";
        n->c.nkeys = 1;
        set_data(&n->c, G4[i][0], 1);
        n->must[0] = N_DATA_FIRST;
        n->must[1] = N_PENDING_INTERRUPTED;
        if (i < 2)
            n->must[2] = N_SIGNAL_FIRST_DATA_KEPT;
    }

    n = new_named("G5a tres teclas: fusión, retención, anidamiento y tercera fusionada (C, manejador AC)");
    n->c.main[0] = "C";
    n->c.handler = "AC";
    n->c.nkeys = 3;
    n->c.lines = 1;
    n->must[0] = N_MERGED;
    n->must[1] = N_HELD;
    n->must[2] = N_NESTED;
    n->must[3] = N_THIRD_MERGED;

    n = new_named("G5b dos teclas: señal nueva tras el retorno (CC, manejador C)");
    n->c.main[0] = "CC";
    n->c.handler = "C";
    n->c.nkeys = 2;
    n->c.lines = 2;
    n->must[0] = N_NEW_AFTER_RETURN;
    n->must[1] = N_HELD;

    n = new_named("sesiones: sin foco, solo la sesión de la tecla (proceso 1 en la sesión 1)");
    n->c.nprocs = 2;
    n->c.main[0] = "C";
    n->c.main[1] = "C";
    n->c.handler = "A";
    n->c.session[1] = 1;
    n->c.forbidden = 2;
    n->c.nkeys = 2;
    n->c.lines = 1;
    n->must[0] = N_OTHER_SESSION;
    n->must[1] = N_PENDING_INTERRUPTED;

    n = new_named("sesiones: con foco en el proceso 1, el proceso 0 de la misma sesión sin señal");
    n->c.nprocs = 2;
    n->c.main[0] = "C";
    n->c.main[1] = "C";
    n->c.handler = "A";
    n->c.focus = 1;
    n->c.forbidden = 1;
    n->c.nkeys = 2;
    n->c.lines = 1;
    n->must[0] = N_OTHER_SESSION;
    n->must[1] = N_PENDING_INTERRUPTED;

    n = new_named("raise contra xfer.drain en el protocolo: tecla y fin del proceso con C, P y S");
    n->c.main[0] = "CPS";
    n->c.handler = "";
    n->c.exitp = "";
    n->c.nkeys = 1;
    n->c.lines = 1;
    n->c.pdata = 1;
    n->c.ticks = 1;
    n->c.kill[0] = 1;
    n->must[0] = N_DRAIN_WITH_MARK;
    n->must[1] = N_KEY_AFTER_KILL;
    n->must[2] = N_REPLY_TO_STOPPED;
    n->must[3] = N_DATA_TO_STOPPED;
}

/*
 * raise against xfer.drain on the cores alone, in both orders, for each of
 * the three servers, with a call waiting (Spec H10, H10d, section 5, «End of
 * one thread»). raise, then drain: the call is answered INTERRUPTED once and
 * the drain drops nothing; the mark dies with the drain. drain, then raise:
 * the call is dropped once; the raise finds no call and leaves a mark, which
 * the protocol never allows (os2 sends no raise to a thread it stopped; the
 * named case above walks it), so the next clear or exit must remove it.
 */
static void serve_any(unsigned s, struct msg m)
{
    if (s == H10D_CONSOLE)
        serve_console(m);
    else if (s == H10D_PIPES)
        serve_pipes(m);
    else
        serve_time(m);
}

/* One server and one order; 0 if it behaves as the comment above says. */
static int raise_drain_case(unsigned s, unsigned order, const char **res)
{
    static const uint8_t OP[] = { M_LINE, M_PREAD, M_SLEEP };
    static struct msg m, r, d;   /* static: setjmp below */

    m.k = OP[s];
    m.p = 0;
    r.k = M_RAISE;
    r.p = 0;
    d.k = M_DRAIN;
    d.p = 0;
    *res = "ok";
    if (setjmp(bad_jmp))
        return 1;
    reset_world();
    W.t[0].tw = OP[s];
    W.cur_who = 0;
    W.cur_server = (uint8_t)s;
    W.cur_op = OP[s];
    serve_any(s, m);
    if (W.tk_n != 1 || W.tk[0].state != TOK_WAITING)
        bad("la llamada no quedó esperando");
    if (order == 0) {
        serve_any(s, r);
        serve_any(s, d);
        if (W.tk[0].state != TOK_ANSWERED || !W.t[0].early)
            bad("raise no respondió INTERRUPTED");
        if (marked(s, 0))
            bad("la marca sobrevive a drain");
    } else {
        W.t[0].stopped = 1;   /* the drain comes after the stop */
        serve_any(s, d);
        serve_any(s, r);
        if (W.tk[0].state != TOK_DROPPED)
            bad("drain no descartó la llamada");
        if (!marked(s, 0))
            bad("raise sin llamada no dejó la marca");
        *res = "ok (la marca queda: el protocolo nunca envía raise tras detener el hilo)";
    }
    return 0;
}

static int raise_vs_drain(void)
{
    static struct config c1;
    unsigned s, order, fails = 0;
    const char *res;

    memset(&c1, 0, sizeof c1);
    c1.name = "raise contra drain";
    c1.nprocs = 1;
    c1.main[0] = "C";
    c1.focus = H10D_NO_FOCUS;
    C = &c1;
    for (s = 0; s < H10D_SERVERS; s++)
        for (order = 0; order < 2; order++) {
            if (raise_drain_case(s, order, &res)) {
                printf("    %-7s %-14s FALLA: %s\n", SERVER_NAME[s], order ? "drain, raise" : "raise, drain", bad_msg);
                fails++;
            } else {
                printf("    %-7s %-14s %s\n", SERVER_NAME[s], order ? "drain, raise" : "raise, drain", res);
            }
        }
    return fails != 0;
}

/* --- Main ----------------------------------------------------------------------------------- */

static int run_named(struct named *n, int quiet)
{
    struct result r;
    uint64_t saved[N_NOTES];
    unsigned i;
    int fail = 0;

    memcpy(saved, notes, sizeof saved);
    memset(notes, 0, sizeof notes);
    memset(&r, 0, sizeof r);
    if (explore(&n->c, &r, quiet))
        fail = 1;
    for (i = 0; !fail && i < 4; i++)
        if (n->must[i] >= 0 && notes[n->must[i]] == 0) {
            if (!quiet)
                printf("    no se vio: %s\n", NOTE_NAME[n->must[i]]);
            fail = 1;
        }
    for (i = 0; !fail && i < 2; i++)
        if (n->never[i] >= 0 && notes[n->never[i]] != 0) {
            if (!quiet)
                printf("    se vio y no debía: %s\n", NOTE_NAME[n->never[i]]);
            fail = 1;
        }
    if (!quiet)
        printf("  %-4s %s\n        %llu estados, %.4g órdenes\n", fail ? "FALLA" : "ok", n->name,
               (unsigned long long)r.states, r.orders);
    for (i = 0; i < N_NOTES; i++)
        notes[i] += saved[i];
    return fail;
}

/* A rough cost of a script, to look for a violation in the small ones first. */
static unsigned cost(const struct config *c)
{
    unsigned p, k = c->nkeys + c->lines + c->keydata + c->pdata + c->pspace + c->ticks + 2u * c->nprocs;

    for (p = 0; p < c->nprocs; p++)
        k += 2u * c->kill[p] + c->childs[p] + (unsigned)strlen(c->main[p] ? c->main[p] : "");
    return k + (unsigned)strlen(c->handler ? c->handler : "");
}

/* Walks every script, cheapest first, until one violates; 1 and the
 * message if one does. */
static int find_violation(const char **where)
{
    struct result r;
    unsigned i, k, total = nconfs + nnamed;

    for (k = 0; k <= 32; k++)
        for (i = 0; i < total; i++) {
            const struct config *c = i < nnamed ? &named[i].c : &confs[i - nnamed];

            if (cost(c) != k)
                continue;
            memset(&r, 0, sizeof r);
            if (explore(c, &r, 1)) {
                *where = c->name;
                return 1;
            }
        }
    return 0;
}

int main(int argc, char **argv)
{
    static const struct {
        const char *name;
        enum h10d_mutant m;
    } MUTANTS[] = {
        { "raise_first", H10D_RAISE_FIRST },
        { "no_clear", H10D_NO_CLEAR },
        { "held_raises", H10D_HELD_RAISES },
        { "exec_interrupted", H10D_EXEC_INTERRUPTED },
    };
    struct result total;
    unsigned i, j, fails = 0;
    const char *where;

    setvbuf(stdout, 0, _IOLBF, 0);
    if (argc >= 2 && strcmp(argv[1], "--sin-limite") == 0) {
        no_limit = 1;
        argc--;
        argv++;
    }
    build_named();
    build_sweeps();
    if (argc == 2 && strcmp(argv[1], "--named") == 0) {
        for (i = 0; i < nnamed; i++)
            fails += (unsigned)run_named(&named[i], 0);
        fails += (unsigned)raise_vs_drain();
        printf("%s\n", fails ? "H10d d1, casos nombrados: FALLA" : "H10d d1, casos nombrados: ok");
        return fails != 0;
    }
    if (argc == 3 && strcmp(argv[1], "--sweep") == 0) {
        unsigned w = (unsigned)atoi(argv[2]);

        for (j = sweeps[w].first; j < sweeps[w].first + sweeps[w].n; j++) {
            struct result r;

            memset(&r, 0, sizeof r);
            fails += (unsigned)explore(&confs[j], &r, 0);
            printf("  %3u %-6s %-6s k=%u kill=%u d=%u/%u/%u/%u/%u: %llu estados\n", j, confs[j].main[0],
                   confs[j].handler, confs[j].nkeys, confs[j].kill[0], confs[j].lines, confs[j].keydata,
                   confs[j].pdata, confs[j].pspace, confs[j].ticks, (unsigned long long)r.states);
        }
        return fails != 0;
    }
    if (argc == 3 && strcmp(argv[1], "--expect-violation") == 0) {
        if (find_violation(&where)) {
            printf("  mutante %-28s detectado: %s\n      en «%s»\n", argv[2], bad_msg, where);
            return 0;
        }
        printf("  mutante %-28s NO detectado\n", argv[2]);
        return 1;
    }
    printf("== H10d, d1: protocolo interrupt sobre los núcleos reales (%s)\n", OS2->name);
    printf("  tamaño del estado: %zu bytes\n", sizeof W);
    memset(&total, 0, sizeof total);
    for (i = 0; i < nsweeps; i++) {
        struct result r;
        int bad_sweep = 0;

        memset(&r, 0, sizeof r);
        for (j = sweeps[i].first; j < sweeps[i].first + sweeps[i].n; j++)
            if (explore(&confs[j], &r, 0)) {
                bad_sweep = 1;
                fails++;
                break;
            }
        printf("  %-48s %4u guiones, %9llu estados, %10llu transiciones, %8llu finales, %.4g órdenes%s\n",
               sweeps[i].name, sweeps[i].n, (unsigned long long)r.states, (unsigned long long)r.transitions,
               (unsigned long long)r.finals, r.orders, bad_sweep ? "  FALLA" : "");
        total.states += r.states;
        total.transitions += r.transitions;
        total.finals += r.finals;
        total.orders += r.orders;
    }
    printf("  total: %u guiones, %llu estados, %llu transiciones, %llu finales, %.4g órdenes\n", nconfs,
           (unsigned long long)total.states, (unsigned long long)total.transitions,
           (unsigned long long)total.finals, total.orders);
    printf("  lo que vio el recorrido:\n");
    for (i = 0; i < N_NOTES; i++)
        printf("    %10llu  %s\n", (unsigned long long)notes[i], NOTE_NAME[i]);
    printf("== casos nombrados\n");
    for (i = 0; i < nnamed; i++)
        fails += (unsigned)run_named(&named[i], 0);
    printf("== raise contra xfer.drain sobre los núcleos, en los dos órdenes\n");
    fails += (unsigned)raise_vs_drain();
    printf("== mutantes del lado de os2 (driver)\n");
    for (i = 0; i < sizeof MUTANTS / sizeof MUTANTS[0]; i++) {
        MUTANT = MUTANTS[i].m;
        if (find_violation(&where)) {
            printf("  mutante %-17s detectado: %s\n      en «%s»\n", MUTANTS[i].name, bad_msg, where);
        } else {
            printf("  mutante %-17s NO detectado\n", MUTANTS[i].name);
            fails++;
        }
    }
    MUTANT = H10D_CORRECT;
    printf("%s\n", fails ? "H10d d1: FALLA" : "H10d d1: ok");
    return fails != 0;
}
