/*
 * Host tests of lib/turns/turns.c (Spec SR, R1; D-358): tests 4 (saturation), 5
 * (stacks) and 8 (lines) of section 6, for what belongs to the library, an endless
 * series of ends, and a random run against a model.
 */

#include "common.h"

int prueba_fallas;
int prueba_checks;

#define TURNS 4u
#define OWNERS 64u
#define THREADS 16u
#define PLACES (OWNERS * THREADS)          /* the 1024 of the spec */
#define LIMIT 4u
#define PLACE(owner, thread) ((owner) * THREADS + (thread))

static uint8_t *stacks;
static struct turns t;
static struct turns_turn turn_of[TURNS];
static struct turns_link places[PLACES], steps[TURNS * OWNERS];
static uint32_t pending[OWNERS];

/* What the requests do: how many waits, and the identifier that each turn expects. */
static uint32_t waits_of_place[PLACES], waits_of_step;
static uint64_t expected[TURNS];
static int complete_early;                 /* the block is ready on submit: the port driver */

/* What happened, in order. */
struct event {
    char what;                             /* b, r (end of run), e, s (end of step), d */
    uint32_t turn, who;
};
static struct event ev[8192];
static uint32_t n_ev;
static uint32_t message[PLACES], copied[TURNS];   /* the content of a request, copied on begin */
static uint32_t running_in[TURNS];

static void event(char what, uint32_t turn, uint32_t who)
{
    if (n_ev < sizeof ev / sizeof ev[0]) {
        ev[n_ev].what = what;
        ev[n_ev].turn = turn;
        ev[n_ev].who = who;
    }
    n_ev++;
}

static void block(uint32_t turn)
{
    uint64_t id = turns_expect(&t);

    expected[turn] = id;
    if (complete_early)
        CHECK_EQ(turns_complete(&t, id), 1);
    turns_wait(&t, id);
    expected[turn] = 0;
}

static void op_begin(void *ctx, uint32_t turn, uint32_t place)
{
    CHECK_EQ(ctx == &t, 1);
    CHECK_EQ(strand_current() == 0, 1);
    copied[turn] = message[place];
    event('b', turn, place);
}

static void op_run(void *ctx, uint32_t turn, uint32_t place)
{
    volatile uint32_t mine = copied[turn];
    uint32_t i;

    (void)ctx;
    CHECK_EQ(running_in[turn]++, 0);       /* one request in each turn */
    for (i = waits_of_place[place]; i > 0; i--)
        block(turn);
    CHECK_EQ(mine, copied[turn]);          /* its data are still its own after the waits */
    running_in[turn]--;
    event('r', turn, place);
}

static void op_ended(void *ctx, uint32_t turn, uint32_t place)
{
    (void)ctx;
    CHECK_EQ(strand_current() == 0, 1);
    CHECK_EQ(turns_place(&t, turn), TURNS_NONE);
    event('e', turn, place);
}

static void op_step(void *ctx, uint32_t turn, uint32_t owner)
{
    uint32_t i;

    (void)ctx;
    CHECK_EQ(turns_owner(&t, turn), owner);
    CHECK_EQ(running_in[turn]++, 0);
    for (i = waits_of_step; i > 0; i--)
        block(turn);
    running_in[turn]--;
    event('s', turn, owner);
}

static void op_done(void *ctx, uint32_t owner)
{
    (void)ctx;
    CHECK_EQ(strand_current() == 0, 1);
    event('d', 0, owner);
}

static const struct turns_ops ops = { op_begin, op_run, op_ended, op_step, op_done };

static void prepare(uint32_t limit)
{
    const struct turns_config c = {
        .ops = &ops, .ctx = &t, .n_turns = TURNS, .n_places = PLACES, .n_owners = OWNERS, .first_limit = limit,
        .turns = turn_of, .places = places, .steps = steps, .pending = pending,
        .stacks = stacks, .stack_size = STACK_SIZE, .stack_stride = STACK_STRIDE,
    };
    uint32_t i;

    turns_init(&t, &c);
    for (i = 0; i < PLACES; i++) {
        waits_of_place[i] = 0;
        message[i] = 0x1000000u + i;
    }
    memset(expected, 0, sizeof expected);
    memset(running_in, 0, sizeof running_in);
    waits_of_step = 0;
    complete_early = 0;
    n_ev = 0;
}

