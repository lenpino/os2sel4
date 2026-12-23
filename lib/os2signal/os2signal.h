/*
 * Signal core of the OS/2 personality (Spec H10, H10d, sections 1 to 3;
 * D-348 with its precisions of 23 December 2026). Standalone C, without seL4
 * and without OS/2 headers: the OS/2 server will call it (stage d2, part 2),
 * and the host test of level 1 (test/h10d/) runs it behind the interface of
 * test/h10d/driver.h, over the real cores of console, pipes and time.
 *
 * The core decides who receives a signal, when, and what is done with the
 * threads; it sends nothing. Each entry point takes one event of os2 and
 * writes a list of effects, in order, that the caller executes:
 *
 *   NOTIFY       task.notify of thread 1 of the process
 *   RAISE        interrupt.raise (process, thread 1) in every server that
 *                implements interrupt (console, pipes, time)
 *   CLEAR        interrupt.clear (process, thread 1) in those servers
 *   CANCEL_WAIT  the wait of thread 1 inside os2 (DosWaitChild,
 *                DosWaitThread, DosRequestMutexSem) leaves its module and is
 *                answered 95 (rule 6 of section 2)
 *   REPLY        the reply to the call of thread 1 (signal_take, the
 *                acknowledgement or the return of a handler)
 *
 * The termination of a process does not change (precision of 23 December
 * 2026 on rule 2): os2 tells the core when it starts and when it ends, and
 * keeps its own order of stops, drains and exits.
 *
 * Rules (section 2 and section 3 of the spec):
 *
 *  - Target (rules 2 and 3). The process is chosen when os2 attends the key,
 *    and does not change. A process that is ending is never a candidate.
 *    Among the other live processes with a focus counter above 0, the one
 *    that set the focus last receives INTR. With none, every live process of
 *    the session of the key that is not ending receives KILLPROC.
 *  - Order of the focus: the order of the SIG_SETFOCUS calls that succeeded.
 *    A holder that gets its place back has not set it again; a reused slot
 *    inherits no place.
 *  - Held (rule 4 and its precision on two types). Per type: pending, held
 *    and the order of arrival of the first pending signal. A signal is
 *    eligible when it is pending and its type is not held; this is computed.
 *    Repeated signals of one type merge. A type is held from its delivery
 *    until the acknowledgement of that type or the return of its handler; it
 *    does not hold the other type; to release a type that is not held has no
 *    effect.
 *  - Birth of the mark (section 3). When a process goes from no eligible
 *    signal to one: NOTIFY, then RAISE, then CANCEL_WAIT if thread 1 waits
 *    inside os2 in a wait that a signal interrupts. A synchronous
 *    DosExecPgm of thread 1 is never interrupted (D-346, 3).
 *  - Death of the mark by delivery: signal_take writes CLEAR, then, if
 *    another signal is still eligible, NOTIFY and RAISE again, and only then
 *    the REPLY, with the first eligible signal in order of arrival [PROV], or
 *    with nothing to deliver.
 *  - Death by the end: the stop, the drain and the exit of os2 (the servers
 *    clear the mark with xfer.drain, time.drop and proclife.exit).
 *
 * Every process is a slot of the table given to os2signal_init (the slot of
 * the process in os2). Only thread 1 receives a signal (rule 2).
 */

#pragma once

#include <stdint.h>

/* Types of signal (bsexcpt.h: XCPT_SIGNAL_INTR 1, XCPT_SIGNAL_KILLPROC 3). */
enum os2signal_type {
    OS2SIGNAL_INTR = 0,
    OS2SIGNAL_KILLPROC = 1,
    OS2SIGNAL_TYPES = 2,
};

/* The value of a type for the guest (the parameter of XCPT_SIGNAL). */
#define OS2SIGNAL_XCPT_INTR 1u
#define OS2SIGNAL_XCPT_KILLPROC 3u

/* What thread 1 waits for inside os2. */
enum os2signal_wait {
    OS2SIGNAL_WAIT_NONE = 0,
    OS2SIGNAL_WAIT_INTERRUPTIBLE = 1,   /* DosWaitChild, DosWaitThread, DosRequestMutexSem */
    OS2SIGNAL_WAIT_EXEC = 2,            /* a synchronous DosExecPgm: never interrupted */
};

