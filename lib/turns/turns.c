/*
 * Turns and lines. See turns.h.
 */

#include "turns.h"

#define ID_TURN_BITS 16u   /* an identifier of wait: generation << 16 | turn */

/* --- Lines --------------------------------------------------------------------------- */

static void line_append(struct turns *t, struct turns_line *l, struct turns_link *links, uint32_t i, uint32_t turn)
{
    t->in_lines++;
    links[i].next = TURNS_NONE;
    links[i].prev = l->tail;
    links[i].turn = turn;
    if (l->tail == TURNS_NONE)
        l->head = i;
    else
        links[l->tail].next = i;
    l->tail = i;
}

static void line_remove(struct turns *t, struct turns_line *l, struct turns_link *links, uint32_t i)
{
    t->in_lines--;
    if (links[i].prev == TURNS_NONE)
        l->head = links[i].next;
    else
        links[links[i].prev].next = links[i].next;
    if (links[i].next == TURNS_NONE)
        l->tail = links[i].prev;
    else
        links[links[i].next].prev = links[i].prev;
    links[i].turn = TURNS_NONE;
}

/* The links of the steps of turn: one for each owner. */
static struct turns_link *steps_of(const struct turns *t, uint32_t turn)
{
    return &t->c.steps[(uint64_t)turn * t->c.n_owners];
}

/* --- Entry --------------------------------------------------------------------------- */

void turns_init(struct turns *t, const struct turns_config *c)
{
    uint64_t i;

    if (c->n_turns == 0 || c->n_turns > TURNS_MAX || c->first_limit == 0 || c->stack_stride < c->stack_size)
        strand_fatal("turns: configuration out of range");
    t->c = *c;
    t->ready_head = t->ready_tail = TURNS_NONE;
    t->in_lines = 0;
    t->next_start = 0;
    t->resumed_last = 0;
    t->generation = t->stale = t->replaced = 0;
    for (i = 0; i < c->n_turns; i++) {
        struct turns_turn *u = &c->turns[i];

        strand_init(&u->strand, c->stacks + (i + 1) * c->stack_stride - c->stack_size, c->stack_size);
        u->ordinary.head = u->ordinary.tail = TURNS_NONE;
        u->first.head = u->first.tail = TURNS_NONE;
        u->ahead.head = u->ahead.tail = TURNS_NONE;
        u->place = u->owner = u->next_ready = TURNS_NONE;
        u->firsts = 0;
        u->suspended = 0;
        u->wait = TURNS_NO_WAIT;
        u->wait_id = 0;
    }
    for (i = 0; i < c->n_places; i++)
        c->places[i].turn = TURNS_NONE;
    for (i = 0; i < (uint64_t)c->n_turns * c->n_owners; i++)
        c->steps[i].turn = TURNS_NONE;
    for (i = 0; i < c->n_owners; i++)
        c->pending[i] = 0;
}

/* The line in which the request of place is. */
static struct turns_line *line_of(const struct turns *t, uint32_t place)
{
    struct turns_turn *u = &t->c.turns[t->c.places[place].turn];

    return t->c.places[place].ahead ? &u->ahead : &u->ordinary;
}

int turns_remove(struct turns *t, uint32_t place)
{

    if (!turns_in_line(t, place))
        return 0;
    line_remove(t, line_of(t, place), t->c.places, place);
    return 1;
}

uint32_t turns_advance(struct turns *t, uint32_t place)
{
    uint32_t turn;

    if (!turns_in_line(t, place))
        return TURNS_NONE;
    turn = t->c.places[place].turn;
    if (!t->c.places[place].ahead) {
        line_remove(t, &t->c.turns[turn].ordinary, t->c.places, place);
        line_append(t, &t->c.turns[turn].ahead, t->c.places, place, turn);
        t->c.places[place].ahead = 1;
    }
    return turn;
}

void turns_enter(struct turns *t, uint32_t turn, uint32_t place)
{
    if (turn >= t->c.n_turns || place >= t->c.n_places)
        strand_fatal("turns: turn or place out of range");
    if (turns_remove(t, place))
        t->replaced++;
    t->c.places[place].ahead = 0;
    line_append(t, &t->c.turns[turn].ordinary, t->c.places, place, turn);
}

