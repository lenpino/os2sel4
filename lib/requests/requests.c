/*
 * The requests of a server that may wait. See requests.h.
 */

#include "requests.h"

#define PLACE(pid, tid) ((pid) * GEN_MAX_THREADS + (tid))

/* --- The caller and the message ------------------------------------------------------- */

/* The segments of m, whose pointers are always those of gen_seg_buf. In a request seg_len is
 * the length of an input or the room of an output, so this is all that a handler can touch. */
static void keep_segments(struct request *r)
{
    uint32_t i, k;

    for (i = 0; i < GEN_MSG_SEGS; i++) {
        for (k = 0; k < r->req.seg_len[i]; k++)
            r->seg[i][k] = r->req.seg[i][k];
    }
}

static void restore_segments(const struct gen_msg *req, const struct request *from)
{
    uint32_t i, k;

    for (i = 0; i < GEN_MSG_SEGS; i++) {
        for (k = 0; k < req->seg_len[i]; k++)
            req->seg[i][k] = from->seg[i][k];
    }
}

/* The bank has a slot for every place, so it cannot be full. */
static gen_token_t save_caller(const struct gen_caller *caller)
{
    gen_token_t token = gen_defer_save(caller);

    if (token == 0)
        strand_fatal("requests: no slot for a caller");
    return token;
}

static void copy_header(struct request *to, const struct request *from)
{
    to->caller = from->caller;
    to->req = from->req;
    to->token = from->token;
    to->place = from->place;
    to->turn = from->turn;
    to->pid = from->pid;
    to->stage = from->stage;
    to->kept = from->kept;
}

/* --- Lines and turns ------------------------------------------------------------------ */

/* The request of place, which is in line, will not run, and its caller is not there. */
static void forget(struct requests *q, uint32_t place)
{
    if (turns_remove(&q->turns, place))
        gen_defer_drop(q->line[place].token);
}

static struct requests_running *take(struct requests *q, uint32_t turn, const struct request *from)
{
    struct requests_running *a = &q->c.running[turn];

    copy_header(&a->r, from);
    a->active = 1;
    a->abandoned = 0;
    a->next_turn = TURNS_NONE;
    return a;
}

static void begin(void *ctx, uint32_t turn, uint32_t place)
{
    struct requests *q = ctx;
    const struct requests_running *a = take(q, turn, &q->line[place]);

    if (a->r.token != 0)
        restore_segments(&a->r.req, &q->line[place]);
}

static void run(void *ctx, uint32_t turn, uint32_t place)
{
    struct requests *q = ctx;
    struct requests_running *a = &q->c.running[turn];

    (void)place;
    q->now = turn;
    q->phase = REQUESTS_RUNNING;
    (void)q->c.ops->dispatch(q->c.ctx, &a->r.caller, &a->r.req, &a->rep);
    if (q->c.ops->after != 0)
        q->c.ops->after(q->c.ctx, turn);
    q->phase = REQUESTS_IDLE;
}

/* The request of a goes to the line of its next turn, if its caller is still there. */
static void go_on(struct requests *q, struct requests_running *a)
{
    struct request *l = &q->line[a->r.place];

    if (a->r.token == 0)
        a->r.token = save_caller(&a->r.caller);
    if (a->abandoned || turns_in_line(&q->turns, a->r.place)) {   /* a newer request: the thread was stopped */
        gen_defer_drop(a->r.token);
        return;
    }
    copy_header(l, &a->r);
    l->turn = a->next_turn;
    keep_segments(l);
    turns_enter(&q->turns, l->turn, l->place);
}

static void answer_drains(struct requests *q, uint32_t place)
{
    uint32_t i;

    for (i = 0; i < GEN_MAX_TASKS && q->n_drains != 0; i++) {
        struct requests_late *d = &q->drains[i];

        if (!d->active || d->what != place)
            continue;
        q->c.ops->drained(q->c.ctx, place / GEN_MAX_THREADS, place % GEN_MAX_THREADS);
        d->active = 0;
        q->n_drains--;
        gen_defer_reply(d->token, &d->rep);
    }
}

static void ended(void *ctx, uint32_t turn, uint32_t place)
{
    struct requests *q = ctx;
    struct requests_running *a = &q->c.running[turn];

    a->active = 0;
    if (a->next_turn != TURNS_NONE) {
        go_on(q, a);
    } else if (a->r.token == 0) {
        q->answer = &a->rep;   /* it goes before anybody else takes the turn */
    } else if (a->abandoned) {
        gen_defer_drop(a->r.token);
    } else {
        gen_defer_reply(a->r.token, &a->rep);
    }
    answer_drains(q, place);
}

