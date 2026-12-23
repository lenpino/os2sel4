/*
 * Signal core of the OS/2 personality (Spec H10, H10d; D-348). See
 * os2signal.h for the rules. Standalone C with no external symbols.
 */

#include "os2signal.h"

struct out {
    struct os2signal_effect *e;
    uint32_t n;
};

static void put(struct out *o, uint8_t kind, uint32_t slot, uint8_t reply, uint8_t sig)
{
    o->e[o->n].kind = kind;
    o->e[o->n].slot = (uint8_t)slot;
    o->e[o->n].reply = reply;
    o->e[o->n].sig = sig;
    o->n++;
}

static void clear_proc(struct os2signal_proc *p)
{
    uint32_t t;

    p->live = 0;
    p->ending = 0;
    p->session = 0;
    p->wait = OS2SIGNAL_WAIT_NONE;
    for (t = 0; t < OS2SIGNAL_TYPES; t++) {
        p->pending[t] = 0;
        p->held[t] = 0;
        p->arrival[t] = 0;
    }
    p->focus_count = 0;
    p->focus_order = 0;
    p->deliveries = 0;
}

static struct os2signal_proc *proc(struct os2signal *s, uint32_t slot)
{
    return slot < s->nslots ? &s->p[slot] : 0;
}

static int eligible(const struct os2signal_proc *p, uint32_t t)
{
    return p->pending[t] && !p->held[t];
}

static int eligible_any(const struct os2signal_proc *p)
{
    uint32_t t;

    for (t = 0; t < OS2SIGNAL_TYPES; t++)
        if (eligible(p, t))
            return 1;
    return 0;
}

/* A process that may receive a signal (rules 2 and 3; precision of 23
 * December 2026: a process that is ending is not a candidate). */
static int candidate(const struct os2signal_proc *p)
{
    return p->live && !p->ending;
}

/* A wait inside os2 that a signal interrupts (rule 6; D-346, 3). */
static int interruptible(uint32_t wait)
{
    return wait == OS2SIGNAL_WAIT_INTERRUPTIBLE;
}

/* The birth of the mark: first the notification, then the raise; then the
 * wait of thread 1 inside os2, if a signal interrupts it. */
static void birth(struct out *o, struct os2signal_proc *p, uint32_t slot)
{
    put(o, OS2SIGNAL_NOTIFY, slot, 0, 0);
    put(o, OS2SIGNAL_RAISE, slot, 0, 0);
    if (interruptible(p->wait)) {
        p->wait = OS2SIGNAL_WAIT_NONE;
        put(o, OS2SIGNAL_CANCEL_WAIT, slot, 0, 0);
    }
}

/* A signal of type t for the process of slot. Repeated signals of a type
 * merge and keep their order. */
static void signal_one(struct os2signal *s, struct out *o, uint32_t slot, uint32_t t)
{
    struct os2signal_proc *p = &s->p[slot];
    int before = eligible_any(p);

    if (!p->pending[t]) {
        p->pending[t] = 1;
        p->arrival[t] = ++s->order;
    }
    if (!before && eligible_any(p))
        birth(o, p, slot);
}

void os2signal_init(struct os2signal *s, struct os2signal_proc *p, uint32_t nslots)
{
    uint32_t i;

    s->p = p;
    s->nslots = nslots;
    s->order = 0;
    for (i = 0; i < nslots; i++)
        clear_proc(&p[i]);
}

void os2signal_start(struct os2signal *s, uint32_t slot, uint32_t session)
{
    struct os2signal_proc *p = proc(s, slot);

    if (p == 0)
        return;
    clear_proc(p);
    p->live = 1;
    p->session = (uint8_t)session;
}

void os2signal_focus(struct os2signal *s, uint32_t slot, uint32_t count, int set)
{
    struct os2signal_proc *p = proc(s, slot);

    if (p == 0 || !p->live)
        return;
    p->focus_count = count;
    if (set)
        p->focus_order = ++s->order;
}