/* Without completing anything: what the loop of the server does until it sleeps. */
static void run(void)
{
    while (turns_run_one(&t))
        ;
}

static void complete(uint32_t turn)
{
    CHECK_EQ(expected[turn] != 0, 1);
    CHECK_EQ(turns_complete(&t, expected[turn]), 1);
}

/* Completes and runs until nothing is left. */
static void finish(void)
{
    uint32_t i, more = 1;

    while (more) {
        run();
        for (i = more = 0; i < TURNS; i++) {
            if (expected[i] != 0) {
                complete(i);
                more = 1;
            }
        }
    }
}

/* Index of the event (what, turn, who) from the position from, or n_ev. */
static uint32_t when(char what, uint32_t turn, uint32_t who)
{
    uint32_t i;

    for (i = 0; i < n_ev && !(ev[i].what == what && ev[i].turn == turn && ev[i].who == who); i++)
        ;
    return i;
}

/* --- Order ------------------------------------------------------------------------------ */

static void arrival_order(void)
{
    uint32_t i;

    prepare(LIMIT);
    for (i = 0; i < 10; i++)
        turns_enter(&t, 0, PLACE(5, 9 - i));
    for (i = 0; i < 10; i++)
        waits_of_place[PLACE(5, i)] = i % 3;
    finish();
    for (i = 0; i + 1 < 10; i++)
        CHECK_EQ(when('e', 0, PLACE(5, 9 - i)) < when('b', 0, PLACE(5, 8 - i)), 1);
    CHECK_EQ(turns_idle(&t), 1);
}

/* A turn that waits does not stop the others, and they continue in the order of completion. */
static void independent_turns(void)
{
    uint32_t i;

    prepare(LIMIT);
    for (i = 0; i < TURNS; i++) {
        waits_of_place[PLACE(i + 1, 1)] = 1;
        turns_enter(&t, i, PLACE(i + 1, 1));
    }
    turns_enter(&t, 0, PLACE(9, 1));
    run();
    CHECK_EQ(n_ev, TURNS);                 /* all began, and nobody ended */
    complete(2);
    complete(0);
    complete(3);
    run();
    CHECK_EQ(when('e', 2, PLACE(3, 1)) < when('e', 0, PLACE(1, 1)), 1);
    CHECK_EQ(when('e', 0, PLACE(1, 1)) < when('e', 3, PLACE(4, 1)), 1);
    CHECK_EQ(when('e', 0, PLACE(9, 1)) < n_ev, 1);
    CHECK_EQ(when('e', 1, PLACE(2, 1)), n_ev);
    CHECK_EQ(turns_place(&t, 1), PLACE(2, 1));
    complete(1);
    run();
    CHECK_EQ(turns_idle(&t), 1);
}

/* The port driver: the block is ready on return, so nobody is suspended nor waits in line. */
static void ready_on_return(void)
{
    prepare(LIMIT);
    complete_early = 1;
    waits_of_place[PLACE(1, 1)] = 50;
    turns_enter(&t, 1, PLACE(1, 1));
    CHECK_EQ(turns_run_one(&t), 1);
    CHECK_EQ(when('e', 1, PLACE(1, 1)) < n_ev, 1);
    CHECK_EQ(turns_run_one(&t), 0);
}

/* --- Ends ------------------------------------------------------------------------------- */