enum os2signal_effect_kind {
    OS2SIGNAL_NOTIFY = 1,
    OS2SIGNAL_RAISE,
    OS2SIGNAL_CLEAR,
    OS2SIGNAL_CANCEL_WAIT,
    OS2SIGNAL_REPLY,
};

enum os2signal_reply {
    OS2SIGNAL_OK = 1,           /* acknowledgement or return */
    OS2SIGNAL_DELIVER,          /* signal_take: run the handler for the type in sig */
    OS2SIGNAL_NOTHING,          /* signal_take: nothing to deliver */
};

struct os2signal_effect {
    uint8_t kind;               /* enum os2signal_effect_kind */
    uint8_t slot;
    uint8_t reply;              /* REPLY: enum os2signal_reply */
    uint8_t sig;                /* REPLY with DELIVER: enum os2signal_type */
};

/* The most effects that one entry point writes (os2signal_key: two per process at most). */
#define OS2SIGNAL_MAX_EFFECTS(nslots) (3u * (nslots) + 4u)

struct os2signal_proc {
    uint8_t live;               /* the slot holds a process */
    uint8_t ending;             /* its termination started: not a candidate */
    uint8_t session;
    uint8_t wait;               /* enum os2signal_wait */
    uint8_t pending[OS2SIGNAL_TYPES];
    uint8_t held[OS2SIGNAL_TYPES];
    uint32_t arrival[OS2SIGNAL_TYPES];   /* order of the first pending signal of each type */
    uint32_t focus_count;       /* the counter of DosSetSignalExceptionFocus, as os2 keeps it */
    uint32_t focus_order;       /* order of its last SIG_SETFOCUS that succeeded; 0: never */
    uint32_t deliveries;        /* signals delivered since its start */
};

struct os2signal {
    struct os2signal_proc *p;
    uint32_t nslots;
    uint32_t order;             /* the last order given (focus and arrival share it) */
};

/* p holds nslots entries; every slot starts free. */
void os2signal_init(struct os2signal *s, struct os2signal_proc *p, uint32_t nslots);

/* A new process in slot, in session (inherited from its parent). No signal,
 * no place in the order of the focus. */
void os2signal_start(struct os2signal *s, uint32_t slot, uint32_t session);

/*
 * DosSetSignalExceptionFocus of the process in slot returned count (the
 * counter after the call); set is 1 for a SIG_SETFOCUS that succeeded, which
 * puts the process last in the order of the focus. Writes no effect.
 */
void os2signal_focus(struct os2signal *s, uint32_t slot, uint32_t count, int set);

/* text.break_take gave count keys of session. Returns the number of effects. */
uint32_t os2signal_key(struct os2signal *s, uint32_t count, uint32_t session, struct os2signal_effect *e);

/* os2proc.signal_take of thread 1 of slot. */
uint32_t os2signal_take(struct os2signal *s, uint32_t slot, struct os2signal_effect *e);

/* DosAcknowledgeSignalException of type sig, or the return of the handler of
 * type sig with XCPT_CONTINUE_EXECUTION (ret = 1): both release only that type. */
uint32_t os2signal_release(struct os2signal *s, uint32_t slot, uint32_t sig, int ret, struct os2signal_effect *e);

/*
 * Thread 1 of slot waits now inside os2 (its module deferred the reply):
 * kind is OS2SIGNAL_WAIT_INTERRUPTIBLE or OS2SIGNAL_WAIT_EXEC. With an
 * eligible signal, an interruptible wait is cancelled at once (CANCEL_WAIT).
 */
uint32_t os2signal_wait(struct os2signal *s, uint32_t slot, uint32_t kind, struct os2signal_effect *e);

/* The wait of thread 1 of slot inside os2 was answered by its module. */
void os2signal_wait_end(struct os2signal *s, uint32_t slot);

/* The termination of the process of slot starts: its signals are dropped and
 * it is no longer a candidate. */
void os2signal_ending(struct os2signal *s, uint32_t slot);

/* The process of slot ended: the slot is free. */
void os2signal_end(struct os2signal *s, uint32_t slot);

/* For the invariants and the counters. */
int os2signal_pending(const struct os2signal *s, uint32_t slot);    /* some type pending */
int os2signal_eligible(const struct os2signal *s, uint32_t slot);   /* some type eligible */
int os2signal_held(const struct os2signal *s, uint32_t slot);       /* some type held */
uint32_t os2signal_deliveries(const struct os2signal *s, uint32_t slot);
