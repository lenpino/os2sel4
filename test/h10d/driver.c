/*
 * The driver of d1: it plays the os2 side of the interruption protocol of
 * H10d (Spec H10, H10d, sections 2 and 3) behind the interface of driver.h,
 * for the host test of level 1. It is not the signal core of os2 (that one
 * belongs to d2) and it is never linked in an image: it lives in test/.
 *
 * Per process it keeps one signal type: pending, held by a handler (act), the
 * wait inside os2 in course (DosWaitChild or a synchronous DosExecPgm), the
 * children that ended before a wait, and whether the process is ending. The
 * rules it follows:
 *
 *  - Target (rules 2 and 3 of section 2): the live process with the focus;
 *    without one, every live process of the session of the key. An ending
 *    process receives no signal.
 *  - Held (rule 4): one signal, not queued; a key while one is pending is
 *    merged; a key while a handler runs is held until the acknowledgement or
 *    the return.
 *  - Birth of the mark (section 3): first task.notify, then raise in the
 *    three servers. A wait inside os2 that a signal interrupts answers
 *    INTERRUPTED; a synchronous DosExecPgm is never interrupted (D-346, 3).
 *  - Death by delivery: signal_take clears in the three servers, then
 *    replies, also when there is nothing to deliver.
 *  - Death by the end: the stop of thread 1 is followed by the drain in the
 *    three servers before the restart (D-251); the end of the process by
 *    proclife.exit in the three servers before the PID index is used again.
 *
 * The mutants of enum h10d_mutant break one rule each.
 */

#include <string.h>

#include "driver.h"

#define WAIT_NONE 0u
#define WAIT_CHILD 1u   /* DosWaitChild: a signal interrupts it */
#define WAIT_EXEC 2u    /* synchronous DosExecPgm: never interrupted */

struct proc_state {
    uint8_t live, ending;
    uint8_t pend, act;
    uint8_t wait;
    uint8_t held;           /* children that ended with no wait in course */
    uint8_t session;
    uint8_t deliveries;
};

struct state {
    struct h10d_setup setup;
    uint8_t mutant;
    struct proc_state p[H10D_MAX_PROCS];
};

_Static_assert(sizeof(struct state) <= H10D_OS2_STATE, "the state of the driver does not fit");

struct out {
    struct h10d_effect *e;
    unsigned n;
};

static void put(struct out *o, uint8_t kind, uint8_t proc, uint8_t server, uint8_t reply)
{
    if (o->n < H10D_MAX_EFFECTS) {
        o->e[o->n].kind = kind;
        o->e[o->n].proc = proc;
        o->e[o->n].server = server;
        o->e[o->n].reply = reply;
    }
    o->n++;   /* beyond the limit the test sees n > H10D_MAX_EFFECTS and fails */
}

static void calls(struct out *o, uint8_t kind, uint8_t proc)
{
    unsigned s;

    for (s = 0; s < H10D_SERVERS; s++)
        put(o, kind, proc, (uint8_t)s, 0);
}

/* The birth of the mark: notify, then raise (the mutant swaps them). */
static void birth(const struct state *st, struct out *o, uint8_t proc)
{
    if (st->mutant == H10D_RAISE_FIRST) {
        calls(o, H10D_RAISE, proc);
        put(o, H10D_NOTIFY, proc, 0, 0);
    } else {
        put(o, H10D_NOTIFY, proc, 0, 0);
        calls(o, H10D_RAISE, proc);
    }
}

static int deliverable(const struct proc_state *p)
{
    return p->pend && !p->act;
}

/* A pending signal that becomes deliverable: the mark is born, and a wait
 * of os2 that a signal interrupts is answered. */
static void release(struct state *st, struct out *o, uint8_t proc)
{
    struct proc_state *p = &st->p[proc];

    if (!deliverable(p))
        return;
    birth(st, o, proc);
    if (p->wait == WAIT_CHILD || (p->wait == WAIT_EXEC && st->mutant == H10D_EXEC_INTERRUPTED)) {
        p->wait = WAIT_NONE;
        put(o, H10D_REPLY, proc, 0, H10D_INTERRUPTED);
    }
}

