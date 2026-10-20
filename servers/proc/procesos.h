/*
 * State machine of the process server (Spec S9, R3; D-112, D-197, D-198,
 * D-200). Standalone C, tested on the host (test/proc/): the services it
 * calls (task, proclife, the deferred reply and the notices) come in struct
 * procs_ops, and servers/proc/proc.c binds them to the generated code.
 *
 * Every process has an entry indexed by the PID index of its procid (D-132):
 * kind, owner (the server that created it, or proc itself when the creator
 * is a native process or it is a boot process), parent (procid, 0 = none),
 * priority of thread 1 (processes of proc only), state, reason and code of
 * its end, progress of the cleanup and the deferred wait of its parent.
 *
 * Termination (D-198): task.quiesce, proclife.exit of every participant in
 * exit_order and task.destroy. A step that answers neither OK nor NOT_FOUND
 * leaves the process in CLEANUP_PENDING; the steps already done are not
 * repeated, and every terminate and query retries the pending processes.
 * At the end the process stays EXITED until its parent collects it with
 * wait (or answers at once a deferred wait); without a parent its result is
 * logged and dropped. Its own children lose their parent.
 */

#pragma once

#include <stdint.h>

#include "gen_cspace.h"
#include "gen_transport.h"

/* States (proc.query). */
#define PROCS_FREE 0u
#define PROCS_RUNNING 1u
#define PROCS_CLEANUP_PENDING 2u
#define PROCS_EXITED 3u

/* Neutral reasons (D-197). */
#define PROCS_EXIT 0u
#define PROCS_FAULT 1u
#define PROCS_KILLED 2u
#define PROCS_START_FAILED 3u

/* Every operation returns a neutral status (D-128). */
struct procs_ops {
    void *ctx;
    enum os_status (*task_create)(void *ctx, uint32_t kind, const uint8_t *image, uint32_t len, uint32_t owner,
                                  os_procid_t *proc);
    enum os_status (*task_create_thread)(void *ctx, os_procid_t proc, uint32_t tid, uint32_t prio);
    enum os_status (*task_start_thread)(void *ctx, os_procid_t proc, uint32_t tid);
    enum os_status (*task_quiesce)(void *ctx, os_procid_t proc);
    enum os_status (*task_destroy)(void *ctx, os_procid_t proc);
    enum os_status (*proclife_exit)(void *ctx, uint32_t server, os_procid_t proc);
    /* Defers the reply of the request in progress (proc.wait): token, or 0 if the bank is full. */
    gen_token_t (*wait_defer)(void *ctx);
    void (*wait_reply)(void *ctx, gen_token_t token, enum os_status st, uint32_t reason, uint32_t code);
    /* Notice up (OS2SEL4_NOTIFY_PROC) to an owner server. */
    void (*notify_owner)(void *ctx, uint32_t server);
    /* Result of a process without a parent, dropped after logging it. */
    void (*log_end)(void *ctx, os_procid_t proc, uint32_t reason, uint32_t code);
};

struct procs_config {
    uint32_t self;               /* server id of proc */
    uint32_t personality;        /* server id of the personality, 0 if none */
    uint32_t max_procs;          /* entries in use at most (D-199) */
    const uint32_t *participants;   /* proclife implementers in exit_order */
    uint32_t n_participants;
};

struct procs_ent {
    os_procid_t proc;
    uint32_t state, kind, owner, prio;
    os_procid_t parent;
    uint32_t reason, code;
    uint8_t asked;               /* the end was asked by its owner (no notice) */
    uint8_t quiet, destroyed;    /* cleanup steps done */
    uint32_t steps;              /* proclife participants done */
    uint8_t waiting;             /* deferred wait of the parent */
    uint32_t wait_tid;
    gen_token_t token;
};

struct procs {
    const struct procs_ops *o;
    struct procs_config c;
    uint32_t used;               /* entries not FREE */
    struct procs_ent ent[GEN_MAX_TASKS];
};

void procs_init(struct procs *p, const struct procs_ops *o, const struct procs_config *c);

/*
 * proc.create. A server with personality creates processes of kind 1 or 2
 * and is their owner; a native process creates native children, owned by
 * proc, and proc starts their thread 1 with the priority of the parent.
 * parent is checked against the badge (precision of D-197): a native process
 * may only give its own procid (os2sel4_boot()->procid) or 0; a server with
 * personality, 0 or a live process it owns; any other value gives
 * ACCESS_DENIED. Returns OK, ACCESS_DENIED, INVALID_ARGUMENT, QUOTA_EXCEEDED
 * (max_procs) or the statuses of task.create.
 */
enum os_status procs_create(struct procs *p, const struct gen_caller *c, uint32_t kind, const uint8_t *image,
                            uint32_t len, os_procid_t parent, os_procid_t *proc);

/* Boot process (boot_task): native, owned by proc, without parent, thread 1 with prio. */
enum os_status procs_boot(struct procs *p, const uint8_t *image, uint32_t len, uint32_t prio, os_procid_t *proc);

/* proc.terminate: owner only. OK, or BUSY if it stays in CLEANUP_PENDING. */
enum os_status procs_terminate(struct procs *p, const struct gen_caller *c, os_procid_t proc, uint32_t reason,
                               uint32_t code);

/* proc.exit: a native process on itself (reason EXIT); other callers are ignored. */
void procs_exit(struct procs *p, const struct gen_caller *c, uint32_t code);

/* Fault of a process owned by proc (task.fault_info): ends with FAULT and code = type. */
void procs_fault(struct procs *p, os_procid_t proc, uint32_t type);

/*
 * proc.wait: parent only. A child already EXITED answers at once and frees
 * its entry; a live one defers (ops->wait_defer; QUOTA_EXCEEDED if the bank
 * is full or the child already has a waiting parent thread).
 */
enum os_status procs_wait(struct procs *p, const struct gen_caller *c, os_procid_t child, uint32_t *reason,
                          uint32_t *code);

/* proc.query: owner or parent, after retrying the pending cleanups. */
enum os_status procs_query(struct procs *p, const struct gen_caller *c, os_procid_t proc, uint32_t *state,
                           os_procid_t *parent, uint32_t *reason, uint32_t *code);

/* proc.cancel: servers only. The deferred wait of thread tid of proc answers INTERRUPTED. */
enum os_status procs_cancel(struct procs *p, const struct gen_caller *c, os_procid_t proc, uint32_t tid);

/* Entry of a live process by procid (index and generation), or 0. */
struct procs_ent *procs_find(struct procs *p, os_procid_t proc);
