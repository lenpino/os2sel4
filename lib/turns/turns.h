/*
 * Turns and lines (Spec SR, 3.1, 3.4 and 3.5; D-358). A turn belongs to a volume in
 * files and to a process in objects. One request has it at a time, and runs on the
 * stack of the turn; the others wait in its line. Portable C, without seL4, IPC or
 * messages: the server gives the storage and the functions of struct turns_ops.
 *
 * Two classes in each line. First the steps of the end of an owner (a process),
 * then the ordinary requests, each class in order of arrival. After first_limit
 * steps in a row with an ordinary request in line, one ordinary request goes, so an
 * endless series of ends does not starve the others.
 *
 * Places. An ordinary request has the place of its caller, which has at most one
 * call in progress; a step has the place of its owner in its turn. So no line can
 * overflow, and nothing here fails for lack of room. The place of a request is
 * free again when it begins: ops->begin copies what it needs.
 *
 * Everything runs on one thread. Only ops->run and ops->step run on the stack of a
 * turn, and only they may wait; every other function is of the main stack.
 */

#pragma once

#include <stdint.h>

#include "strand.h"

#define TURNS_MAX 64u               /* bits of the mask of turns_end */
#define TURNS_NONE 0xFFFFFFFFu
#define TURNS_OWNER_BUSY 0xFFFFFFFFu   /* turns_end: the end of that owner is in progress */

struct turns_ops {
    /* Main stack: the request of place begins with turn. After it, place is free. */
    void (*begin)(void *ctx, uint32_t turn, uint32_t place);
    /* Stack of the turn: the request. It may wait (turns_wait). */
    void (*run)(void *ctx, uint32_t turn, uint32_t place);
    /* Main stack: it ended, and the turn is free. */
    void (*ended)(void *ctx, uint32_t turn, uint32_t place);
    /* Stack of the turn: the part of the end of owner in this turn. It may wait. */
    void (*step)(void *ctx, uint32_t turn, uint32_t owner);
    /* Main stack: the last step of turns_end(owner) ended. */
    void (*steps_done)(void *ctx, uint32_t owner);
};

/* Double link of a line; the ends are TURNS_NONE. */
struct turns_link {
    uint32_t next, prev;
    uint32_t turn;                  /* the turn of the line it is in, or TURNS_NONE */
    uint32_t ahead;                 /* of a request: it is in the line ahead (turns_advance) */
};

struct turns_line {
    uint32_t head, tail;
};

enum turns_wait_state {
    TURNS_NO_WAIT = 0,
    TURNS_EXPECTED,                 /* an identifier was given and has not completed */
    TURNS_COMPLETE,                 /* it completed before turns_wait */
};

struct turns_turn {
    struct strand strand;
    struct turns_line ordinary, first;
    struct turns_line ahead;        /* requests of the first class, which go before its steps */
    uint32_t place;                 /* request that has the turn, or TURNS_NONE */
    uint32_t owner;                 /* owner of the step that has the turn, or TURNS_NONE */
    uint32_t firsts;                /* starts of the first class in a row with an ordinary request in line */
    uint32_t next_ready;
    int suspended;
    enum turns_wait_state wait;
    uint64_t wait_id;
};

struct turns_config {
    const struct turns_ops *ops;
    void *ctx;
    uint32_t n_turns, n_places, n_owners;
    uint32_t first_limit;           /* at least 1 */
    struct turns_turn *turns;       /* n_turns */
    struct turns_link *places;      /* n_places */
    struct turns_link *steps;       /* n_turns × n_owners */
    uint32_t *pending;              /* n_owners: steps that remain */
    uint8_t *stacks;                /* end of the stack of turn i: stacks + (i + 1) × stack_stride */
    uint64_t stack_size, stack_stride;
};

struct turns {
    struct turns_config c;
    uint32_t in_lines;              /* requests and steps in some line */
    uint32_t ready_head, ready_tail;
    uint32_t next_start;            /* where the search of a turn to begin goes on */
    int resumed_last;               /* the last piece of work was one that was ready */
    uint64_t generation;            /* of the last identifier of wait */
    uint64_t stale;                 /* completions of another generation, ignored */
    uint64_t replaced;              /* requests in line of a caller that came again */
};

void turns_init(struct turns *t, const struct turns_config *c);

/*
 * The request of place enters the line of turn. If place was still in a line, its
 * caller was stopped: the old request is removed and counted.
 */
void turns_enter(struct turns *t, uint32_t turn, uint32_t place);

/* Removes the request of place from its line. 0 if it is in none: it never came or it began. */
int turns_remove(struct turns *t, uint32_t place);

/*
 * The end of owner: one step in the first class of every turn of mask. Returns how
 * many (0: nothing to wait for, and steps_done is not called), or
 * TURNS_OWNER_BUSY, which changes nothing.
 */
uint32_t turns_end(struct turns *t, uint32_t owner, uint64_t mask);

/*
 * The request of place, which is in line, goes to the first class, before every step
 * of its turn: an end that arrived after it must find what it does. Returns its turn, or
 * TURNS_NONE if it is in no line.
 */
uint32_t turns_advance(struct turns *t, uint32_t place);

/* The ordinary request and the owner of the step that have turn; TURNS_NONE without one. */
uint32_t turns_place(const struct turns *t, uint32_t turn);
uint32_t turns_owner(const struct turns *t, uint32_t turn);

/*
 * One piece of work: goes on with the request that became ready first, or begins the
 * next of a free turn. It alternates when there is work of both kinds, so blocks that
 * complete without stop do not hold what can begin, nor the reverse. 0 if there is
 * nothing to do.
 */
int turns_run_one(struct turns *t);

/*
 * The request of place runs in turn at once, without entering its line, as turns_enter
 * and turns_run_one would do, and without calling begin. Returns 0 and does nothing unless
 * there is nothing else to do, turn is free and place is in no line.
 */
int turns_run_now(struct turns *t, uint32_t turn, uint32_t place);

/* 1 if turns_run_one has something to do. */
int turns_pending(const struct turns *t);

/* 1 if the request of place is in a line. */
int turns_in_line(const struct turns *t, uint32_t place);

/* On the stack of a turn: 1 if turns_wait(id) would not suspend it. */
int turns_is_complete(const struct turns *t, uint64_t id);

/* On the stack of a turn: the identifier of the next wait, for whoever completes it. */
uint64_t turns_expect(struct turns *t);

/* On the same stack: until id completes. It returns at once if it already did. */
void turns_wait(struct turns *t, uint64_t id);

/* On any stack: id completed. An identifier that is not expected is ignored and counted; it returns 0. */
int turns_complete(struct turns *t, uint64_t id);

/* 1 if no request has a turn or is in line, and no end is in progress. */
int turns_idle(const struct turns *t);

/* Highest use of the stack of turn, in bytes. */
uint64_t turns_stack_used(const struct turns *t, uint32_t turn);