/* A step goes before the ordinary requests, after the running one, and in its turns only. */
static void end_goes_first(void)
{
    prepare(LIMIT);
    waits_of_place[PLACE(1, 1)] = 1;
    turns_enter(&t, 0, PLACE(1, 1));       /* running */
    run();
    turns_enter(&t, 0, PLACE(2, 1));
    turns_enter(&t, 0, PLACE(3, 1));
    turns_enter(&t, 2, PLACE(4, 1));
    CHECK_EQ(turns_end(&t, 3, 1u << 0 | 1u << 2), 2);
    CHECK_EQ(turns_end(&t, 3, 1u << 1), TURNS_OWNER_BUSY);
    CHECK_EQ(turns_end(&t, 5, 1u << 0), 1);
    run();
    CHECK_EQ(when('s', 2, 3) < when('b', 2, PLACE(4, 1)), 1);
    CHECK_EQ(when('s', 0, 3), n_ev);       /* the running request is not interrupted */
    CHECK_EQ(when('d', 0, 3), n_ev);
    CHECK_EQ(turns_remove(&t, PLACE(3, 1)), 1);
    complete(0);
    run();
    CHECK_EQ(when('e', 0, PLACE(1, 1)) < when('s', 0, 3), 1);
    CHECK_EQ(when('s', 0, 3) < when('s', 0, 5), 1);
    CHECK_EQ(when('s', 0, 5) < when('b', 0, PLACE(2, 1)), 1);
    CHECK_EQ(when('d', 0, 3) < n_ev && when('d', 0, 5) < n_ev, 1);
    CHECK_EQ(when('b', 0, PLACE(3, 1)), n_ev);
    CHECK_EQ(turns_end(&t, 3, 0), 0);      /* free again; nothing to wait for */
    CHECK_EQ(turns_idle(&t), 1);
}

/*
 * A request that arrived before an end, and that the end must find done, goes before its
 * step; the rest of the line stays behind. It counts in the limit as a step, so ends that
 * bring requests ahead do not starve the others either.
 */
static void ahead_of_the_end(void)
{
    uint32_t i, n;

    prepare(LIMIT);
    turns_enter(&t, 0, PLACE(1, 1));
    turns_enter(&t, 0, PLACE(2, 1));
    turns_enter(&t, 0, PLACE(3, 1));
    CHECK_EQ(turns_advance(&t, PLACE(9, 9)), TURNS_NONE);
    CHECK_EQ(turns_advance(&t, PLACE(3, 1)), 0);
    CHECK_EQ(turns_advance(&t, PLACE(3, 1)), 0);
    turns_end(&t, 3, 1);
    run();
    CHECK_EQ(when('b', 0, PLACE(3, 1)) < when('s', 0, 3), 1);
    CHECK_EQ(when('s', 0, 3) < when('b', 0, PLACE(1, 1)), 1);
    CHECK_EQ(when('b', 0, PLACE(1, 1)) < when('b', 0, PLACE(2, 1)), 1);
    CHECK_EQ(turns_idle(&t), 1);

    turns_enter(&t, 1, PLACE(1, 1));
    turns_advance(&t, PLACE(1, 1));
    CHECK_EQ(turns_pending(&t), 1);
    CHECK_EQ(turns_remove(&t, PLACE(1, 1)), 1);
    CHECK_EQ(turns_pending(&t), 0);
    CHECK_EQ(turns_idle(&t), 1);

    prepare(LIMIT);
    turns_enter(&t, 0, PLACE(20, 1));
    for (i = 0; i < 2 * LIMIT; i++) {
        turns_enter(&t, 0, PLACE(i, 1));
        turns_advance(&t, PLACE(i, 1));
        turns_end(&t, i, 1);
    }
    for (n = 0; when('b', 0, PLACE(20, 1)) == n_ev; n++)
        turns_run_one(&t);
    CHECK_EQ(n, LIMIT + 1);
    run();
    CHECK_EQ(turns_idle(&t), 1);
}

/* The two volumes of an end go on at the same time: a busy one does not hold the other. */
static void end_in_two_turns(void)
{
    prepare(LIMIT);
    waits_of_step = 1;
    CHECK_EQ(turns_end(&t, 7, 3), 2);
    run();
    CHECK_EQ(turns_owner(&t, 0), 7);
    CHECK_EQ(turns_owner(&t, 1), 7);
    complete(1);
    run();
    CHECK_EQ(when('s', 1, 7) < n_ev, 1);
    CHECK_EQ(when('d', 0, 7), n_ev);
    complete(0);
    run();
    CHECK_EQ(when('d', 0, 7), n_ev - 1);
}

