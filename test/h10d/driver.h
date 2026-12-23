/*
 * The os2 side of the interruption protocol of H10d, as the host test of
 * level 1 sees it (Spec H10, H10d, section 5, «Level 1 in d1 and in d2»).
 *
 * The test (h10d.c) runs the real cores of console, pipes and time and plays
 * the world and thread 1 of every process. The part of os2 that decides about
 * signals sits behind this interface: in d1 the driver of driver.c implements
 * it; in d2 the signal core of os2 implements it, and the scripts and the
 * invariants of h10d.c stay as they are.
 *
 * os2 is a single loop with synchronous calls: it takes one message, decides,
 * and asks for a list of effects. The test executes the effects in order,
 * one per step; a call to a server is one step to send it and one step for
 * the server to serve it, and os2 takes no other message meanwhile. The
 * state of os2 lives in a buffer of the test (H10D_OS2_STATE bytes), so that
 * the test can copy it and hash it with the rest of the state.
 *
 * Neutral C, no seL4, no OS/2 header.
 */

#pragma once

#include <stdint.h>

#define H10D_MAX_PROCS 2u       /* OS/2 processes of a script (slots 0 and 1) */
#define H10D_MAX_EFFECTS 16u    /* effects of one message */
#define H10D_OS2_STATE 128u     /* bytes of the state of os2 */

/* The servers that implement interrupt (idl/core/interrupt.toml). */
enum h10d_server {
    H10D_CONSOLE = 0,
    H10D_PIPES = 1,
    H10D_TIME = 2,
    H10D_SERVERS = 3,
};

/* What os2 receives. */
enum h10d_in_kind {
    H10D_IN_BREAK = 1,      /* text.break_take gave count keys of session */
    H10D_IN_TAKE,           /* thread 1 of proc saw the notification: signal_take */
    H10D_IN_ACK,            /* the handler acknowledged the signal */
    H10D_IN_RETURN,         /* the handler returned XCPT_CONTINUE_EXECUTION */
    H10D_IN_WAIT,           /* a wait inside os2 that a signal interrupts (DosWaitChild) */
    H10D_IN_EXEC,           /* a synchronous DosExecPgm: never interrupted (D-346, 3) */
    H10D_IN_CHILD,          /* a child of proc ended */
    H10D_IN_KILL,           /* proc must end: stop thread 1 for its exit routines (D-251) */
    H10D_IN_END,            /* thread 1 of an ending proc finished its exit routines */
};

struct h10d_in {
    uint8_t kind;
    uint8_t proc;           /* slot of the process, for all but BREAK */
    uint8_t count;          /* BREAK */
    uint8_t session;        /* BREAK */
};

/* What os2 asks for. */
enum h10d_effect_kind {
    H10D_NOTIFY = 1,        /* task.notify of thread 1 of proc */
    H10D_RAISE,             /* interrupt.raise (proc, thread 1) in server */
    H10D_CLEAR,             /* interrupt.clear (proc, thread 1) in server */
    H10D_DRAIN,             /* end of thread 1: xfer.drain in console and pipes, time.drop in time */
    H10D_EXIT,              /* proclife.exit of proc in server */
    H10D_REPLY,             /* the reply to the call of thread 1 of proc */
    H10D_STOP,              /* task.stop_thread of thread 1 of proc: its call in course is cancelled */
    H10D_RESTART,           /* thread 1 of proc restarts with the exit routines (D-251) */
    H10D_REUSE,             /* the slot of proc is used by a new process with the same PID index */
};

/* Replies of os2 to thread 1. */
enum h10d_reply {
    H10D_OK = 1,
    H10D_INTERRUPTED,       /* 95 (or 322): a wait of os2 was interrupted */
    H10D_DELIVER,           /* signal_take: run the handler */
    H10D_NOTHING,           /* signal_take: nothing to deliver */
};

struct h10d_effect {
    uint8_t kind;
    uint8_t proc;
    uint8_t server;         /* RAISE, CLEAR, DRAIN, EXIT */
    uint8_t reply;          /* REPLY */
};

/* The processes of a script. focus: slot of the process with the focus
 * (rule 2 of section 2), or H10D_NO_FOCUS (rule 3). */
#define H10D_NO_FOCUS 0xFFu

struct h10d_setup {
    uint8_t nprocs;
    uint8_t session[H10D_MAX_PROCS];
    uint8_t focus;
};

/* Mutants of the os2 side (section 3, «Evidence»): each one breaks one rule
 * of the protocol; the test must detect every one. */
enum h10d_mutant {
    H10D_CORRECT = 0,
    H10D_RAISE_FIRST,       /* raise before notify */
    H10D_NO_CLEAR,          /* signal_take does not clear */
    H10D_HELD_RAISES,       /* a held signal interrupts */
    H10D_EXEC_INTERRUPTED,  /* a synchronous DosExecPgm is interrupted */
};

struct h10d_os2_ops {
    const char *name;
    /* Initial state for setup, in st (H10D_OS2_STATE bytes, zeroed). */
    void (*reset)(void *st, const struct h10d_setup *setup, enum h10d_mutant mutant);
    /* Handles m; writes the effects in order and returns how many. */
    unsigned (*handle)(void *st, const struct h10d_in *m, struct h10d_effect *out);
    /* For the invariants: a signal of proc is pending, and deliverable
     * (pending and not held by a handler). */
    int (*pending)(const void *st, unsigned proc);
    int (*deliverable)(const void *st, unsigned proc);
    /* Deliveries made to proc since its start (I5). */
    unsigned (*deliveries)(const void *st, unsigned proc);
};

/* The driver of d1 (driver.c). */
extern const struct h10d_os2_ops h10d_driver;