uint32_t os2signal_key(struct os2signal *s, uint32_t count, uint32_t session, struct os2signal_effect *e)
{
    struct out o = { e, 0 };
    struct os2signal_proc *best = 0;
    uint32_t i;

    if (count == 0)
        return 0;
    for (i = 0; i < s->nslots; i++) {
        struct os2signal_proc *p = &s->p[i];

        if (candidate(p) && p->focus_count > 0 && (best == 0 || p->focus_order > best->focus_order))
            best = p;
    }
    if (best != 0) {
        signal_one(s, &o, (uint32_t)(best - s->p), OS2SIGNAL_INTR);
        return o.n;
    }
    for (i = 0; i < s->nslots; i++)
        if (candidate(&s->p[i]) && s->p[i].session == session)
            signal_one(s, &o, i, OS2SIGNAL_KILLPROC);
    return o.n;
}

uint32_t os2signal_take(struct os2signal *s, uint32_t slot, struct os2signal_effect *e)
{
    struct out o = { e, 0 };
    struct os2signal_proc *p = proc(s, slot);
    uint32_t t, first = OS2SIGNAL_TYPES;

    if (p == 0)
        return 0;
    for (t = 0; t < OS2SIGNAL_TYPES; t++)
        if (eligible(p, t) && (first == OS2SIGNAL_TYPES || p->arrival[t] < p->arrival[first]))
            first = t;
    if (first != OS2SIGNAL_TYPES) {
        p->pending[first] = 0;
        p->held[first] = 1;
        p->deliveries++;
    }
    put(&o, OS2SIGNAL_CLEAR, slot, 0, 0);
    if (eligible_any(p)) {
        put(&o, OS2SIGNAL_NOTIFY, slot, 0, 0);
        put(&o, OS2SIGNAL_RAISE, slot, 0, 0);
    }
    if (first != OS2SIGNAL_TYPES)
        put(&o, OS2SIGNAL_REPLY, slot, OS2SIGNAL_DELIVER, (uint8_t)first);
    else
        put(&o, OS2SIGNAL_REPLY, slot, OS2SIGNAL_NOTHING, 0);
    return o.n;
}

uint32_t os2signal_release(struct os2signal *s, uint32_t slot, uint32_t sig, int ret, struct os2signal_effect *e)
{
    struct out o = { e, 0 };
    struct os2signal_proc *p = proc(s, slot);
    int before;

    (void)ret;
    if (p == 0)
        return 0;
    before = eligible_any(p);
    if (sig < OS2SIGNAL_TYPES)
        p->held[sig] = 0;
    if (!before && eligible_any(p))
        birth(&o, p, slot);
    put(&o, OS2SIGNAL_REPLY, slot, OS2SIGNAL_OK, 0);
    return o.n;
}

uint32_t os2signal_wait(struct os2signal *s, uint32_t slot, uint32_t kind, struct os2signal_effect *e)
{
    struct out o = { e, 0 };
    struct os2signal_proc *p = proc(s, slot);

    if (p == 0)
        return 0;
    if (interruptible(kind) && eligible_any(p))
        put(&o, OS2SIGNAL_CANCEL_WAIT, slot, 0, 0);
    else
        p->wait = (uint8_t)kind;
    return o.n;
}

void os2signal_wait_end(struct os2signal *s, uint32_t slot)
{
    struct os2signal_proc *p = proc(s, slot);

    if (p != 0)
        p->wait = OS2SIGNAL_WAIT_NONE;
}

void os2signal_ending(struct os2signal *s, uint32_t slot)
{
    struct os2signal_proc *p = proc(s, slot);
    uint32_t t;

    if (p == 0 || !p->live)
        return;
    p->ending = 1;
    p->wait = OS2SIGNAL_WAIT_NONE;
    for (t = 0; t < OS2SIGNAL_TYPES; t++) {
        p->pending[t] = 0;
        p->held[t] = 0;
    }
}

void os2signal_end(struct os2signal *s, uint32_t slot)
{
    struct os2signal_proc *p = proc(s, slot);

    if (p != 0)
        clear_proc(p);
}

int os2signal_pending(const struct os2signal *s, uint32_t slot)
{
    return slot < s->nslots && (s->p[slot].pending[0] || s->p[slot].pending[1]);
}

int os2signal_eligible(const struct os2signal *s, uint32_t slot)
{
    return slot < s->nslots && eligible_any(&s->p[slot]);
}

int os2signal_held(const struct os2signal *s, uint32_t slot)
{
    return slot < s->nslots && (s->p[slot].held[0] || s->p[slot].held[1]);
}

uint32_t os2signal_deliveries(const struct os2signal *s, uint32_t slot)
{
    return slot < s->nslots ? s->p[slot].deliveries : 0;
}