static void key(struct state *st, struct out *o, uint8_t proc)
{
    struct proc_state *p = &st->p[proc];
    int merged = deliverable(p);

    p->pend = 1;
    if (st->mutant == H10D_HELD_RAISES && p->act)
        birth(st, o, proc);
    else if (!merged)
        release(st, o, proc);
}

static int target(const struct state *st, unsigned proc)
{
    return st->p[proc].live && !st->p[proc].ending;
}

static void reset(void *mem, const struct h10d_setup *setup, enum h10d_mutant mutant)
{
    struct state *st = mem;
    unsigned i;

    memset(st, 0, sizeof *st);
    st->setup = *setup;
    st->mutant = (uint8_t)mutant;
    for (i = 0; i < setup->nprocs && i < H10D_MAX_PROCS; i++) {
        st->p[i].live = 1;
        st->p[i].session = setup->session[i];
    }
}

static unsigned handle(void *mem, const struct h10d_in *m, struct h10d_effect *e)
{
    struct state *st = mem;
    struct out o = { e, 0 };
    struct proc_state *p = m->proc < H10D_MAX_PROCS ? &st->p[m->proc] : 0;
    unsigned i;

    switch (m->kind) {
    case H10D_IN_BREAK:
        if (m->count == 0)
            break;
        if (st->setup.focus != H10D_NO_FOCUS && target(st, st->setup.focus)) {
            key(st, &o, st->setup.focus);
            break;
        }
        for (i = 0; i < st->setup.nprocs; i++)
            if (target(st, i) && st->p[i].session == m->session)
                key(st, &o, (uint8_t)i);
        break;
    case H10D_IN_TAKE: {
        int d = deliverable(p);

        if (d) {
            p->pend = 0;
            p->act = 1;
            p->deliveries++;
        }
        if (st->mutant != H10D_NO_CLEAR)
            calls(&o, H10D_CLEAR, m->proc);
        put(&o, H10D_REPLY, m->proc, 0, d ? H10D_DELIVER : H10D_NOTHING);
        break;
    }
    case H10D_IN_ACK:
    case H10D_IN_RETURN:
        p->act = 0;
        release(st, &o, m->proc);
        put(&o, H10D_REPLY, m->proc, 0, H10D_OK);
        break;
    case H10D_IN_WAIT:
        if (p->held) {
            p->held--;
            put(&o, H10D_REPLY, m->proc, 0, H10D_OK);
        } else if (deliverable(p)) {
            put(&o, H10D_REPLY, m->proc, 0, H10D_INTERRUPTED);
        } else {
            p->wait = WAIT_CHILD;
        }
        break;
    case H10D_IN_EXEC:
        if (p->held) {
            p->held--;
            put(&o, H10D_REPLY, m->proc, 0, H10D_OK);
        } else {
            p->wait = WAIT_EXEC;
        }
        break;
    case H10D_IN_CHILD:
        if (p->wait != WAIT_NONE) {
            p->wait = WAIT_NONE;
            release(st, &o, m->proc);
            put(&o, H10D_REPLY, m->proc, 0, H10D_OK);
        } else {
            p->held++;
        }
        break;
    case H10D_IN_KILL:
        if (!target(st, m->proc))
            break;
        p->ending = 1;
        p->pend = p->act = 0;
        p->wait = WAIT_NONE;
        put(&o, H10D_STOP, m->proc, 0, 0);
        calls(&o, H10D_DRAIN, m->proc);
        put(&o, H10D_RESTART, m->proc, 0, 0);
        break;
    case H10D_IN_END:
        calls(&o, H10D_EXIT, m->proc);
        put(&o, H10D_REUSE, m->proc, 0, 0);
        memset(p, 0, sizeof *p);
        p->live = 1;
        p->session = st->setup.session[m->proc];
        break;
    }
    return o.n;
}

static int pending(const void *mem, unsigned proc)
{
    return ((const struct state *)mem)->p[proc].pend;
}

static int deliverable_q(const void *mem, unsigned proc)
{
    return deliverable(&((const struct state *)mem)->p[proc]);
}

static unsigned deliveries(const void *mem, unsigned proc)
{
    return ((const struct state *)mem)->p[proc].deliveries;
}

const struct h10d_os2_ops h10d_driver = {
    "driver de d1", reset, handle, pending, deliverable_q, deliveries,
};
