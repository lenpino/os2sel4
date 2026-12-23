/*
 * Host test of level 1 of H10d (Spec H10, H10d, section 5 and its precision
 * of 23 December 2026): the interruption protocol over the real cores of the
 * three servers that implement interrupt, of the signal core of os2 and of
 * the waits of os2. Written for stage d1 with a driver in the place of os2;
 * stage d2 runs it with the signal core.
 *
 *  - console: lib/consola/reads.c and line.c (the reads), and the router of
 *    lib/consola/consola.c for the break key (text.break_subscribe and
 *    text.break_take);
 *  - pipes: lib/pipes/pipes.c;
 *  - time: servers/time/plazos.c (the decision of a wait and the life of the
 *    mark live there, not in time.c);
 *  - the marks of the three: lib/marks/marks.c;
 *  - os2: the signal core lib/os2signal/os2signal.c behind driver.h (core.c),
 *    and the waits of os2 with their real modules: lib/os2hijos/os2hijos.c
 *    (DosWaitChild and the synchronous DosExecPgm), lib/os2sem/os2sem.c
 *    (DosRequestMutexSem) and lib/os2exec/proceso.c (DosWaitThread and the
 *    focus counter of DosSetSignalExceptionFocus).
 *
 * The test plays the glue of os2 between its messages and its modules (the
 * deferral of a wait, the replies of a module, the order of the termination),
 * thread 1 of every process (its scripts, its handlers, its exit routines),
 * thread 2 (it owns a mutex and releases it, it ends, it sets and releases
 * the focus) and the world (keys, data, deadlines, children, the end of a
 * process).
 *
 * An oracle checks the choice of the core at every key (rules 2 and 3, and
 * the precision of 23 December 2026 on a process that is ending): a process
 * that is not the target sees no change, and the target gets its type. The
 * order of arrival of the two types is kept apart by the test, and every
 * delivery with both types eligible must give the older one.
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
 *  I1 every blocked call is answered or dropped exactly once (also the waits
 *     inside os2);
 *  I2 no reply after a drop;
 *  I3 no thread 1 stays blocked with an eligible signal, and every eligible
 *     signal has a notification pending or a signal_take in course (checked
 *     whenever os2 has no effect left);
 *  I4 every mark belongs to an eligible signal of its thread (final states);
 *     none survives the delivery, the thread or the process;
 *  I5 no process receives more deliveries than keys;
 *  I6 after INTERRUPTED, the program runs no instruction before its signal;
 *  I7 data given to nobody stays in the server.
 * And rule 4: no signal is delivered while a handler of its type runs and has
 * not acknowledged it.
 *
 * Usage: h10d                      walk and named cases
 *        h10d --named              named cases and raise against xfer.drain only
 *        h10d --sweep N            one sweep, script by script (to measure)
 *        h10d --sin-limite --sweep 0  the single-server sweep without the limit
 *        h10d --expect-violation L a mutant L of a server or of the core (built
 *                                  by mutar.py) must be detected
 */

#include <setjmp.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "consola.h"
#include "driver.h"
#include "gen_errors.h"
#include "marks.h"
#include "os2exec.h"
#include "os2hijos.h"
#include "os2sem.h"
#include "os_tipos.h"
#include "pipes.h"
#include "plazos.h"
#include "reads.h"

/* --- Sizes ---------------------------------------------------------------------------- */

#define MAXP 5u          /* PID indexes 0 to 4: slot p is p + 1, the world is 4 */
#define MAXT 4u
#define TID 1u           /* thread 1 */
#define PID_WORLD 4u
#define KIND_OS2 1u      /* GEN_KIND_OS2 */
#define KIND_SERVER 3u   /* GEN_KIND_SERVER */
#define OS2_ID 0u        /* the server id of os2 for text.break_subscribe */
#define NOPS 5u          /* the bank: three OS/2 threads and the writer and the reader of the world */
#define NTOK 32u
#define NIN 12u
#define NWORK 48u
#define NFR 4u
#define NKQ 16u
#define MAXKEYS 4u
#define LEN_LINE 16u
#define PERIOD 10u       /* ns of a deadline of DosSleep */

#define WHO_WRITER 3u    /* the world: a writer and a reader of the pipe */
#define WHO_READER 4u
#define H10D_NO_FOCUS 0xFFu
#define SRV_OS2 3u       /* the server of a token of a wait inside os2 */

static const char *const SERVER_NAME[H10D_SERVERS + 1] = { "console", "pipes", "time", "os2" };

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
 * (requests to the servers, above); the waits inside os2, with their real
 * modules: W (DosWaitChild on a child that runs), X (a synchronous
 * DosExecPgm), M (DosRequestMutexSem with no deadline, on a mutex of thread
 * 2) and J (DosWaitThread on thread 2); and A (the handler acknowledges its
 * signal). The handler script serves both types. focus[p] is what thread 2
 * of p does with DosSetSignalExceptionFocus, one letter per step: S
 * (SIG_SETFOCUS) and U (SIG_UNSETFOCUS); focus (a slot) is a SIG_SETFOCUS
 * done before the walk.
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
    uint8_t mrel[H10D_MAX_PROCS];      /* thread 2 releases the mutex of M */
    uint8_t t2end[H10D_MAX_PROCS];     /* thread 2 ends (the target of J) */
    const char *focus_ops[H10D_MAX_PROCS];
    uint8_t prefill;         /* the pipe starts full (for the writes of Q) */
    uint8_t forbidden;       /* slot + 1 of a process that must never get a signal (filter); 0 = none */
    uint8_t gone;            /* directed tests: an ended process leaves its slot empty (no reuse) */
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
    uint8_t sig, acked;      /* a handler: its type, and whether it acknowledged it */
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
    uint8_t ndl;             /* deliveries seen by the thread */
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
    _Alignas(8) uint8_t os2[H10D_OS2_STATE];
    struct thread t[H10D_MAX_PROCS];
    /* The waits of os2 (real modules) and the glue of os2 for each process. */
    struct os2hijos hijos;
    struct os2sem sem;
    struct os2exec_hilo hl[H10D_MAX_PROCS][2];   /* threads 1 and 2 of the registry of os2exec */
    uint32_t foco[H10D_MAX_PROCS];               /* the focus counter of os2exec */
    uint32_t hmtx[H10D_MAX_PROCS];
    uint8_t ow[H10D_MAX_PROCS];                  /* the letter of the wait of thread 1 inside os2, or 0 */
    uint8_t child[H10D_MAX_PROCS];               /* 0 none, 1 it runs, 2 it ended */
    uint8_t term[H10D_MAX_PROCS];                /* the termination started (for the oracle) */
    uint8_t focus_pc[H10D_MAX_PROCS];
    uint8_t forder[H10D_MAX_PROCS], fseq;        /* the oracle: order of the focus */
    uint8_t arr[H10D_MAX_PROCS][H10D_SIGS], aseq; /* the test: order of arrival of each type */
    uint8_t mrel_left[H10D_MAX_PROCS], t2end_left[H10D_MAX_PROCS];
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

/* What thread 1 of each process got, for the directed tests only. It lives
 * outside W, so the walk neither hashes nor compares it. */
static struct {
    uint16_t intr, ok, drop;        /* replies INTERRUPTED, other replies, calls dropped */
    uint16_t dl[H10D_SIGS];         /* deliveries of each type */
} DR[H10D_MAX_PROCS];
static const struct h10d_os2_ops *OS2 = &h10d_core;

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
    N_OS2_WAIT_INTERRUPTED,
    N_OS2_WAIT_ANSWERED,
    N_EXEC_HELD,
    N_DELIVER_INTR,
    N_DELIVER_KILLPROC,
    N_TWO_TYPES,
    N_ORDER_INTR_FIRST,
    N_ORDER_KILL_FIRST,
    N_KILL_WHILE_INTR_HELD,
    N_RELEASE_ONE,
    N_FOCUS_LAST,
    N_FOCUS_PREVIOUS,
    N_FOCUS_ENDING_SESSION,
    N_DROPPED_AT_ENDING,
    N_REUSE_NO_PLACE,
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
    "espera de os2 interrumpida (DosWaitChild, mutex o DosWaitThread): 95",
    "espera de os2 respondida por su módulo",
    "señal elegible durante un DosExecPgm síncrono: llega al volver",
    "entrega de INTR",
    "entrega de KILLPROC",
    "dos tipos pendientes a la vez",
    "con los dos tipos elegibles se entregó INTR, que llegó antes",
    "con los dos tipos elegibles se entregó KILLPROC, que llegó antes",
    "KILLPROC entregada con INTR retenida",
    "reconocer o retornar un tipo deja retenido el otro",
    "foco: recibe el último que lo tomó, con otro poseedor vivo",
    "foco: el último poseedor termina y recibe el anterior",
    "sin poseedor que no termine: la sesión, sin los que terminan",
    "señal pendiente eliminada al empezar la terminación",
    "PID reutilizado sin lugar en el orden del foco",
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

