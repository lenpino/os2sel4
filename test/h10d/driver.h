/*
 * The os2 side of the interruption protocol of H10d, as the host test of
 * level 1 sees it (Spec H10, H10d, section 5, «Level 1 in d1 and in d2»).
 *
 * The test (h10d.c) runs the real cores of console, pipes and time, the real
 * waits of os2 (lib/os2hijos for DosWaitChild and DosExecPgm, lib/os2sem for
 * DosRequestMutexSem, lib/os2exec for DosWaitThread and the focus counter)
 * and plays the world and thread 1 of every process. The part of os2 that
 * decides about signals sits behind this interface. In d1 a driver in
 * test/ implemented it; in d2 the signal core of os2 (lib/os2signal/)
 * implements it, through the adapter of core.c. The glue between the
 * messages of os2 and its modules (the deferral of a wait, the replies of a
 * module, the order of the termination) is played by the test, as the OS/2
 * server will do it in d2, part 2.
 *
 * os2 is a single loop with synchronous calls: it takes one message, decides,
 * and asks for a list of effects. The test executes the effects in order,
 * one per step; a call to a server is one step to send it and one step for
 * the server to serve it, and os2 takes no other message meanwhile. The
 * state of the core lives in a buffer of the test (H10D_OS2_STATE bytes), so
 * that the test can copy it and hash it with the rest of the state.
 *
 * Neutral C, no seL4, no OS/2 header.
 */

#pragma once

#include <stdint.h>

#define H10D_MAX_PROCS 3u       /* OS/2 processes of a script (slots 0 to 2) */
#define H10D_MAX_EFFECTS 24u    /* effects of one message */
#define H10D_OS2_STATE 160u     /* bytes of the state of the core */

/* The servers that implement interrupt (idl/core/interrupt.toml). */
enum h10d_server {
    H10D_CONSOLE = 0,
    H10D_PIPES = 1,
    H10D_TIME = 2,
    H10D_SERVERS = 3,
};

/* Types of signal (rule 4 of section 2 and its precision on two types). */
enum h10d_sig {
    H10D_INTR = 0,
    H10D_KILLPROC = 1,
    H10D_SIGS = 2,
};

/* What the core receives. */
enum h10d_in_kind {
    H10D_IN_BREAK = 1,      /* text.break_take gave count keys of session */
    H10D_IN_TAKE,           /* thread 1 of proc saw the notification: signal_take */
    H10D_IN_ACK,            /* the handler of type sig acknowledged its signal */
    H10D_IN_RETURN,         /* the handler of type sig returned XCPT_CONTINUE_EXECUTION */
    H10D_IN_WAIT,           /* thread 1 now waits inside os2 (its module deferred it): wait */
    H10D_IN_WAIT_END,       /* that wait was answered by its module */
    H10D_IN_FOCUS,          /* DosSetSignalExceptionFocus of proc gave count; set: a SIG_SETFOCUS that succeeded */
    H10D_IN_ENDING,         /* the termination of proc starts */
    H10D_IN_END,            /* proc ended */
    H10D_IN_START,          /* a new process in slot proc, of session */
};

/* The waits of thread 1 inside os2 (H10D_IN_WAIT). */
#define H10D_WAIT_INTERRUPTIBLE 1u   /* DosWaitChild, DosWaitThread, DosRequestMutexSem */
#define H10D_WAIT_EXEC 2u            /* a synchronous DosExecPgm: never interrupted */

struct h10d_in {
    uint8_t kind;
    uint8_t proc;           /* slot of the process, for all but BREAK */
    uint8_t count;          /* BREAK; FOCUS: the counter after the call */
    uint8_t session;        /* BREAK, START */
    uint8_t sig;            /* ACK, RETURN */
    uint8_t wait;           /* WAIT */
    uint8_t set;            /* FOCUS */
};

/* What the core asks for, and (from H10D_DRAIN on) what the glue of os2 in
 * the test adds for the termination, which the core does not change. */
enum h10d_effect_kind {
    H10D_NOTIFY = 1,        /* task.notify of thread 1 of proc */
    H10D_RAISE,             /* interrupt.raise (proc, thread 1) in server */
    H10D_CLEAR,             /* interrupt.clear (proc, thread 1) in server */
    H10D_CANCEL_WAIT,       /* the wait of thread 1 inside os2 leaves its module and is answered 95 */
    H10D_REPLY,             /* the reply to the call of thread 1 of proc */
    H10D_DRAIN,             /* glue: end of thread 1: xfer.drain in console and pipes, time.drop in time */
    H10D_EXIT,              /* glue: proclife.exit of proc in server */
    H10D_STOP,              /* glue: task.stop_thread of thread 1, and its waits in the modules dropped */
    H10D_RESTART,           /* glue: thread 1 of proc restarts with the exit routines (D-251) */
    H10D_REUSE,             /* glue: the slot of proc is used by a new process with the same PID index */
};

/* Replies to thread 1. */
enum h10d_reply {
    H10D_OK = 1,
    H10D_INTERRUPTED,       /* 95 (or 322): a wait of os2 was interrupted */
    H10D_DELIVER,           /* signal_take: run the handler of type sig */
    H10D_NOTHING,           /* signal_take: nothing to deliver */
};

struct h10d_effect {
    uint8_t kind;
    uint8_t proc;
    uint8_t server;         /* RAISE, CLEAR, DRAIN, EXIT */
    uint8_t reply;          /* REPLY */
    uint8_t sig;            /* REPLY with DELIVER */
};

/* The processes of a script. */
struct h10d_setup {
    uint8_t nprocs;
    uint8_t session[H10D_MAX_PROCS];
};

struct h10d_os2_ops {
    const char *name;
    /* Initial state for setup, in st (H10D_OS2_STATE bytes, zeroed): every
     * process started, none with the focus. */
    void (*reset)(void *st, const struct h10d_setup *setup);
    /* Handles m; writes the effects in order and returns how many. */
    unsigned (*handle)(void *st, const struct h10d_in *m, struct h10d_effect *out);
    /* For the invariants: a signal of type sig of proc is pending, held. */
    int (*pending)(const void *st, unsigned proc, unsigned sig);
    int (*held)(const void *st, unsigned proc, unsigned sig);
    /* Deliveries made to proc since its start (I5). */
    unsigned (*deliveries)(const void *st, unsigned proc);
};

/* The signal core of os2 (lib/os2signal/), through core.c. */
extern const struct h10d_os2_ops h10d_core;