uint32_t turns_end(struct turns *t, uint32_t owner, uint64_t mask)
{
    uint32_t i, n = 0;

    if (owner >= t->c.n_owners || (t->c.n_turns < TURNS_MAX && mask >> t->c.n_turns != 0))
        strand_fatal("turns: owner or turn out of range");
    if (t->c.pending[owner] != 0)
        return TURNS_OWNER_BUSY;
    for (i = 0; i < t->c.n_turns; i++) {
        if ((mask >> i & 1u) == 0)
            continue;
        line_append(t, &t->c.turns[i].first, steps_of(t, i), owner, i);
        n++;
    }
    t->c.pending[owner] = n;
    return n;
}

uint32_t turns_place(const struct turns *t, uint32_t turn)
{
    return turn < t->c.n_turns ? t->c.turns[turn].place : TURNS_NONE;
}

uint32_t turns_owner(const struct turns *t, uint32_t turn)
{
    return turn < t->c.n_turns ? t->c.turns[turn].owner : TURNS_NONE;
}

/* --- Execution ----------------------------------------------------------------------- */

/* The body of a strand: arg is the instance; the turn is the one of the strand that runs. */
static struct turns_turn *running(const struct turns *t, uint32_t *turn)
{
    const struct strand *s = strand_current();
    uint32_t i;

    for (i = 0; i < t->c.n_turns; i++) {
        if (&t->c.turns[i].strand == s) {
            *turn = i;
            return &t->c.turns[i];
        }
    }
    strand_fatal("turns: wait outside the stack of a turn");
}

static void body(void *arg)
{
    struct turns *t = arg;
    uint32_t turn;
    const struct turns_turn *u = running(t, &turn);

    if (u->owner != TURNS_NONE)
        t->c.ops->step(t->c.ctx, turn, u->owner);
    else
        t->c.ops->run(t->c.ctx, turn, u->place);
}

/* The strand of turn gave the processor back: it waits, or its request ended. */
static void returned(struct turns *t, uint32_t turn)
{
    struct turns_turn *u = &t->c.turns[turn];
    uint32_t place = u->place, owner = u->owner;

    if (u->strand.state == STRAND_WAITING) {
        u->suspended = 1;
        return;
    }
    /* Whoever completes it may still use what the request left. */
    if (u->wait != TURNS_NO_WAIT)
        strand_fatal("turns: a request ended without waiting for what it expected");
    u->place = u->owner = TURNS_NONE;
    if (owner == TURNS_NONE)
        t->c.ops->ended(t->c.ctx, turn, place);
    else if (--t->c.pending[owner] == 0)
        t->c.ops->steps_done(t->c.ctx, owner);
}

/* Who gets turn, which is free: the only rule of admission. 0 if the line is empty. */
static int admit(struct turns *t, uint32_t turn)
{
    struct turns_turn *u = &t->c.turns[turn];
    int ordinary = u->ordinary.head != TURNS_NONE;
    int first = (u->ahead.head != TURNS_NONE || u->first.head != TURNS_NONE) &&
                !(ordinary && u->firsts >= t->c.first_limit);

    if (!first && !ordinary)
        return 0;
    u->firsts = first && ordinary ? u->firsts + 1 : 0;
    if (first && u->ahead.head == TURNS_NONE) {
        u->owner = u->first.head;
        line_remove(t, &u->first, steps_of(t, turn), u->owner);
        return 1;
    }
    u->place = first ? u->ahead.head : u->ordinary.head;
    line_remove(t, first ? &u->ahead : &u->ordinary, t->c.places, u->place);
    t->c.ops->begin(t->c.ctx, turn, u->place);
    return 1;
}

/* Goes on with the request that became ready first. 0 if there is none. */
static int resume_one(struct turns *t)
{
    uint32_t turn = t->ready_head;
    struct turns_turn *u;

    if (turn == TURNS_NONE)
        return 0;
    u = &t->c.turns[turn];
    t->ready_head = u->next_ready;
    if (t->ready_head == TURNS_NONE)
        t->ready_tail = TURNS_NONE;
    u->next_ready = TURNS_NONE;
    u->suspended = 0;
    strand_resume(&u->strand);
    returned(t, turn);
    return 1;
}

/* Begins the next request of a free turn, one turn after another. 0 if there is none. */
static int start_one(struct turns *t)
{
    uint32_t i;

    for (i = 0; i < t->c.n_turns; i++) {
        uint32_t turn = (t->next_start + i) % t->c.n_turns;
        struct turns_turn *u = &t->c.turns[turn];

        if (u->place != TURNS_NONE || u->owner != TURNS_NONE || !admit(t, turn))
            continue;
        t->next_start = (turn + 1) % t->c.n_turns;
        strand_start(&u->strand, body, t);
        returned(t, turn);
        return 1;
    }
    return 0;
}