/*
 * An endless series of ends: a new one arrives before each start. An ordinary request
 * in position k of the line begins after k × (limit + 1) starts at most. The control,
 * with a limit that is never reached, shows that without it nobody would pass.
 */
static uint32_t starts_until(uint32_t limit, uint32_t k, uint32_t max)
{
    uint32_t i, owner = 0;

    prepare(limit);
    for (i = 0; i <= k; i++)
        turns_enter(&t, 0, PLACE(63, i));
    turns_end(&t, owner++, 1);
    for (i = 0; i < max && when('b', 0, PLACE(63, k)) == n_ev; i++) {
        CHECK_EQ(turns_end(&t, owner, 1), 1);
        owner = (owner + 1) % 32;
        n_ev = when('b', 0, PLACE(63, k)) < n_ev ? n_ev : 0;
        CHECK_EQ(turns_run_one(&t), 1);
    }
    return i;
}

static void endless_ends(void)
{
    uint32_t k;

    /* 31 ends are pending at most here, so the series stops before it repeats an owner. */
    for (k = 0; k < 5; k++)
        CHECK_EQ(starts_until(LIMIT, k, 100), (k + 1) * (LIMIT + 1));
    CHECK_EQ(starts_until(1, 3, 100), 8);
    CHECK_EQ(starts_until(1000000, 0, 30), 30);
}

/* A disk that completes before each step of the loop does not stop who can begin, nor the reverse. */
static void ready_and_starts(void)
{
    uint32_t i, k, begun, resumed;

    prepare(LIMIT);
    for (i = 0; i < 2; i++) {
        waits_of_place[PLACE(1, i)] = 1000;
        turns_enter(&t, i, PLACE(1, i));
        run();
    }
    for (i = begun = resumed = 0; i < 400; i++) {
        uint64_t before[2] = { expected[0], expected[1] };

        turns_enter(&t, 2 + i % 2, PLACE(2, i % 2));   /* always work to begin in the turns 2 and 3 */
        for (k = 0; k < 2; k++) {
            if (turn_of[k].wait == TURNS_EXPECTED)
                complete(k);
        }
        n_ev = 0;
        CHECK_EQ(turns_run_one(&t), 1);
        begun += n_ev > 0 && ev[0].what == 'b';
        resumed += expected[0] != before[0] || expected[1] != before[1];
    }
    CHECK_EQ(begun, 200);
    CHECK_EQ(resumed, 200);
    finish();
    CHECK_EQ(turns_idle(&t), 1);
}

/* Without ordinary requests in line, the ends do not use up the limit. */
static void limit_counts_waits(void)
{
    uint32_t i;

    prepare(2);
    for (i = 0; i < 6; i++)
        turns_end(&t, i, 1);
    for (i = 0; i < 4; i++)
        turns_run_one(&t);
    turns_enter(&t, 0, PLACE(9, 1));
    turns_end(&t, 6, 1);
    finish();
    CHECK_EQ(when('s', 0, 5) < when('b', 0, PLACE(9, 1)), 1);
    CHECK_EQ(when('b', 0, PLACE(9, 1)) < when('s', 0, 6), 1);
}

/* --- Saturation -------------------------------------------------------------------------- */