static void step(void *ctx, uint32_t turn, uint32_t owner)
{
    struct requests *q = ctx;

    q->now = turn;
    q->c.ops->step(q->c.ctx, turn, owner, q->ends[owner].what);
}

static void steps_done(void *ctx, uint32_t owner)
{
    struct requests *q = ctx;
    struct requests_late *e = &q->ends[owner];

    if (q->c.ops->end_done != 0)
        q->c.ops->end_done(q->c.ctx, owner, e->what);
    e->active = 0;
    gen_defer_reply(e->token, &e->rep);
}

static const struct turns_ops turn_ops = {
    .begin = begin, .run = run, .ended = ended, .step = step, .steps_done = steps_done,
};

void requests_init(struct requests *q, const struct requests_config *c)
{
    const struct turns_config t = {
        .ops = &turn_ops, .ctx = q, .n_turns = c->n_turns, .n_places = REQUESTS_PLACES, .n_owners = GEN_MAX_TASKS,
        .first_limit = c->first_limit, .turns = c->turns, .places = q->places, .steps = c->steps,
        .pending = q->pending, .stacks = c->stacks, .stack_size = c->stack_size, .stack_stride = c->stack_stride,
    };
    uint32_t i;

    q->c = *c;
    q->phase = REQUESTS_IDLE;
    q->now = TURNS_NONE;
    q->answer = 0;
    q->n_drains = 0;
    for (i = 0; i < c->n_turns; i++)
        c->running[i].active = 0;
    for (i = 0; i < GEN_MAX_TASKS; i++)
        q->ends[i].active = q->drains[i].active = 0;
    turns_init(&q->turns, &t);
}

/* --- Arrival --------------------------------------------------------------------------- */

/* The request in q->arriving goes to its line; at once to its turn if nothing is before it. */
static void enter(struct requests *q)
{
    struct request *l;
    uint32_t turn = q->arriving.turn;

    if (turns_place(&q->turns, turn) == TURNS_NONE && turns_owner(&q->turns, turn) == TURNS_NONE) {
        (void)take(q, turn, &q->arriving);
        if (turns_run_now(&q->turns, turn, q->arriving.place))
            return;
        q->c.running[turn].active = 0;
    }
    l = &q->line[q->arriving.place];
    if (turns_in_line(&q->turns, q->arriving.place))
        gen_defer_drop(l->token);   /* of a thread that was stopped; turns_enter counts it */
    copy_header(l, &q->arriving);
    l->token = save_caller(&l->caller);
    keep_segments(l);
    turns_enter(&q->turns, turn, l->place);
}

static void arrive(struct requests *q)
{
    struct request *r = &q->arriving;
    struct requests_late *late;

    if (r->caller.pid >= GEN_MAX_TASKS || r->caller.tid >= GEN_MAX_THREADS)
        strand_fatal("requests: caller out of range");
    r->token = 0;
    r->place = PLACE(r->caller.pid, r->caller.tid);
    r->stage = 0;
    q->route = REQUESTS_NOW;
    q->phase = REQUESTS_ARRIVING;
    (void)q->c.ops->dispatch(q->c.ctx, &r->caller, &r->req, &q->reply);
    q->phase = REQUESTS_IDLE;
    switch (q->route) {
    case REQUESTS_NOW:
        q->answer = &q->reply;
        return;
    case REQUESTS_TURN:
        enter(q);
        return;
    default:
        late = q->route == REQUESTS_END ? &q->ends[r->pid] : &q->drains[r->caller.pid];
        late->token = save_caller(&r->caller);
        late->rep = q->reply;
        return;
    }
}

int requests_arriving(const struct requests *q)
{
    return q->phase == REQUESTS_ARRIVING;
}

void requests_need_turn(struct requests *q, uint32_t turn, uint32_t pid, uint64_t kept)
{
    q->route = REQUESTS_TURN;
    q->arriving.turn = turn;
    q->arriving.pid = pid;
    q->arriving.kept = kept;
}

uint32_t requests_turn(const struct requests *q)
{
    return q->now;
}

uint64_t requests_kept(const struct requests *q)
{
    return q->c.running[q->now].r.kept;
}

uint32_t requests_stage(const struct requests *q)
{
    return q->c.running[q->now].r.stage;
}