int turns_run_now(struct turns *t, uint32_t turn, uint32_t place)
{
    struct turns_turn *u;

    if (turn >= t->c.n_turns || place >= t->c.n_places)
        strand_fatal("turns: turn or place out of range");
    if (strand_current() != 0)
        strand_fatal("turns: run outside the main stack");
    u = &t->c.turns[turn];
    if (u->place != TURNS_NONE || u->owner != TURNS_NONE || turns_pending(t) || (t->in_lines != 0 && turns_in_line(t, place)))
        return 0;
    u->place = place;
    u->firsts = 0;
    t->resumed_last = 0;
    t->next_start = (turn + 1) % t->c.n_turns;
    strand_start(&u->strand, body, t);
    returned(t, turn);
    return 1;
}

int turns_run_one(struct turns *t)
{
    if (strand_current() != 0)
        strand_fatal("turns: run outside the main stack");
    if (!t->resumed_last && resume_one(t)) {
        t->resumed_last = 1;
        return 1;
    }
    t->resumed_last = 0;
    return start_one(t) || resume_one(t);
}

/* --- Waits --------------------------------------------------------------------------- */

uint64_t turns_expect(struct turns *t)
{
    uint32_t turn;
    struct turns_turn *u = running(t, &turn);

    if (u->wait != TURNS_NO_WAIT)
        strand_fatal("turns: two waits at the same time");
    u->wait = TURNS_EXPECTED;
    u->wait_id = ++t->generation << ID_TURN_BITS | turn;
    return u->wait_id;
}

void turns_wait(struct turns *t, uint64_t id)
{
    uint32_t turn;
    struct turns_turn *u = running(t, &turn);

    if (u->wait == TURNS_NO_WAIT || u->wait_id != id)
        strand_fatal("turns: wait for something that was not expected");
    if (u->wait == TURNS_EXPECTED)
        strand_wait();
    u->wait = TURNS_NO_WAIT;
}

int turns_complete(struct turns *t, uint64_t id)
{
    uint32_t turn = (uint32_t)(id & ((1u << ID_TURN_BITS) - 1u));
    struct turns_turn *u;

    if (turn >= t->c.n_turns || t->c.turns[turn].wait != TURNS_EXPECTED || t->c.turns[turn].wait_id != id) {
        t->stale++;
        return 0;
    }
    u = &t->c.turns[turn];
    u->wait = TURNS_COMPLETE;
    if (!u->suspended)
        return 1;   /* before its turns_wait: it does not suspend */
    if (t->ready_tail == TURNS_NONE)
        t->ready_head = turn;
    else
        t->c.turns[t->ready_tail].next_ready = turn;
    t->ready_tail = turn;
    return 1;
}

int turns_pending(const struct turns *t)
{
    uint32_t i;

    if (t->ready_head != TURNS_NONE)
        return 1;
    if (t->in_lines == 0)
        return 0;
    for (i = 0; i < t->c.n_turns; i++) {
        const struct turns_turn *u = &t->c.turns[i];

        if (u->place == TURNS_NONE && u->owner == TURNS_NONE &&
            (u->ordinary.head != TURNS_NONE || u->first.head != TURNS_NONE || u->ahead.head != TURNS_NONE))
            return 1;
    }
    return 0;
}

int turns_in_line(const struct turns *t, uint32_t place)
{
    return place < t->c.n_places && t->c.places[place].turn != TURNS_NONE;
}

int turns_is_complete(const struct turns *t, uint64_t id)
{
    uint32_t turn;
    const struct turns_turn *u = running(t, &turn);

    return u->wait == TURNS_COMPLETE && u->wait_id == id;
}

int turns_idle(const struct turns *t)
{
    uint32_t i;

    for (i = 0; i < t->c.n_turns; i++) {
        const struct turns_turn *u = &t->c.turns[i];

        if (u->place != TURNS_NONE || u->owner != TURNS_NONE || u->ordinary.head != TURNS_NONE ||
            u->first.head != TURNS_NONE || u->ahead.head != TURNS_NONE)
            return 0;
    }
    return 1;
}

uint64_t turns_stack_used(const struct turns *t, uint32_t turn)
{
    return strand_stack_used(&t->c.turns[turn].strand);
}
