/*
 * The requests of a server that may wait (Spec SR, 3.1 to 3.6 and 5; D-358): from the
 * message that arrives to its answer, over the turns of lib/turns. Portable C, without
 * seL4: the IPC is in struct requests_ops, srv_receive and srv_answer of lib/srvloop.
 *
 * The generated demultiplexer decodes every message, so nothing here knows a layout.
 * It may see a request twice:
 *
 * - On arrival, on the main stack, where nothing may wait. The handler finds which
 *   turn the request needs, with requests_need_turn, and returns; what it returned is
 *   thrown away. A handler that needs no turn does its work, and that is the answer.
 * - With the turn, on its stack, where it may wait. Its answer is the answer.
 *
 * The caller and the message stay in the thread, as in a synchronous server, while
 * nothing else can arrive: a request that finds its turn free and does not wait costs
 * two changes of stack. If it waits, or has to stand in line, its caller is saved
 * (D-200) and its segments are copied. When it goes on they are back in gen_seg_buf, so
 * the pointers of its handler are still good.
 *
 * The loop (requests_once) receives at most one message, or one notice, and then does
 * at most one piece of work: from one wait of a request to the next. So neither the
 * messages nor the work of the lines can hold the other, however many there are.
 */

#pragma once

#include <stdint.h>

#include "gen_cspace.h"
#include "gen_transport.h"
#include "srvloop.h"
#include "turns.h"

/* One place for each thread, and for each server, which is a task without tid. */
#define REQUESTS_PLACES (GEN_MAX_TASKS * GEN_MAX_THREADS)

#define REQUESTS_NO_PID 0xFFFFFFFFu

struct requests_ops {
    /* The demultiplexer of the service of req. Returns GEN_DEMUX_REPLY. */
    int (*dispatch)(void *ctx, const struct gen_caller *caller, const struct gen_msg *req, struct gen_msg *rep);
    /* Stack of the turn: a request ended, before its answer. May be null. */
    void (*after)(void *ctx, uint32_t turn);
    /* Stack of the turn: the part in turn of the end of the process pid. kind is of requests_end. */
    void (*step)(void *ctx, uint32_t turn, uint32_t pid, uint32_t kind);
    /* Main stack: every part ended, before the answer. May be null. */
    void (*end_done)(void *ctx, uint32_t pid, uint32_t kind);
    /* Main stack: the request of (pid, tid) that a drain waited for ended, before the answer to the drain. */
    void (*drained)(void *ctx, uint32_t pid, uint32_t tid);
    /* Main stack: the bits of a notice. */
    void (*notice)(void *ctx, uint64_t bits);
    /*
     * Sends answer if it is not 0, and receives: waits if wait, or else only takes
     * what is there. A notice goes before a message, which seL4 does.
     */
    enum srv_received (*receive)(int wait, const struct gen_msg *answer, struct gen_caller *caller, struct gen_msg *req,
                                 uint64_t *bits);
    /* The answer to the last message received. */
    void (*answer)(const struct gen_msg *rep);
};

struct request {
    struct gen_caller caller;
    struct gen_msg req;
    gen_token_t token;              /* its caller, or 0 while it is the last message received */
    uint32_t place, turn;
    uint32_t pid;                   /* process it is for, whose end waits for this request, or REQUESTS_NO_PID */
    uint32_t stage;                 /* 0, or what requests_next_turn said */
    uint64_t kept;                  /* of the handler, from the arrival */
    uint8_t seg[GEN_MSG_SEGS][GEN_MAX_BYTES];   /* the segments, valid with a token */
};

struct requests_running {
    int active;
    int abandoned;                  /* its caller was stopped: nobody waits for the answer */
    uint32_t next_turn;             /* TURNS_NONE, or where it goes on */
    struct gen_msg rep;
    struct request r;               /* last: its segments are rarely used */
};