int requests_was_in_line(const struct requests *q)
{
    return q->c.running[q->now].r.token != 0;
}

void requests_next_turn(struct requests *q, uint32_t turn, uint32_t stage, uint64_t kept)
{
    struct requests_running *a = &q->c.running[q->now];

    a->next_turn = turn;
    a->r.stage = stage;
    a->r.kept = kept;
}

/* 1 if the request of a is of a thread of the process pid, and not of a server for it. */
static int of_thread(const struct requests_running *a, uint32_t pid)
{
    return a->active && a->r.caller.kind != GEN_KIND_SERVER && a->r.caller.pid == pid;
}

uint32_t requests_end(struct requests *q, uint32_t pid, uint64_t mask, uint32_t kind)
{
    uint32_t i, n;

    if (pid >= GEN_MAX_TASKS)
        return 0;
    if (q->ends[pid].active)
        return TURNS_OWNER_BUSY;
    for (i = 0; i < GEN_MAX_THREADS; i++) {
        if (turns_in_line(&q->turns, PLACE(pid, i)) && q->line[PLACE(pid, i)].caller.kind != GEN_KIND_SERVER)
            forget(q, PLACE(pid, i));
    }
    /* What a server asked for the process before its end runs before the step: or it would leave
     * something of a process that has ended. A server has only tid 0. */
    for (i = 0; i < GEN_MAX_TASKS; i++) {
        uint32_t turn = q->line[PLACE(i, 0)].pid == pid ? turns_advance(&q->turns, PLACE(i, 0)) : TURNS_NONE;

        if (turn != TURNS_NONE)
            mask |= 1ull << turn;
    }
    for (i = 0; i < q->c.n_turns; i++) {
        struct requests_running *a = &q->c.running[i];

        if (of_thread(a, pid))
            a->abandoned = 1;
        if (of_thread(a, pid) || (a->active && a->r.pid == pid))
            mask |= 1ull << i;
    }
    if ((n = turns_end(&q->turns, pid, mask)) == 0)
        return 0;
    q->ends[pid].active = 1;
    q->ends[pid].what = kind;
    q->arriving.pid = pid;
    q->route = REQUESTS_END;
    return n;
}

int requests_drain(struct requests *q, uint32_t pid, uint32_t tid)
{
    struct requests_late *d = &q->drains[q->arriving.caller.pid];
    uint32_t i;
    int runs = 0;

    if (pid >= GEN_MAX_TASKS || tid >= GEN_MAX_THREADS)
        return 0;
    forget(q, PLACE(pid, tid));
    for (i = 0; i < q->c.n_turns; i++) {
        struct requests_running *a = &q->c.running[i];

        if (a->active && a->r.place == PLACE(pid, tid))
            runs = a->abandoned = 1;
    }
    if (!runs)
        return 0;
    d->active = 1;
    q->n_drains++;
    d->what = PLACE(pid, tid);
    q->route = REQUESTS_DRAIN;
    return 1;
}

/* --- Waits ------------------------------------------------------------------------------ */

void requests_wait(struct requests *q, uint64_t id)
{
    uint32_t turn = q->now;
    struct requests_running *a = &q->c.running[turn];
    int request = a->active;   /* and not a step of an end, which has no message */

    if (turns_is_complete(&q->turns, id)) {
        turns_wait(&q->turns, id);
        return;
    }
    if (request) {
        if (a->r.token == 0)
            a->r.token = save_caller(&a->r.caller);
        keep_segments(&a->r);
    }
    q->phase = REQUESTS_IDLE;
    turns_wait(&q->turns, id);
    q->now = turn;
    if (request) {
        q->phase = REQUESTS_RUNNING;
        restore_segments(&a->r.req, &a->r);
    }
}

/* --- The loop ---------------------------------------------------------------------------- */

void requests_once(struct requests *q)
{
    const struct requests_ops *ops = q->c.ops;
    const struct gen_msg *answer = q->answer;
    enum srv_received r;
    uint64_t bits = 0;

    q->answer = 0;
    r = ops->receive(!turns_pending(&q->turns), answer, &q->arriving.caller, &q->arriving.req, &bits);
    if (r == SRV_MESSAGE)
        arrive(q);
    else if (r == SRV_NOTICE)
        ops->notice(q->c.ctx, bits);
    if (!turns_pending(&q->turns))
        return;
    if (q->answer != 0) {   /* before the work of others */
        ops->answer(q->answer);
        q->answer = 0;
    }
    (void)turns_run_one(&q->turns);
}