static void to_os2_sig(uint8_t kind, uint8_t p, uint8_t sig)
{
    if (W.oin_n >= NIN)
        bad("interno: bandeja de os2 llena");
    memset(&W.oin[W.oin_n], 0, sizeof W.oin[0]);
    W.oin[W.oin_n].kind = kind;
    W.oin[W.oin_n].proc = p;
    W.oin[W.oin_n].sig = sig;
    W.oin_n++;
}

static void to_os2(uint8_t kind, uint8_t p)
{
    to_os2_sig(kind, p, 0);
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

/* The state of the core, by type. */
static int c_pending(unsigned p, unsigned s)
{
    return OS2->pending(W.os2, p, s);
}

static int c_eligible_t(unsigned p, unsigned s)
{
    return OS2->pending(W.os2, p, s) && !OS2->held(W.os2, p, s);
}

static int c_eligible(unsigned p)
{
    return c_eligible_t(p, H10D_INTR) || c_eligible_t(p, H10D_KILLPROC);
}

static int c_any_pending(unsigned p)
{
    return c_pending(p, H10D_INTR) || c_pending(p, H10D_KILLPROC);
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

/* Messages to os2 that its glue handles (the others go to the core). */
enum glue_kind {
    G_CALL = 32,     /* thread 1 asks for a wait inside os2: sig holds its letter */
    G_CHILD,         /* the child of proc ended */
    G_MREL,          /* thread 2 of proc releases the mutex */
    G_T2END,         /* thread 2 of proc ends */
    G_FOCUS,         /* thread 2 of proc calls DosSetSignalExceptionFocus: sig holds S or U */
    G_KILL,          /* proc must end: stop thread 1 for its exit routines (D-251) */
    G_END,           /* thread 1 of an ending proc finished its exit routines */
};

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
    if (intr)
        DR[who].intr++;
    else
        DR[who].ok++;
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
    if (c_any_pending(who) && units > 0)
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
    if (t->who < H10D_MAX_PROCS)
        DR[t->who].drop++;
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

/* --- The waits of os2: the real modules ------------------------------------------------- */

/* The glue asks os2 for one more effect (a reply, or a step of the termination). */
static void work_put(uint8_t kind, unsigned p, unsigned server, uint8_t reply)
{
    if (W.work_n >= NWORK)
        bad("interno: demasiados efectos de os2");
    memset(&W.work[W.work_n], 0, sizeof W.work[0]);
    W.work[W.work_n].kind = kind;
    W.work[W.work_n].proc = (uint8_t)p;
    W.work[W.work_n].server = (uint8_t)server;
    W.work[W.work_n].reply = reply;
    W.work_n++;
}

static void os2_handle(const struct h10d_in *m);

/* A token of a wait inside os2 (the bank of the personality). */
static uint64_t os2_defer(void *ctx)
{
    (void)ctx;
    return tok_new();
}

/* A module answered the wait with token f: the reply goes to thread 1 and the
 * core learns that the wait ended. */
static void os2_answered(uint64_t f)
{
    struct tok *t = tok_answer(f);
    struct h10d_in m;

    if (t->who >= H10D_MAX_PROCS)
        bad("interno: respuesta de os2 a un actor del mundo");
    note(N_OS2_WAIT_ANSWERED);
    W.ow[t->who] = 0;
    work_put(H10D_REPLY, t->who, 0, H10D_OK);
    memset(&m, 0, sizeof m);
    m.kind = H10D_IN_WAIT_END;
    m.proc = t->who;
    os2_handle(&m);
}

/* lib/os2sem: no deadline is used, so the clock and the alarm do nothing. */
static void sem_reply(void *ctx, uint64_t f, uint32_t rc)
{
    (void)ctx;
    if (rc != 0)
        bad("interno: os2sem respondió %u", rc);
    os2_answered(f);
}

static bool sem_now(void *ctx, uint64_t *now)
{
    (void)ctx;
    *now = 0;
    return true;
}

static bool sem_arm(void *ctx, uint64_t when)
{
    (void)ctx;
    (void)when;
    return true;
}

static const struct os2sem_ops SEMOPS = { 0, os2_defer, sem_reply, sem_now, sem_arm, cb_drop };
static const struct os2hijos_diferir HDEF = { os2_defer, 0 };
static const struct os2exec_diferir XDEF = { os2_defer, 0 };

static struct os2sem_quien who_of(unsigned p, uint32_t tid)
{
    struct os2sem_quien q = { pidx(p), tid, tid == TID ? W.t[p].gen : 1u };

    return q;
}

static os_procid_t child_of(unsigned p)
{
    return os_procid_make(10u + p, 1);
}

/*
 * lib/os2exec: DosWaitThread and the focus counter use only the registry of
 * threads and the counter of the process. The test keeps those (threads 1
 * and 2) in the state, and copies them into a process of os2exec around each
 * call; the rest of the process is zero and is never touched.
 */
static struct os2exec XS;
static struct os2exec_proc PX;

static void x_warn(void *ctx, const char *text, uint32_t value)
{
    (void)ctx;
    bad("interno: os2exec avisa «%s» %u", text, value);
}

static struct os2exec_ops XOPS;

static struct os2exec_proc *px_in(unsigned p)
{
    unsigned i;

    XOPS.aviso = x_warn;
    XS.ops = &XOPS;
    PX.x = &XS;
    PX.proc = procid(p);
    PX.hilos[0] = W.hl[p][0];
    PX.hilos[1] = W.hl[p][1];
    for (i = 2; i < OS2EXEC_MAX_HILOS; i++)
        if (PX.hilos[i].estado != OS2EXEC_HILO_LIBRE)
            bad("interno: os2exec tocó otro hilo");
    PX.foco_senales = W.foco[p];
    return &PX;
}

static void px_out(unsigned p)
{
    W.hl[p][0] = PX.hilos[0];
    W.hl[p][1] = PX.hilos[1];
    W.foco[p] = PX.foco_senales;
}

static void threads_init(unsigned p)
{
    memset(W.hl[p], 0, sizeof W.hl[p]);
    W.hl[p][0].tcb = 1;
    W.hl[p][0].tid = 1;
    W.hl[p][0].estado = OS2EXEC_HILO_VIVO;
    W.hl[p][1].tcb = 2;
    W.hl[p][1].tid = 2;
    W.hl[p][1].estado = OS2EXEC_HILO_VIVO;
    W.foco[p] = 0;
}

/* The modules of the process in slot p, when its slot starts; a reused slot
 * runs only requests to the servers, so it gets no child and no mutex. */
static void modules_start(unsigned p, int reused)
{
    const char *sc[2];
    unsigned i;
    const char *c;

    threads_init(p);
    W.child[p] = 0;
    W.ow[p] = 0;
    W.hmtx[p] = 0;
    if (os2hijos_alta(&W.hijos, 0, os_procid_v(procid(p)), pidx(p), OS2HIJOS_SIN_MODO) != 0)
        bad("interno: os2hijos_alta");
    sc[0] = C->main[p] && !reused ? C->main[p] : "";
    sc[1] = C->handler && !reused ? C->handler : "";
    for (i = 0; i < 2; i++)
        for (c = sc[i]; *c; c++) {
            if (*c == 'W' && W.child[p] == 0) {
                if (os2hijos_alta(&W.hijos, os_procid_v(procid(p)), os_procid_v(child_of(p)), 10u + p, OS2HIJOS_EXEC_ASYNCRESULT) != 0)
                    bad("interno: os2hijos_alta del hijo");
                W.child[p] = 1;
            }
            if (*c == 'M' && W.hmtx[p] == 0 &&
                os2sem_crear(&W.sem, p, os_procid_v(procid(p)), who_of(p, 2), 0, 0, 1, 0, &W.hmtx[p]) != 0)
                bad("interno: os2sem_crear");
        }
}

/* Thread 1 of p asked os2 for a wait (letter op). */
static void os2_call(unsigned p, uint8_t op)
{
    struct os2hijos_respuesta r;
    struct os2exec_error e;
    struct h10d_in m;
    uint32_t rc;
    uint8_t wait = H10D_WAIT_INTERRUPTIBLE;

    W.cur_who = (uint8_t)p;
    W.cur_server = SRV_OS2;
    W.cur_op = op;
    switch (op) {
    case 'W':
        rc = os2hijos_esperar(&W.hijos, os_procid_v(procid(p)), OS2HIJOS_DCWA_PROCESS, OS2HIJOS_DCWW_WAIT, 10u + p, &HDEF, &r);
        if (rc != OS2HIJOS_DIFERIDA) {
            work_put(H10D_REPLY, p, 0, H10D_OK);   /* the result of an ended child, or 128 */
            return;
        }
        break;
    case 'X':
        if (W.child[p] != 0)
            bad("interno: X con un hijo");
        if (os2hijos_alta(&W.hijos, os_procid_v(procid(p)), os_procid_v(child_of(p)), 10u + p, OS2HIJOS_EXEC_SYNC) != 0)
            bad("interno: os2hijos_alta de X");
        os2hijos_ficha_sync(&W.hijos, os_procid_v(child_of(p)), tok_new());
        W.child[p] = 1;
        wait = H10D_WAIT_EXEC;
        break;
    case 'M':
        rc = os2sem_pedir(&W.sem, p, os_procid_v(procid(p)), who_of(p, TID), W.hmtx[p], OS2SEM_PLAZO_INDEFINIDO, &SEMOPS);
        if (rc != OS2SEM_DIFERIDA) {
            if (rc != 0)
                bad("interno: os2sem_pedir dio %u", rc);
            work_put(H10D_REPLY, p, 0, H10D_OK);
            return;
        }
        break;
    case 'J':
        rc = os2exec_esperar_hilo(&XS, px_in(p), 1, 2, OS2EXEC_DCWW_WAIT, &XDEF, &e);
        px_out(p);
        if (rc != OS2EXEC_ESPERA_DIFERIDA) {
            if (rc != ERROR_INVALID_THREADID)
                bad("interno: os2exec_esperar_hilo dio %u", rc);
            work_put(H10D_REPLY, p, 0, H10D_OK);   /* thread 2 already ended: 309 */
            return;
        }
        break;
    default:
        bad("interno: llamada %c a os2", op);
    }
    W.ow[p] = op;
    memset(&m, 0, sizeof m);
    m.kind = H10D_IN_WAIT;
    m.proc = (uint8_t)p;
    m.wait = wait;
    os2_handle(&m);
}

/* The core cancels the wait of thread 1 of p inside os2: out of its module, then 95. */
static void os2_cancel(unsigned p)
{
    struct thread *th = &W.t[p];
    uint64_t f = 0;
    int ok = 0;

    switch (W.ow[p]) {
    case 'W':
        f = th->tok;
        ok = os2hijos_interrupt(&W.hijos, f);
        break;
    case 'M':
        ok = os2sem_interrupt(&W.sem, p, os_procid_v(procid(p)), who_of(p, TID), &SEMOPS, &f);
        break;
    case 'J':
        ok = os2exec_interrupt_wait_thread(px_in(p), 1, &f);
        px_out(p);
        break;
    case 'X':
        bad("I6: un DosExecPgm síncrono fue interrumpido (D-346, 3)");
    default:
        bad("interno: el núcleo cancela una espera que no existe");
    }
    if (!ok || f == 0 || f != th->tok)
        bad("interno: el módulo no tenía la espera del hilo 1 (%c)", W.ow[p]);
    tok_answer(f);
    W.ow[p] = 0;
    note(N_OS2_WAIT_INTERRUPTED);
}

/* The world, through os2: the child of p ends, thread 2 releases the mutex or ends. */
static void os2_child_end(unsigned p)
{
    struct os2hijos_respuesta r[OS2HIJOS_ESPERAS + 1];
    uint32_t n, i;

    W.child[p] = 2;
    n = os2hijos_fin(&W.hijos, os_procid_v(child_of(p)), 0, 0, r);
    for (i = 0; i < n; i++)
        os2_answered(r[i].ficha);
}

static void os2_mutex_release(unsigned p)
{
    if (os2sem_liberar(&W.sem, p, os_procid_v(procid(p)), who_of(p, 2), W.hmtx[p], &SEMOPS) != 0)
        bad("interno: os2sem_liberar");
}

static void os2_thread2_end(unsigned p)
{
    struct os2exec_respuesta r[OS2EXEC_MAX_HILOS];
    uint32_t n, i;

    n = os2exec_hilo_termino(px_in(p), 2, r);
    PX.hilos[1].estado = OS2EXEC_HILO_LIBRE;
    px_out(p);
    for (i = 0; i < n; i++)
        os2_answered(r[i].ficha);
}

/* Thread 2 of p calls DosSetSignalExceptionFocus with the next letter of its script. */
static void os2_focus(unsigned p, uint8_t letter)
{
    struct h10d_in m;
    uint32_t times, flag = letter == 'S' ? 1u : 0u, rc;

    rc = os2exec_foco_senales(px_in(p), flag, &times);
    px_out(p);
    memset(&m, 0, sizeof m);
    m.kind = H10D_IN_FOCUS;
    m.proc = (uint8_t)p;
    m.count = (uint8_t)W.foco[p];
    m.set = flag == 1u && rc == 0;
    if (m.set)
        W.forder[p] = ++W.fseq;
    os2_handle(&m);
}

/* The waits of thread 1 of p leave the modules unanswered: its thread is stopped (phase 1). */
static void os2_drop_waits(unsigned p)
{
    uint64_t f[OS2HIJOS_ESPERAS + 1 + OS2EXEC_MAX_HILOS];
    uint32_t n, i;

    n = os2hijos_fichas_de(&W.hijos, os_procid_v(procid(p)), f);
    for (i = 0; i < n; i++)
        cb_drop(0, f[i]);
    os2sem_terminando(&W.sem, p, os_procid_v(procid(p)), who_of(p, TID), &SEMOPS);
    n = os2exec_fichas_proceso(px_in(p), f);
    px_out(p);
    for (i = 0; i < n; i++)
        cb_drop(0, f[i]);
    W.ow[p] = 0;
}

/* The end of the process of p in the modules, before its slot is reused. */
static void os2_modules_end(unsigned p)
{
    struct os2hijos_respuesta r[OS2HIJOS_ESPERAS + 1];

    if (os2hijos_fin(&W.hijos, os_procid_v(procid(p)), 0, 0, r) != 0)
        bad("interno: el fin de un proceso respondió esperas");
    os2sem_proceso_fin(&W.sem, p, os_procid_v(procid(p)), &SEMOPS);
}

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
        case 'X':
        case 'M':
        case 'J':
            th->tw = op;
            to_os2_sig(G_CALL, (uint8_t)p, op);
            break;
        case 'A': {
            /* The acknowledgement of the innermost handler, of its type. */
            unsigned i = th->nfr;

            while (i > 0 && !th->fr[i - 1].h)
                i--;
            if (i == 0)
                bad("interno: A fuera de un manejador");
            th->fr[i - 1].acked = 1;
            th->tw = 'A';
            to_os2_sig(H10D_IN_ACK, (uint8_t)p, th->fr[i - 1].sig);
            break;
        }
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
        to_os2_sig(H10D_IN_RETURN, (uint8_t)p, f->sig);
    } else {
        th->nfr = 0;
        th->finished = 1;
        if (f->s == 2)
            to_os2(G_END, (uint8_t)p);
    }
}