/* Every place in line, every turn suspended and every end asked; then all of it returns. */
static void saturation(void)
{
    uint32_t i, j, round, ended;

    for (round = 0; round < 3; round++) {
        prepare(LIMIT);
        for (i = 0; i < PLACES; i++) {
            waits_of_place[i] = 1 + i % 2;
            turns_enter(&t, i % TURNS, i);
        }
        waits_of_step = 1;
        run();
        for (i = 0; i < TURNS; i++)
            CHECK_EQ(turns_place(&t, i) != TURNS_NONE, 1);
        for (i = 0; i < OWNERS; i++)
            CHECK_EQ(turns_end(&t, i, 0xF), TURNS);
        /* Round 1: also every request that still waits in line is removed, as the ends do. */
        for (i = 0; round == 1 && i < PLACES; i++)
            turns_remove(&t, i);
        /* Round 2: every caller comes again; the old ones give their place. */
        for (i = 0; round == 2 && i < PLACES; i++)
            turns_enter(&t, (i + 1) % TURNS, i);
        CHECK_EQ(t.replaced, round == 2 ? PLACES - TURNS : 0);
        finish();
        CHECK_EQ(turns_idle(&t), 1);
        for (i = ended = j = 0; i < n_ev; i++) {
            ended += ev[i].what == 'e';
            j += ev[i].what == 'd';
        }
        CHECK_EQ(ended, round == 0 ? PLACES : round == 1 ? TURNS : PLACES + TURNS);
        CHECK_EQ(j, OWNERS);
        for (i = 0; i < PLACES; i++)
            CHECK_EQ(places[i].turn, TURNS_NONE);
        for (i = 0; i < TURNS * OWNERS; i++)
            CHECK_EQ(steps[i].turn, TURNS_NONE);
        for (i = 0; i < OWNERS; i++)
            CHECK_EQ(pending[i], 0);
        CHECK_EQ(t.stale, 0);
    }
}

/* --- Stacks ------------------------------------------------------------------------------- */

/* With every turn but one suspended, the free one serves, and the main stack attends the rest. */
static void others_go_on(void)
{
    uint32_t i;

    prepare(LIMIT);
    for (i = 0; i < 3; i++) {
        waits_of_place[PLACE(1, i)] = 1;
        turns_enter(&t, i, PLACE(1, i));
        turns_enter(&t, i, PLACE(2, i));
    }
    run();
    for (i = 0; i < 500; i++) {
        turns_enter(&t, 3, PLACE(3, 1));   /* ram */
        CHECK_EQ(turns_run_one(&t), 1);
        CHECK_EQ(turns_remove(&t, PLACE(2, i % 3)), i < 3);
        CHECK_EQ(turns_end(&t, 4, 1u << 3), 1);
        run();
    }
    CHECK_EQ(turns_place(&t, 0), PLACE(1, 0));
    finish();
    CHECK_EQ(turns_idle(&t), 1);
    for (i = 0; i < TURNS; i++)
        CHECK_EQ(turns_stack_used(&t, i) > 0 && turns_stack_used(&t, i) < STACK_SIZE / 2, 1);
}

/* An identifier of before, repeated or invented changes nothing. */
static void late_completions(void)
{
    uint64_t old;

    prepare(LIMIT);
    waits_of_place[PLACE(1, 1)] = 2;
    turns_enter(&t, 1, PLACE(1, 1));
    run();
    old = expected[1];
    CHECK_EQ(turns_complete(&t, old), 1);
    CHECK_EQ(turns_complete(&t, old), 0);  /* repeated */
    run();
    CHECK_EQ(turns_complete(&t, old), 0);  /* the next wait of the same request */
    CHECK_EQ(turns_complete(&t, expected[1] ^ 1), 0);
    CHECK_EQ(turns_complete(&t, ~0ull), 0);
    CHECK_EQ(turns_complete(&t, 0), 0);
    CHECK_EQ(turns_run_one(&t), 0);        /* nobody woke up */
    CHECK_EQ(t.stale, 5);
    complete(1);
    run();
    CHECK_EQ(turns_complete(&t, old), 0);
    CHECK_EQ(turns_idle(&t), 1);
}