/* An answer that is ready and waits for something else to end. */
struct requests_late {
    int active;
    gen_token_t token;
    struct gen_msg rep;
    uint32_t what;                  /* of an end: its kind. Of a drain: the place drained */
};

struct requests_config {
    const struct requests_ops *ops;
    void *ctx;
    uint32_t n_turns, first_limit;
    struct turns_turn *turns;            /* n_turns */
    struct requests_running *running;    /* n_turns */
    struct turns_link *steps;            /* n_turns × GEN_MAX_TASKS */
    uint8_t *stacks;                     /* as in struct turns_config */
    uint64_t stack_size, stack_stride;
};

enum requests_phase { REQUESTS_IDLE, REQUESTS_ARRIVING, REQUESTS_RUNNING };
enum requests_route { REQUESTS_NOW, REQUESTS_TURN, REQUESTS_END, REQUESTS_DRAIN };

/* What every request uses goes first and together, and the tables after it: between two requests the
 * processor runs somebody else, and each page more is a miss of its translation. */
struct requests {
    struct requests_config c;
    struct turns turns;
    enum requests_phase phase;
    uint32_t now;                                 /* the turn that runs */
    enum requests_route route;                    /* of the message that arrives */
    uint32_t n_drains;                            /* active */
    const struct gen_msg *answer;                 /* to the last message received, or 0 */
    struct gen_msg reply;                         /* what a request without a turn answered */
    struct request arriving;                      /* without its segments */
    struct turns_link places[REQUESTS_PLACES];
    struct request line[REQUESTS_PLACES];
    uint32_t pending[GEN_MAX_TASKS];
    struct requests_late ends[GEN_MAX_TASKS];     /* by process that ends */
    struct requests_late drains[GEN_MAX_TASKS];   /* by server that asked */
};

void requests_init(struct requests *q, const struct requests_config *c);

/* One message or notice, if there is one, and one piece of work, if there is one. It
 * sleeps only if there is no work. */
void requests_once(struct requests *q);

/* For the handlers. */

/* 1 on arrival; 0 with a turn. */
int requests_arriving(const struct requests *q);

/* On arrival: the request needs turn, for the process pid (REQUESTS_NO_PID: for none), and will find kept. */
void requests_need_turn(struct requests *q, uint32_t turn, uint32_t pid, uint64_t kept);

/* With a turn: the turn, and kept and the stage of the request. */
uint32_t requests_turn(const struct requests *q);
uint64_t requests_kept(const struct requests *q);
uint32_t requests_stage(const struct requests *q);
/* 1 if others may have run between its arrival and its turn: what the handler checked may have changed. */
int requests_was_in_line(const struct requests *q);

/* With a turn: what the handler returns is not the answer. The request leaves its turn,
 * and goes to the end of the line of turn, with stage (not 0) and kept. */
void requests_next_turn(struct requests *q, uint32_t turn, uint32_t stage, uint64_t kept);

/*
 * On arrival: the end of the process pid, or of a part of it, in the turns of mask
 * (section 5). The requests of its threads in line are removed and never run. Those of a
 * server for pid in line go before the end. The turns where one of its requests runs, or
 * goes before, are added to mask. Returns the number of steps; if it is
 * not 0, what the handler returns is answered after the last one. TURNS_OWNER_BUSY: an
 * end of pid is in progress, and nothing changed.
 */
uint32_t requests_end(struct requests *q, uint32_t pid, uint64_t mask, uint32_t kind);

/*
 * On arrival: the thread (pid, tid) was stopped. Its request in line is removed. 1 if
 * one of its requests runs: then ops->drained is called, and what the handler returns is
 * answered, when it ends. 0: nothing of the thread is left here.
 */
int requests_drain(struct requests *q, uint32_t pid, uint32_t tid);

/* On the stack of a turn: turns_wait for a request, whose caller and message are kept meanwhile. */
void requests_wait(struct requests *q, uint64_t id);