/* A reply of os2 to thread 1 of p (sig: the type of a delivery). */
static void os2_reply(unsigned p, uint8_t r, uint8_t sig)
{
    struct thread *th = &W.t[p];

    if (th->stopped) {
        note(N_REPLY_TO_STOPPED);
        return;
    }
    switch (th->tw) {
    case 'T':
        /* The clear came before the reply; a new mark only with another
         * eligible signal (the precision of 23 December 2026 on two types). */
        if (!c_eligible(p))
            check_no_mark(p, "a la entrega (signal_take)");
        if (r == H10D_DELIVER) {
            unsigned i;

            for (i = 0; i < th->nfr; i++)
                if (th->fr[i].h && th->fr[i].sig == sig && !th->fr[i].acked)
                    bad("regla 4: se entrega %s mientras corre un manejador de ese tipo sin reconocerla",
                        sig == H10D_INTR ? "INTR" : "KILLPROC");
            if (in_handler(th))
                note(N_NESTED);
            else if (th->returned)
                note(N_NEW_AFTER_RETURN);
            note(sig == H10D_INTR ? N_DELIVER_INTR : N_DELIVER_KILLPROC);
            if (sig == H10D_KILLPROC && OS2->held(W.os2, p, H10D_INTR))
                note(N_KILL_WHILE_INTR_HELD);
            if (th->nfr >= NFR)
                bad("interno: demasiados manejadores anidados");
            th->fr[th->nfr].s = 1;
            th->fr[th->nfr].pc = 0;
            th->fr[th->nfr].h = 1;
            th->fr[th->nfr].sig = sig;
            th->fr[th->nfr].acked = 0;
            th->nfr++;
            th->ndl++;
            DR[p].dl[sig]++;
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
    case 'M':
    case 'J':
        if (r == H10D_INTERRUPTED) {
            if (th->tw == 'X')
                bad("I6: un DosExecPgm síncrono fue interrumpido (D-346, 3)");
            th->early = 1;
            if (th->req_h)
                note(N_HANDLER_INTERRUPTED);
        } else if (r != H10D_OK) {
            bad("interno: respuesta %d a una espera de os2", r);
        } else if (th->tw == 'X' && th->notif) {
            note(N_EXEC_HELD);
        }
        break;
    default:
        bad("I1: os2 responde al hilo 1, que no espera su respuesta (respuesta doble)");
    }
    th->tw = 0;
    th->tok = 0;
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
                                   k == G_CALL)) {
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

/* The core takes m; its effects go to the work of os2, in order. */
static void os2_handle(const struct h10d_in *m)
{
    struct h10d_effect e[H10D_MAX_EFFECTS + 8];
    unsigned n, i;

    n = OS2->handle(W.os2, m, e);
    if (n > H10D_MAX_EFFECTS || W.work_n + n > NWORK)
        bad("interno: demasiados efectos de os2");
    for (i = 0; i < n; i++)
        W.work[W.work_n++] = e[i];
}

/* A candidate of the oracle: live, and its termination has not started. */
static int candidate(unsigned i)
{
    return W.t[i].live && !W.term[i];
}

/*
 * A key, and the oracle of rules 2 and 3 (with the precision of 23 December
 * 2026 on a process that is ending): the target is the candidate with a
 * counter above 0 that set the focus last, with INTR; without one, every
 * candidate of the session of the key, with KILLPROC. No other process may
 * change or be touched, and every target must have its type pending.
 */
static void os2_break(const struct h10d_in *m)
{
    uint8_t pend[H10D_MAX_PROCS][H10D_SIGS], held[H10D_MAX_PROCS][H10D_SIGS], target[H10D_MAX_PROCS];
    unsigned i, s, k, w0 = W.work_n, type;
    int best = -1, ended_holder = 0, other_holder = 0;

    for (i = 0; i < C->nprocs; i++) {
        if (candidate(i) && W.foco[i] > 0 && (best < 0 || W.forder[i] > W.forder[best]))
            best = (int)i;
        if (W.t[i].live && W.term[i] && W.foco[i] > 0)
            ended_holder = 1;
    }
    type = best >= 0 ? H10D_INTR : H10D_KILLPROC;
    for (i = 0; i < C->nprocs; i++) {
        target[i] = best >= 0 ? i == (unsigned)best : candidate(i) && C->session[i] == m->session;
        if (best >= 0 && i != (unsigned)best && candidate(i) && W.foco[i] > 0)
            other_holder = 1;
        for (s = 0; s < H10D_SIGS; s++) {
            pend[i][s] = (uint8_t)c_pending(i, s);
            held[i][s] = (uint8_t)OS2->held(W.os2, i, s);
        }
    }
    if (m->count > 0) {
        if (best >= 0 && other_holder)
            note(N_FOCUS_LAST);
        for (i = 0; best >= 0 && i < C->nprocs; i++)
            if (W.t[i].live && W.term[i] && W.foco[i] > 0 && W.forder[i] > W.forder[best])
                note(N_FOCUS_PREVIOUS);
        if (best < 0 && ended_holder)
            note(N_FOCUS_ENDING_SESSION);
        for (i = 0; i < C->nprocs; i++) {
            const struct thread *th = &W.t[i];

            if (!th->live)
                continue;
            if (!target[i]) {
                note(W.term[i] ? N_KEY_AFTER_KILL : N_OTHER_SESSION);
                continue;
            }
            if (c_eligible_t(i, type))
                note(N_MERGED);
            else if (c_pending(i, type))
                note(N_THIRD_MERGED);
            else if (in_handler(th))
                note(N_HELD);
        }
    }
    os2_handle(m);
    for (k = w0; k < W.work_n; k++)
        if (!target[W.work[k].proc] || m->count == 0)
            bad("reglas 2 y 3: os2 actúa sobre el proceso %u, que no es el destino de la tecla", W.work[k].proc);
    for (i = 0; i < C->nprocs; i++) {
        for (s = 0; s < H10D_SIGS; s++)
            if ((!target[i] || m->count == 0 || s != type) &&
                (pend[i][s] != c_pending(i, s) || held[i][s] != OS2->held(W.os2, i, s)))
                bad("reglas 2 y 3: la tecla cambia el estado del proceso %u, que no es su destino", i);
        if (!target[i] || m->count == 0)
            continue;
        if (!c_pending(i, type))
            bad("reglas 2 y 3: el destino %u no recibe %s", i, type == H10D_INTR ? "INTR" : "KILLPROC");
        if (!pend[i][type])
            W.arr[i][type] = ++W.aseq;
        if (c_pending(i, H10D_INTR) && c_pending(i, H10D_KILLPROC))
            note(N_TWO_TYPES);
    }
}

/* signal_take, with the check of the order of arrival of the two types. */
static void os2_take(const struct h10d_in *m)
{
    unsigned p = m->proc, k, w0 = W.work_n;
    int e[H10D_SIGS];

    e[H10D_INTR] = c_eligible_t(p, H10D_INTR);
    e[H10D_KILLPROC] = c_eligible_t(p, H10D_KILLPROC);
    os2_handle(m);
    for (k = w0; k < W.work_n; k++) {
        const struct h10d_effect *x = &W.work[k];
        unsigned d, o;

        if (x->kind != H10D_REPLY || x->reply != H10D_DELIVER)
            continue;
        d = x->sig;
        o = 1u - d;
        if (!e[d])
            bad("interno: se entrega un tipo que no era elegible");
        if (e[o]) {
            if (W.arr[p][d] > W.arr[p][o])
                bad("orden de llegada: con los dos tipos elegibles se entregó el que llegó después");
            note(d == H10D_INTR ? N_ORDER_INTR_FIRST : N_ORDER_KILL_FIRST);
        }
    }
}

/* An acknowledgement or a return: only its type is released. */
static void os2_release(const struct h10d_in *m)
{
    unsigned o = 1u - m->sig;
    int other = OS2->held(W.os2, m->proc, o);

    os2_handle(m);
    if (OS2->held(W.os2, m->proc, o) != other)
        bad("reconocer o retornar un tipo cambia la retención del otro");
    if (other)
        note(N_RELEASE_ONE);
}

/* A message taken by os2: the glue or the core. */
static void os2_message(const struct h10d_in *m)
{
    unsigned p = m->proc, s;
    struct h10d_in c;

    switch (m->kind) {
    case H10D_IN_BREAK:
        os2_break(m);
        break;
    case H10D_IN_TAKE:
        os2_take(m);
        break;
    case H10D_IN_ACK:
    case H10D_IN_RETURN:
        os2_release(m);
        break;
    case G_CALL:
        os2_call(p, m->sig);
        break;
    case G_CHILD:
        os2_child_end(p);
        break;
    case G_MREL:
        os2_mutex_release(p);
        break;
    case G_T2END:
        os2_thread2_end(p);
        break;
    case G_FOCUS:
        os2_focus(p, m->sig);
        break;
    case G_KILL: {
        unsigned i;

        if (!W.t[p].live || W.term[p])
            break;
        W.term[p] = 1;
        /* Thread 2 is stopped too: its request on its way to os2 leaves the queue. */
        for (i = 0; i < W.oin_n;) {
            uint8_t k = W.oin[i].kind;

            if (W.oin[i].proc == p && (k == G_MREL || k == G_T2END || k == G_FOCUS)) {
                memmove(&W.oin[i], &W.oin[i + 1], (W.oin_n - i - 1) * sizeof W.oin[0]);
                W.oin_n--;
            } else {
                i++;
            }
        }
        if (c_any_pending(p))
            note(N_DROPPED_AT_ENDING);
        memset(&c, 0, sizeof c);
        c.kind = H10D_IN_ENDING;
        c.proc = (uint8_t)p;
        s = W.work_n;
        os2_handle(&c);
        if (W.work_n != s)
            bad("regla 2: el principio de la terminación reasigna una señal");
        /* The termination of os2, as it is (D-251, 5): stop, drain, restart. */
        work_put(H10D_STOP, p, 0, 0);
        for (s = 0; s < H10D_SERVERS; s++)
            work_put(H10D_DRAIN, p, s, 0);
        work_put(H10D_RESTART, p, 0, 0);
        break;
    }
    case G_END:
        memset(&c, 0, sizeof c);
        c.kind = H10D_IN_END;
        c.proc = (uint8_t)p;
        os2_handle(&c);
        os2_modules_end(p);
        for (s = 0; s < H10D_SERVERS; s++)
            work_put(H10D_EXIT, p, s, 0);
        work_put(H10D_REUSE, p, 0, 0);
        break;
    default:
        bad("interno: mensaje %d a os2", m->kind);
    }
}

static void os2_work(void)
{
    struct h10d_effect e = W.work[0];
    unsigned p = e.proc;
    struct thread *th = &W.t[p];

    memmove(&W.work[0], &W.work[1], (W.work_n - 1u) * sizeof W.work[0]);
    W.work_n--;
    switch (e.kind) {
    case H10D_RAISE:
    case H10D_CLEAR:
    case H10D_DRAIN:
    case H10D_EXIT: {
        /* A synchronous call of os2: one step, sent and served (reduction 1
         * of the walk, above). */
        static const uint8_t K[] = { 0, 0, M_RAISE, M_CLEAR, 0, 0, M_DRAIN, M_EXIT };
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
        os2_reply(p, e.reply, e.sig);
        break;
    case H10D_CANCEL_WAIT:
        os2_cancel(p);
        os2_reply(p, H10D_INTERRUPTED, 0);
        break;
    case H10D_STOP:
        stop_thread(p);
        os2_drop_waits(p);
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
        struct h10d_in c;

        for (s = 0; s < H10D_SERVERS; s++)
            for (t = 0; t < MAXT; t++)
                if (marks_test(&W.mk[s], pidx(p), t))
                    bad("I4: una marca sobrevive al proceso (servidor %s)", SERVER_NAME[s]);
        if (C->gone) {
            /* The slot stays empty: no new process, so no START. */
            memset(th, 0, sizeof *th);
            W.term[p] = 0;
            break;
        }
        note(N_REUSE);
        if (W.forder[p] != 0)
            note(N_REUSE_NO_PLACE);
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
        W.term[p] = 0;
        W.forder[p] = 0;
        W.focus_pc[p] = (uint8_t)strlen(C->focus_ops[p] ? C->focus_ops[p] : "");   /* the new process sets no focus */
        W.arr[p][0] = W.arr[p][1] = 0;
        W.mrel_left[p] = W.t2end_left[p] = W.childs_left[p] = 0;
        modules_start(p, 1);
        memset(&c, 0, sizeof c);
        c.kind = H10D_IN_START;
        c.proc = (uint8_t)p;
        c.session = C->session[p];
        os2_handle(&c);
        break;
    }
    default:
        bad("interno: efecto %d", e.kind);
    }
}

/* --- Steps ------------------------------------------------------------------------------- */

enum act_kind {
    A_KEY = 1, A_LINE, A_KEYDATA, A_PDATA, A_PSPACE, A_TICK, A_CHILD, A_KILL, A_THREAD, A_SERVER, A_OS2_WORK,
    A_OS2_MSG, A_OS2_BREAK, A_MREL, A_T2END, A_FOCUS,
};

/* An effect that is a call of os2 to a server. */
static int server_call(uint8_t kind)
{
    return kind == H10D_RAISE || kind == H10D_CLEAR || kind == H10D_DRAIN || kind == H10D_EXIT;
}

/* Thread 2 of p can still act: alive, and its process is not ending. */
static int thread2(unsigned p)
{
    return W.t[p].live && !W.term[p] && W.hl[p][1].estado != OS2EXEC_HILO_LIBRE;
}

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

        if (W.childs_left[p] && W.child[p] == 1)
            ADD(A_CHILD, p, 0);
        if (W.kill_left[p] && th->live && !W.term[p])
            ADD(A_KILL, p, 0);
        if (W.mrel_left[p] && thread2(p))
            ADD(A_MREL, p, 0);
        if (W.t2end_left[p] && thread2(p))
            ADD(A_T2END, p, 0);
        if (C->focus_ops[p] && W.focus_pc[p] < strlen(C->focus_ops[p]) && thread2(p))
            ADD(A_FOCUS, p, 0);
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
        if (server_call(e->kind) && !uses(e->proc, e->server)) {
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
    static const char *const WORK[] = { "", "notify", "raise", "clear", "cancel", "reply", "drain", "exit",
                                        "stop", "restart", "reuse" };
    static const char *const IN[] = { "", "break", "take", "ack", "return", "wait", "wait_end", "focus",
                                      "ending", "end", "start" };
    static const char *const GLUE[] = { "call", "child", "mutex_release", "thread2_end", "focus", "kill", "end" };
    uint8_t k;

    switch (a->kind) {
    case A_KEY: snprintf(b, n, "tecla"); break;
    case A_LINE: snprintf(b, n, "línea"); break;
    case A_KEYDATA: snprintf(b, n, "carácter"); break;
    case A_PDATA: snprintf(b, n, "byte-al-tubo"); break;
    case A_PSPACE: snprintf(b, n, "espacio-en-tubo"); break;
    case A_TICK: snprintf(b, n, "vence-plazo"); break;
    case A_CHILD: snprintf(b, n, "hijo-termina(%u)", a->a); break;
    case A_MREL: snprintf(b, n, "hilo2-libera-mutex(%u)", a->a); break;
    case A_T2END: snprintf(b, n, "hilo2-termina(%u)", a->a); break;
    case A_FOCUS: snprintf(b, n, "hilo2-foco-%c(%u)", C->focus_ops[a->a][W.focus_pc[a->a]], a->a); break;
    case A_KILL: snprintf(b, n, "fin-proceso(%u)", a->a); break;
    case A_THREAD: snprintf(b, n, "hilo(%u)", a->a); break;
    case A_SERVER:
        snprintf(b, n, "%s:%c(%u)", SERVER_NAME[a->a], W.in[a->a][a->b].k, W.in[a->a][a->b].p);
        break;
    case A_OS2_WORK:
        snprintf(b, n, "os2:%s(%u%s%s)", W.work[0].kind < 11 ? WORK[W.work[0].kind] : "?", W.work[0].proc,
                 server_call(W.work[0].kind) ? "," : "",
                 server_call(W.work[0].kind) ? SERVER_NAME[W.work[0].server] : "");
        break;
    case A_OS2_MSG:
        k = W.oin[a->a].kind;
        if (k == G_CALL)
            snprintf(b, n, "os2<-%c(%u)", W.oin[a->a].sig, W.oin[a->a].proc);
        else
            snprintf(b, n, "os2<-%s(%u)", k < 11 ? IN[k] : k >= G_CALL && k <= G_END ? GLUE[k - G_CALL] : "?",
                     W.oin[a->a].proc);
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
        W.child[a->a] = 3;   /* ending: the message is on its way to os2 */
        to_os2(G_CHILD, a->a);
        break;
    case A_KILL:
        W.kill_left[a->a] = 0;
        to_os2(G_KILL, a->a);
        break;
    case A_MREL:
        W.mrel_left[a->a]--;
        to_os2(G_MREL, a->a);
        break;
    case A_T2END:
        W.t2end_left[a->a]--;
        to_os2(G_T2END, a->a);
        break;
    case A_FOCUS:
        to_os2_sig(G_FOCUS, a->a, (uint8_t)C->focus_ops[a->a][W.focus_pc[a->a]++]);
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
        os2_message(&m);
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
        os2_message(&m);
        break;
    }
    }
    /* I5, the filter by session and I3, after every step. */
    for (i = 0; i < C->nprocs; i++) {
        const struct thread *th = &W.t[i];

        if (OS2->deliveries(W.os2, i) > W.keys_sent)
            bad("I5: el proceso %u recibió %u entregas con %u teclas", i, OS2->deliveries(W.os2, i), W.keys_sent);
        if (C->forbidden == i + 1u && (c_any_pending(i) || OS2->deliveries(W.os2, i) > 0 || th->early || th->notif))
            bad("filtro: el proceso %u, de otra sesión o sin el foco, recibió una señal", i);
        /* I3: with no effect of os2 left, every eligible signal has a
         * notification pending or a signal_take in course. */
        if (W.work_n == 0 && th->live && !th->stopped && c_eligible(i) && !th->notif && th->tw != 'T')
            bad("I3: el proceso %u tiene una señal elegible sin aviso ni signal_take en curso", i);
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
        if (th->tw != 0 && !th->stopped && c_eligible(p))
            bad("I3: el hilo 1 del proceso %u queda bloqueado con una señal elegible", p);
        for (s = 0; s < H10D_SERVERS; s++)
            if (marked(s, p) && !c_eligible(p))
                bad("I4: una marca sin señal elegible (servidor %s, proceso %u)", SERVER_NAME[s], p);
        if (W.term[p] && (c_any_pending(p) || OS2->held(W.os2, p, H10D_INTR) || OS2->held(W.os2, p, H10D_KILLPROC)))
            bad("I4: un proceso que termina conserva una señal");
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
        W.mrel_left[p] = C->mrel[p];
        W.t2end_left[p] = C->t2end[p];
    }
    memset(&setup, 0, sizeof setup);
    setup.nprocs = C->nprocs;
    for (p = 0; p < C->nprocs; p++)
        setup.session[p] = C->session[p];
    OS2->reset(W.os2, &setup);
    os2hijos_init(&W.hijos);
    os2sem_init(&W.sem);
    for (p = 0; p < C->nprocs; p++)
        modules_start(p, 0);
    /* A SIG_SETFOCUS done before the walk. */
    if (C->focus != H10D_NO_FOCUS) {
        os2_focus(C->focus, 'S');
        if (W.work_n != 0)
            bad("interno: el foco pide efectos");
    }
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

static struct sweep sweeps[6];
static unsigned nsweeps;
static int no_limit;   /* --sin-limite: the single-server sweep at the sizes of the model */

static void build_sweeps(void)
{
    static const char OPS[] = "CKPQS";
    static const char *const WMAIN[] = { "W", "X", "WC", "XC", "CW", "M", "MC", "CM", "J", "JC", "CJ" };
    static const char *const WHAND[] = { "", "C", "A", "CA" };
    static const char *const TMAIN[] = { "CPS", "SPC" };
    static const char *const THAND[] = { "", "A", "S" };
    unsigned o, m, h, k, kill, d, i, absent;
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

    /* 2. Waits inside os2, with their real modules. With absent = 1 the
     * event of the wait never comes (the child does not end, the mutex is
     * not released, thread 2 does not end): only a signal can end the wait
     * (closing of part 1 of d2, item 1). X keeps its child: those scripts
     * would be the same ones, so they are not repeated. */
    sweeps[nsweeps].name = "esperas de os2 (W, X, M, J), módulos reales";
    sweeps[nsweeps].first = nconfs;
    for (absent = 0; absent <= 1; absent++)
    for (m = 0; m < sizeof WMAIN / sizeof WMAIN[0]; m++)
        for (h = 0; h < 4; h++)
            for (k = 1; k <= 3; k++)
                for (kill = 0; kill <= 1; kill++)
                    for (d = 0; d <= 1; d++) {
                        struct config *c;

                        if (k + d + kill > 3)
                            continue;   /* limit of the walk */
                        if (absent && !strpbrk(WMAIN[m], "WMJ"))
                            continue;   /* X and XC: the same scripts */
                        c = new_conf(absent ? "esperas de os2 sin evento" : "esperas de os2");

                        c->main[0] = WMAIN[m];
                        c->handler = WHAND[h];
                        c->exitp = "C";
                        c->nkeys = (uint8_t)k;
                        c->kill[0] = (uint8_t)kill;
                        c->lines = (uint8_t)d;
                        c->childs[0] = strchr(WMAIN[m], 'X') != 0 || (!absent && strchr(WMAIN[m], 'W'));
                        c->mrel[0] = !absent && strchr(WMAIN[m], 'M') != 0;
                        c->t2end[0] = !absent && strchr(WMAIN[m], 'J') != 0;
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

    /* 5. Two types: thread 2 sets or releases the focus between the keys. */
    sweeps[nsweeps].name = "dos tipos (foco desde el hilo 2)";
    sweeps[nsweeps].first = nconfs;
    {
        static const char *const M5[] = { "C", "CC", "XC" };
        static const char *const H5[] = { "", "A", "C", "AC" };
        static const struct { uint8_t focus; const char *ops; } F5[] = {
            { 0, "U" }, { H10D_NO_FOCUS, "S" }, { 0, "US" },
        };
        unsigned f;

        for (m = 0; m < 3; m++)
            for (h = 0; h < 4; h++)
                for (f = 0; f < 3; f++)
                    for (k = 2; k <= 3; k++)
                        for (d = 0; d <= 1; d++) {
                            struct config *c;

                            if (k + d > 3 || (m == 2 && k + d > 2))
                                continue;   /* limit of the walk */
                            c = new_conf("dos tipos");
                            c->main[0] = M5[m];
                            c->handler = H5[h];
                            c->exitp = "";
                            c->focus = F5[f].focus;
                            c->focus_ops[0] = F5[f].ops;
                            c->nkeys = (uint8_t)k;
                            c->lines = (uint8_t)d;
                            c->childs[0] = m == 2;
                        }
    }
    sweeps[nsweeps].n = nconfs - sweeps[nsweeps].first;
    nsweeps++;

    /* 6. The focus and the termination: two processes with the focus, one or both end. */
    sweeps[nsweeps].name = "foco y terminación (dos procesos)";
    sweeps[nsweeps].first = nconfs;
    for (h = 0; h < 2; h++)
        for (k = 1; k <= 2; k++)
            for (kill = 1; kill <= 3; kill++) {
                struct config *c;

                if (kill == 3 && k == 2)
                    continue;   /* limit of the walk: with both ends, one key */
                c = new_conf("foco y terminación");

                c->nprocs = 2;
                c->main[0] = "C";
                c->main[1] = "";   /* it only holds the focus: limit of the walk */
                c->handler = h ? "A" : "";
                c->exitp = "";
                c->focus = 0;
                c->focus_ops[1] = "S";
                c->kill[0] = (uint8_t)((kill & 1u) != 0);
                c->kill[1] = (uint8_t)((kill & 2u) != 0);
                c->nkeys = (uint8_t)k;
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

static struct named named[48];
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

    /* The waits inside os2, one by one, with their real modules. */
    n = new_named("espera de os2: DosWaitChild interrumpida o respondida (W, 1 tecla, el hijo termina)");
    n->c.main[0] = "W";
    n->c.focus = 0;
    n->c.nkeys = 1;
    n->c.childs[0] = 1;
    n->must[0] = N_OS2_WAIT_INTERRUPTED;
    n->must[1] = N_OS2_WAIT_ANSWERED;
    n = new_named("espera de os2: DosRequestMutexSem interrumpida o respondida (M, 1 tecla, el hilo 2 libera)");
    n->c.main[0] = "M";
    n->c.focus = 0;
    n->c.nkeys = 1;
    n->c.mrel[0] = 1;
    n->must[0] = N_OS2_WAIT_INTERRUPTED;
    n->must[1] = N_OS2_WAIT_ANSWERED;
    n = new_named("espera de os2: DosWaitThread interrumpida o respondida (J, 1 tecla, el hilo 2 termina)");
    n->c.main[0] = "J";
    n->c.focus = 0;
    n->c.nkeys = 1;
    n->c.t2end[0] = 1;
    n->must[0] = N_OS2_WAIT_INTERRUPTED;
    n->must[1] = N_OS2_WAIT_ANSWERED;
    n = new_named("espera de os2: el manejador espera un mutex y otra señal la interrumpe (C, manejador M, 2 teclas)");
    n->c.main[0] = "C";
    n->c.handler = "M";
    n->c.focus = 0;
    n->c.focus_ops[0] = "U";
    n->c.nkeys = 2;
    n->c.lines = 1;
    n->c.mrel[0] = 1;
    n->must[0] = N_HANDLER_INTERRUPTED;
    n->must[1] = N_KILL_WHILE_INTR_HELD;

    /* Two types (precision of 23 December 2026 on rule 4). */
    n = new_named("tipos: INTR, INTR da una entrega (C, foco, 2 teclas)");
    n->c.main[0] = "C";
    n->c.focus = 0;
    n->c.nkeys = 2;
    n->c.lines = 1;
    n->must[0] = N_MERGED;
    n->must[1] = N_DELIVER_INTR;
    n->never[0] = N_DELIVER_KILLPROC;
    n = new_named("tipos: INTR y luego KILLPROC, las dos en ese orden (el hilo 2 suelta el foco entre las teclas)");
    n->c.main[0] = "C";
    n->c.focus = 0;
    n->c.focus_ops[0] = "U";
    n->c.nkeys = 2;
    n->c.lines = 1;
    n->must[0] = N_TWO_TYPES;
    n->must[1] = N_ORDER_INTR_FIRST;
    n->must[2] = N_DELIVER_KILLPROC;
    n = new_named("tipos: KILLPROC y luego INTR, las dos en ese orden (el hilo 2 toma el foco entre las teclas)");
    n->c.main[0] = "C";
    n->c.focus_ops[0] = "S";
    n->c.nkeys = 2;
    n->c.lines = 1;
    n->must[0] = N_TWO_TYPES;
    n->must[1] = N_ORDER_KILL_FIRST;
    n->must[2] = N_DELIVER_INTR;
    n = new_named("tipos: con INTR retenida, otra INTR espera y KILLPROC se entrega (C, manejador C, 3 teclas)");
    n->c.main[0] = "C";
    n->c.handler = "C";
    n->c.focus = 0;
    n->c.focus_ops[0] = "U";
    n->c.nkeys = 3;
    n->c.lines = 2;
    n->must[0] = N_HELD;
    n->must[1] = N_KILL_WHILE_INTR_HELD;
    n = new_named("tipos: INTR reconocida con su manejador activo, otra INTR se entrega (manejador AC, 2 teclas)");
    n->c.main[0] = "C";
    n->c.handler = "AC";
    n->c.focus = 0;
    n->c.nkeys = 2;
    n->c.lines = 2;
    n->must[0] = N_NESTED;
    n = new_named("tipos: reconocer o retornar un tipo no libera el otro (manejador C, foco suelto entre teclas)");
    n->c.main[0] = "C";
    n->c.handler = "C";
    n->c.focus = 0;
    n->c.focus_ops[0] = "U";
    n->c.nkeys = 2;
    n->c.lines = 2;
    n->must[0] = N_RELEASE_ONE;
    n = new_named("tipos: las dos pendientes durante un DosExecPgm síncrono llegan al volver (X)");
    n->c.main[0] = "X";
    n->c.focus = 0;
    n->c.focus_ops[0] = "U";
    n->c.nkeys = 2;
    n->c.childs[0] = 1;
    n->must[0] = N_TWO_TYPES;
    n->must[1] = N_EXEC_HELD;
    n = new_named("tipos: fin del proceso con las dos pendientes, sin señales ni marcas (C, 2 teclas, fin)");
    n->c.main[0] = "C";
    n->c.focus = 0;
    n->c.focus_ops[0] = "U";
    n->c.nkeys = 2;
    n->c.lines = 1;
    n->c.kill[0] = 1;
    n->must[0] = N_TWO_TYPES;
    n->must[1] = N_DROPPED_AT_ENDING;

    /* The focus and a process that is ending (precision of 23 December 2026 on rule 2). */
    n = new_named("foco: padre e hijo con foco, ambos activos, recibe el último que lo tomó");
    n->c.nprocs = 2;
    n->c.main[0] = "";
    n->c.main[1] = "";
    n->c.focus_ops[0] = "S";
    n->c.focus_ops[1] = "S";
    n->c.nkeys = 1;
    n->must[0] = N_FOCUS_LAST;
    n = new_named("foco: el hijo en sus rutinas de salida, y luego terminado, y recibe el padre");
    n->c.nprocs = 2;
    n->c.main[0] = "";
    n->c.main[1] = "";
    n->c.focus = 0;
    n->c.focus_ops[1] = "S";
    n->c.kill[1] = 1;
    n->c.nkeys = 2;
    n->must[0] = N_FOCUS_PREVIOUS;
    n->must[1] = N_KEY_AFTER_KILL;
    n = new_named("foco: los dos poseedores terminan, sin otro poseedor: la sesión, sin los que terminan");
    n->c.nprocs = 3;
    n->c.main[0] = "";
    n->c.main[1] = "";
    n->c.main[2] = "";
    n->c.focus = 0;
    n->c.focus_ops[1] = "S";
    n->c.kill[0] = 1;
    n->c.kill[1] = 1;
    n->c.nkeys = 1;
    n->must[0] = N_FOCUS_ENDING_SESSION;
    n = new_named("foco: la señal dada al hijo antes de que termine no se reasigna");
    n->c.nprocs = 2;
    n->c.main[0] = "";
    n->c.main[1] = "";
    n->c.focus = 0;
    n->c.focus_ops[1] = "S";
    n->c.kill[1] = 1;
    n->c.nkeys = 1;
    n->must[0] = N_DROPPED_AT_ENDING;
    n = new_named("foco: tres poseedores, terminan los dos últimos y recibe el primero");
    n->c.nprocs = 3;
    n->c.main[0] = "";
    n->c.main[1] = "";
    n->c.main[2] = "";
    n->c.focus = 0;
    n->c.focus_ops[1] = "S";
    n->c.focus_ops[2] = "S";
    n->c.kill[1] = 1;
    n->c.kill[2] = 1;
    n->c.nkeys = 1;
    n->must[0] = N_FOCUS_PREVIOUS;
    n = new_named("foco: el PID reutilizado no hereda el lugar en el orden del foco");
    n->c.nprocs = 2;
    n->c.main[0] = "";
    n->c.main[1] = "";
    n->c.exitp = "";
    n->c.reuse = "";
    n->c.focus = 0;
    n->c.kill[0] = 1;
    n->c.nkeys = 1;
    n->must[0] = N_REUSE_NO_PLACE;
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

/* --- Directed tests (closing of part 1 of d2, item 2) ---------------------------------------
 *
 * One fixed sequence each, outside the walk: the external events come at
 * chosen points, and between them the internal steps run in the order of
 * enabled() (threads, servers, then os2) until none is left. Unless a test
 * says otherwise, P0 and P1 hold the focus and P1 set it last. Each test
 * checks the target, the replies (one per call: I1 holds throughout), the
 * marks and the waits that remain, and ends with the final checks of the
 * walk.
 */

static int internal_act(uint8_t k)
{
    return k == A_THREAD || k == A_SERVER || k == A_OS2_WORK || k == A_OS2_MSG || k == A_OS2_BREAK;
}

/* Runs internal steps until none is left; threads = 0 leaves thread 1 of
 * every process where it is (os2 and the servers only). */
static void d_settle(int threads)
{
    struct act a[MAXACT];
    unsigned n, i, guard = 0;

    for (;;) {
        n = enabled(a);
        for (i = 0; i < n; i++)
            if (internal_act(a[i].kind) && (threads || a[i].kind != A_THREAD))
                break;
        if (i == n)
            return;
        apply(&a[i]);
        if (++guard > 100000u)
            bad("dirigida: la secuencia no se detiene");
    }
}

/* An external event now (KEY, LINE, PDATA, TICK, KILL, FOCUS). */
static void d_ext(uint8_t kind, unsigned p)
{
    struct act a;

    if ((kind == A_KEY && !W.keys_left) || (kind == A_LINE && !W.lines_left) ||
        (kind == A_PDATA && (!W.pdata_left || W.writer_busy)) || (kind == A_TICK && !W.ticks_left) ||
        (kind == A_KILL && (!W.kill_left[p] || !W.t[p].live || W.term[p])) ||
        (kind == A_FOCUS && (!C->focus_ops[p] || W.focus_pc[p] >= strlen(C->focus_ops[p]) || !thread2(p))))
        bad("dirigida: el evento %u del proceso %u no está disponible", kind, p);
    a.kind = kind;
    a.a = (uint8_t)p;
    a.b = 0;
    apply(&a);
}

/* os2 takes the message kind of process p from its queue now. */
static void d_os2_msg(uint8_t kind, unsigned p)
{
    struct act a;
    unsigned i;

    for (i = 0; i < W.oin_n; i++)
        if (W.oin[i].kind == kind && W.oin[i].proc == p)
            break;
    if (i == W.oin_n)
        bad("dirigida: no hay mensaje %u del proceso %u para os2", kind, p);
    a.kind = A_OS2_MSG;
    a.a = (uint8_t)i;
    a.b = 0;
    apply(&a);
}

static void d_expect(int ok, const char *what)
{
    if (!ok)
        bad("dirigida: %s", what);
}

/* What process p got: INTERRUPTED, other replies, drops, INTR and KILLPROC. */
static void d_got(unsigned p, unsigned intr, unsigned ok, unsigned drop, unsigned dintr, unsigned dkill)
{
    if (DR[p].intr != intr || DR[p].ok != ok || DR[p].drop != drop || DR[p].dl[H10D_INTR] != dintr ||
        DR[p].dl[H10D_KILLPROC] != dkill)
        bad("dirigida: P%u recibió interrumpidas=%u respuestas=%u descartadas=%u INTR=%u KILLPROC=%u; se "
            "esperaban %u %u %u %u %u",
            p, DR[p].intr, DR[p].ok, DR[p].drop, DR[p].dl[H10D_INTR], DR[p].dl[H10D_KILLPROC], intr, ok, drop,
            dintr, dkill);
}

static void d_no_marks(unsigned p)
{
    unsigned s;

    for (s = 0; s < H10D_SERVERS; s++)
        if (marked(s, p))
            bad("dirigida: P%u conserva una marca en %s", p, SERVER_NAME[s]);
}

/* Thread 1 of p waits in a call of op (0: waits for nothing). */
static void d_waits(unsigned p, uint8_t op)
{
    if (W.t[p].tw != op)
        bad("dirigida: el hilo 1 de P%u espera «%c» y se esperaba «%c»", p, W.t[p].tw ? W.t[p].tw : '-',
            op ? op : '-');
}

enum { DT_A, DT_B, DT_C, DT_D, DT_E, DT_F, DT_G };

/* The data event that completes a wait of op, and the counter it fills. */
static uint8_t data_event(char op)
{
    return op == 'C' ? A_LINE : op == 'P' ? A_PDATA : A_TICK;
}

/* Runs directed test t on server op ('C', 'P' or 'S'); 0 if it passes. */
static int directed(unsigned t, char op, const char *name)
{
    static struct config c;
    static char m0[2], m1[2];
    int fail = 0;

    memset(&c, 0, sizeof c);
    m0[0] = m1[0] = op;
    m0[1] = m1[1] = 0;
    c.name = name;
    c.nprocs = 2;
    c.main[0] = m0;
    c.main[1] = m1;
    c.handler = "";
    c.focus = 0;
    c.focus_ops[1] = "S";
    c.nkeys = 1;
    set_data(&c, op, 1);
    switch (t) {
    case DT_B:
        c.kill[1] = 1;
        c.exitp = "";
        break;
    case DT_C:
        c.kill[1] = 1;
        c.exitp = "";
        c.nkeys = 2;
        break;
    case DT_D:
        c.kill[1] = 1;
        c.exitp = "C";
        break;
    case DT_E:
        c.focus_ops[1] = "SU";
        c.nkeys = 2;
        break;
    case DT_F:
        c.nprocs = 3;
        c.main[0] = "";
        c.main[1] = "";
        c.main[2] = "P";
        c.kill[0] = c.kill[1] = 1;
        c.exitp = "";
        c.gone = 1;
        break;
    case DT_G:
        c.main[0] = "";
        c.kill[1] = 1;
        c.exitp = "";
        c.reuse = "C";
        break;
    }
    C = &c;
    memset(DR, 0, sizeof DR);
    if (setjmp(bad_jmp)) {
        printf("  FALLA %s\n        %s\n", name, bad_msg);
        return 1;
    }
    reset_world();
    d_ext(A_FOCUS, 1);   /* P1 sets the focus after P0 */
    d_settle(1);
    switch (t) {
    case DT_A:
        /* Both wait; the key goes to P1 only, and P0 gets the data. */
        d_waits(0, (uint8_t)op);
        d_waits(1, (uint8_t)op);
        d_ext(A_KEY, 0);
        d_settle(1);
        d_got(1, 1, 0, 0, 1, 0);
        d_got(0, 0, 0, 0, 0, 0);
        d_waits(0, (uint8_t)op);
        d_ext(data_event(op), 0);
        d_settle(1);
        d_got(0, 0, 1, 0, 0, 0);
        d_waits(0, 0);
        d_waits(1, 0);
        break;
    case DT_B:
        /* P1 starts to end with its call pending; then the key: P0. */
        d_ext(A_KILL, 1);
        d_os2_msg(G_KILL, 1);
        d_ext(A_KEY, 0);
        d_settle(1);
        d_got(1, 0, 0, 1, 0, 0);
        d_got(0, 1, 0, 0, 1, 0);
        d_expect(W.t[1].gen > 1, "P1 no terminó");
        d_waits(0, 0);
        break;
    case DT_C:
        /* The key reaches P1, which starts to end before signal_take: the
         * signal is not given again; the next key is P0's. */
        d_ext(A_KEY, 0);
        d_settle(0);
        d_expect(W.t[1].notif && c_eligible(1), "P1 no tiene la señal con su aviso");
        d_got(1, 1, 0, 0, 0, 0);
        d_ext(A_KILL, 1);
        d_settle(1);
        d_got(1, 1, 0, 0, 0, 0);
        d_got(0, 0, 0, 0, 0, 0);
        d_waits(0, (uint8_t)op);
        d_expect(!c_any_pending(0), "la señal de P1 pasó a P0");
        d_ext(A_KEY, 0);
        d_settle(1);
        d_got(0, 1, 0, 0, 1, 0);
        d_waits(0, 0);
        break;
    case DT_D:
        /* P1 waits for a line in its exit routines; the key goes to P0,
         * and the line to the read of P1. */
        d_ext(A_KILL, 1);
        d_settle(1);
        d_expect(W.t[1].live && W.term[1], "P1 no está en sus rutinas de salida");
        d_waits(1, 'C');
        d_ext(A_KEY, 0);
        d_settle(1);
        d_got(0, 1, 0, 0, 1, 0);
        d_got(1, 0, 0, 1, 0, 0);   /* its main call, dropped by the stop */
        d_waits(1, 'C');
        d_ext(A_LINE, 0);
        d_settle(1);
        d_got(1, 0, 1, 1, 0, 0);
        d_expect(W.t[1].gen > 1, "P1 no terminó tras sus rutinas de salida");
        break;
    case DT_E:
        /* P1 releases the focus between raise and signal_take: it still
         * gets that INTR; the next key is P0's. */
        d_ext(A_KEY, 0);
        d_settle(0);
        d_expect(W.t[1].notif, "P1 no recibió el aviso");
        d_ext(A_FOCUS, 1);
        d_settle(0);
        d_expect(W.foco[1] == 0, "P1 no soltó el foco");
        d_settle(1);
        d_got(1, 1, 0, 0, 1, 0);
        d_got(0, 0, 0, 0, 0, 0);
        d_ext(A_KEY, 0);
        d_settle(1);
        d_got(0, 1, 0, 0, 1, 0);
        d_got(1, 1, 0, 0, 1, 0);
        break;
    case DT_F:
        /* P0 and P1 end; P2, without the focus, in the session of the
         * key, waits in a pipe: KILLPROC, and its read is interrupted. */
        d_ext(A_KILL, 0);
        d_ext(A_KILL, 1);
        d_settle(1);
        d_expect(!W.t[0].live && !W.t[1].live, "P0 y P1 no terminaron");
        d_waits(2, 'P');
        d_ext(A_KEY, 0);
        d_settle(1);
        d_got(2, 1, 0, 0, 0, 1);
        d_waits(2, 0);
        break;
    case DT_G:
        /* P1 ends with its mark set; its PID is reused: the new process
         * inherits no mark and no focus, and its read ends with data. */
        d_ext(A_KEY, 0);
        d_settle(0);
        d_expect(marked(H10D_CONSOLE, 1) || marked(H10D_PIPES, 1) || marked(H10D_TIME, 1),
                 "P1 no tiene la marca puesta");
        d_ext(A_KILL, 1);
        d_settle(1);
        d_expect(W.t[1].live && W.t[1].nfr == 0 ? 0 : 1, "interno");
        d_no_marks(1);
        d_expect(W.foco[1] == 0 && W.forder[1] == 0, "el proceso nuevo hereda el foco");
        d_waits(1, (uint8_t)op);
        d_ext(data_event(op), 0);
        d_settle(1);
        d_got(1, 1, 1, 0, 0, 0);   /* the interrupted read of the old P1, then the data of the new one */
        d_waits(1, 0);
        break;
    }
    for (unsigned p = 0; p < c.nprocs; p++)
        d_no_marks(p);
    final_checks();
    printf("  %-4s %s\n", fail ? "FALLA" : "ok", name);
    return fail;
}

static int run_directed(void)
{
    static const struct {
        unsigned t;
        char op;
        const char *name;
    } T[] = {
        { DT_A, 'C', "a. dos lecturas de consola: solo la de P1 se interrumpe; P0 recibe la línea" },
        { DT_A, 'P', "a. dos lecturas de tubo: solo la de P1 se interrumpe; P0 recibe el byte" },
        { DT_A, 'S', "a. dos esperas de time: solo la de P1 se interrumpe; la de P0 vence" },
        { DT_B, 'C', "b. P1 termina con su lectura de consola pendiente: se descarta; P0 recibe INTR" },
        { DT_B, 'P', "b. P1 termina con su lectura de tubo pendiente: se descarta; P0 recibe INTR" },
        { DT_B, 'S', "b. P1 termina con su espera de time pendiente: se descarta; P0 recibe INTR" },
        { DT_C, 'C', "c. la tecla llega a P1, que termina antes de signal_take: no se reasigna" },
        { DT_D, 'C', "d. P1 en sus rutinas de salida espera una línea: la señal es de P0, la línea de P1" },
        { DT_E, 'C', "e. P1 suelta el foco entre raise y signal_take: recibe esa INTR; la siguiente es de P0" },
        { DT_F, 'P', "f. P0 y P1 terminan; P2 sin foco espera en un tubo: KILLPROC e INTERRUPTED" },
        { DT_G, 'C', "g. P1 termina con la marca puesta y su PID se reutiliza: sin marca ni foco, con datos" },
    };
    unsigned i;
    int fails = 0;

    printf("== pruebas dirigidas (una secuencia fija cada una)\n");
    for (i = 0; i < sizeof T / sizeof T[0]; i++)
        fails += directed(T[i].t, T[i].op, T[i].name);
    return fails;
}

int main(int argc, char **argv)
{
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
        fails += (unsigned)run_directed();
        printf("%s\n", fails ? "H10d d2, casos nombrados: FALLA" : "H10d d2, casos nombrados: ok");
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
    printf("== H10d, d2: protocolo interrupt sobre los núcleos reales (%s)\n", OS2->name);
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
    fails += (unsigned)run_directed();
    printf("%s\n", fails ? "H10d d2: FALLA" : "H10d d2: ok");
    return fails != 0;
}