/* The short path: only for a free turn with nothing else to do, and then as a request that enters the line. */
static void run_now(void)
{
    prepare(LIMIT);
    copied[1] = 7;
    CHECK_EQ(turns_run_now(&t, 1, PLACE(1, 1)), 1);
    CHECK_EQ(n_ev, 2);                     /* without begin */
    CHECK_EQ(ev[0].what, 'r');
    CHECK_EQ(ev[1].what, 'e');
    CHECK_EQ(turns_idle(&t), 1);

    waits_of_place[PLACE(1, 1)] = 1;
    CHECK_EQ(turns_run_now(&t, 1, PLACE(1, 1)), 1);
    CHECK_EQ(turns_place(&t, 1), PLACE(1, 1));
    CHECK_EQ(turns_run_now(&t, 1, PLACE(2, 1)), 0);   /* the turn is taken */
    CHECK_EQ(turns_run_now(&t, 2, PLACE(2, 1)), 1);   /* another is free */
    turns_enter(&t, 1, PLACE(3, 1));       /* it waits for its turn: there is nothing to do yet */
    CHECK_EQ(turns_pending(&t), 0);
    CHECK_EQ(turns_run_now(&t, 2, PLACE(3, 1)), 0);   /* a caller that is in a line */
    CHECK_EQ(turns_run_now(&t, 2, PLACE(4, 1)), 1);
    CHECK_EQ(turns_end(&t, 5, 1u << 3), 1);
    CHECK_EQ(turns_run_now(&t, 2, PLACE(4, 1)), 0);   /* a step can begin */
    CHECK_EQ(turns_run_one(&t), 1);
    complete(1);
    CHECK_EQ(turns_run_now(&t, 2, PLACE(4, 1)), 0);   /* one is ready */
    run();
    CHECK_EQ(turns_idle(&t), 1);
    CHECK_EQ(t.in_lines, 0);
}

static void bad_run(void *ctx, uint32_t turn, uint32_t place)
{
    (void)ctx;
    (void)turn;
    if (place == 0) {
        turns_expect(&t);                  /* ends without waiting: a buffer would be lent */
    } else if (place == 1) {
        turns_expect(&t);
        turns_expect(&t);
    } else if (place == 2) {
        turns_wait(&t, turns_expect(&t) + 0x10000);
    } else {
        turns_run_one(&t);
    }
}

static const struct turns_ops bad_ops = { op_begin, bad_run, op_ended, op_step, op_done };

static void bad(uint32_t place)
{
    t.c.ops = &bad_ops;
    turns_enter(&t, 0, place);
    run();
}

static void die_left(void) { bad(0); }
static void die_two(void) { bad(1); }
static void die_other(void) { bad(2); }
static void die_nested(void) { bad(3); }
static void die_expect(void) { turns_expect(&t); }
static void die_wait(void) { turns_wait(&t, 1); }
static void die_place(void) { turns_enter(&t, 0, PLACES); }
static void die_turn(void) { turns_end(&t, 0, 1u << TURNS); }

static void misuse(void)
{
    prepare(LIMIT);
    CHECK_DIES(die_left, "without waiting");
    CHECK_DIES(die_two, "two waits");
    CHECK_DIES(die_other, "not expected");
    CHECK_DIES(die_nested, "outside the main stack");
    CHECK_DIES(die_expect, "outside the stack of a turn");
    CHECK_DIES(die_wait, "outside the stack of a turn");
    CHECK_DIES(die_place, "out of range");
    CHECK_DIES(die_turn, "out of range");
}

/* --- Random run against a model ------------------------------------------------------------ */

static uint64_t seed;

static uint32_t rnd(uint32_t n)
{
    seed = seed * 6364136223846793005ull + 1442695040888963407ull;
    return (uint32_t)(seed >> 33) % n;
}

/* The model: each line is two plain arrays, and the rule of admission is written apart. */
struct model {
    uint32_t ordinary[PLACES], n_ordinary, first[OWNERS], n_first, passed;
};
static struct model model[TURNS];

static void take(uint32_t *a, uint32_t *n, uint32_t i)
{
    memmove(&a[i], &a[i + 1], (*n - i - 1) * sizeof a[0]);
    (*n)--;
}

static int model_remove(uint32_t place)
{
    uint32_t i, j;

    for (i = 0; i < TURNS; i++) {
        for (j = 0; j < model[i].n_ordinary; j++) {
            if (model[i].ordinary[j] == place) {
                take(model[i].ordinary, &model[i].n_ordinary, j);
                return 1;
            }
        }
    }
    return 0;
}

/* The start that the events tell must be the one of the model. */
static void model_start(uint32_t turn, int is_step, uint32_t who)
{
    struct model *m = &model[turn];
    int step = m->n_first > 0 && (m->n_ordinary == 0 || m->passed < LIMIT);

    CHECK_EQ(is_step, step);
    if (step) {
        CHECK_EQ(who, m->first[0]);
        m->passed = m->n_ordinary > 0 ? m->passed + 1 : 0;
        take(m->first, &m->n_first, 0);
    } else {
        CHECK_EQ(m->n_ordinary > 0, 1);
        CHECK_EQ(who, m->ordinary[0]);
        m->passed = 0;
        take(m->ordinary, &m->n_ordinary, 0);
    }
}

static void random_run(void)
{
    uint32_t s, i, k, busy[TURNS];

    for (s = 1; s <= 40; s++) {
        prepare(LIMIT);
        memset(model, 0, sizeof model);
        seed = s;
        waits_of_step = s % 2;
        for (i = 0; i < 3000; i++) {
            uint32_t turn = rnd(TURNS), place = PLACE(rnd(12), rnd(4)), owner = rnd(12);

            for (k = 0; k < TURNS; k++)
                busy[k] = turns_place(&t, k) != TURNS_NONE || turns_owner(&t, k) != TURNS_NONE;
            switch (rnd(6)) {
            case 0:
            case 1:
                waits_of_place[place] = rnd(3);
                model_remove(place);
                turns_enter(&t, turn, place);
                model[turn].ordinary[model[turn].n_ordinary++] = place;
                break;
            case 2:
                CHECK_EQ(turns_remove(&t, place), model_remove(place));
                break;
            case 3: {
                uint64_t mask = rnd(1u << TURNS);

                if (pending[owner] != 0) {
                    CHECK_EQ(turns_end(&t, owner, mask), TURNS_OWNER_BUSY);
                    break;
                }
                CHECK_EQ(turns_end(&t, owner, mask), (uint32_t)__builtin_popcountll(mask));
                for (k = 0; k < TURNS; k++) {
                    if (mask >> k & 1u)
                        model[k].first[model[k].n_first++] = owner;
                }
                break;
            }
            case 4:
                if (expected[turn] != 0 && turn_of[turn].wait == TURNS_EXPECTED)
                    complete(turn);
                break;
            default:
                n_ev = 0;
                if (!turns_run_one(&t)) {
                    for (k = 0; k < TURNS; k++)
                        CHECK_EQ(busy[k] || (model[k].n_first == 0 && model[k].n_ordinary == 0), 1);
                    break;
                }
                for (k = 0; k < TURNS; k++) {
                    if (busy[k])
                        continue;
                    /* A turn that was free and began: suspended now, or in the events. */
                    if (turns_owner(&t, k) != TURNS_NONE)
                        model_start(k, 1, turns_owner(&t, k));
                    else if (n_ev > 0 && ev[0].what == 'b' && ev[0].turn == k)
                        model_start(k, 0, ev[0].who);
                    else if (n_ev > 0 && ev[0].what == 's' && ev[0].turn == k)
                        model_start(k, 1, ev[0].who);
                }
                break;
            }
        }
        finish();
        CHECK_EQ(turns_idle(&t), 1);
        for (i = 0; i < 12; i++)
            CHECK_EQ(pending[i], 0);
    }
}

int main(void)
{
    stacks = stacks_new(TURNS, STACK_SIZE, STACK_STRIDE);
    PRUEBA(arrival_order);
    PRUEBA(independent_turns);
    PRUEBA(ready_on_return);
    PRUEBA(end_goes_first);
    PRUEBA(ahead_of_the_end);
    PRUEBA(end_in_two_turns);
    PRUEBA(endless_ends);
    PRUEBA(ready_and_starts);
    PRUEBA(limit_counts_waits);
    PRUEBA(saturation);
    PRUEBA(others_go_on);
    PRUEBA(late_completions);
    PRUEBA(run_now);
    PRUEBA(misuse);
    PRUEBA(random_run);
    return PRUEBA_FIN();
}
