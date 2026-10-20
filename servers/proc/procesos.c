/*
 * State machine of the process server (Spec S9, R3). See procesos.h.
 */

#include "procesos.h"

static void vaciar(struct procs_ent *e)
{
    e->proc = os_procid(0);
    e->state = PROCS_FREE;
    e->kind = e->owner = e->prio = 0;
    e->parent = os_procid(0);
    e->reason = e->code = 0;
    e->asked = e->quiet = e->destroyed = 0;
    e->steps = 0;
    e->waiting = 0;
    e->wait_tid = 0;
    e->token = 0;
}

void procs_init(struct procs *p, const struct procs_ops *o, const struct procs_config *c)
{
    uint32_t i;

    p->o = o;
    p->c.self = c->self;
    p->c.personality = c->personality;
    p->c.max_procs = c->max_procs;
    p->c.participants = c->participants;
    p->c.n_participants = c->n_participants;
    p->used = 0;
    for (i = 0; i < GEN_MAX_TASKS; i++)
        vaciar(&p->ent[i]);
}

static int igual(os_procid_t a, os_procid_t b)
{
    return os_procid_v(a) == os_procid_v(b);
}

struct procs_ent *procs_find(struct procs *p, os_procid_t proc)
{
    uint32_t i = os_procid_index(proc);
    struct procs_ent *e;

    if (i == 0 || i >= GEN_MAX_TASKS || (os_procid_v(proc) >> 24 & 0xFFu) != 0)
        return 0;
    e = &p->ent[i];
    return e->state != PROCS_FREE && igual(e->proc, proc) ? e : 0;
}

/* Entry of the native process of the caller badge (index only, D-55), or 0. */
static struct procs_ent *del_llamador(struct procs *p, const struct gen_caller *c)
{
    struct procs_ent *e;

    if (c->kind != GEN_KIND_NATIVE || c->pid == 0 || c->pid >= GEN_MAX_TASKS)
        return 0;
    e = &p->ent[c->pid];
    return e->state != PROCS_FREE && e->kind == GEN_KIND_NATIVE ? e : 0;
}

static int es_servidor(const struct gen_caller *c)
{
    return c->kind == GEN_KIND_SERVER && c->tid == 0;
}

/* A cleanup step went well: OK, or NOT_FOUND (the participant does not know it). */
static int bien(enum os_status st)
{
    return st == OS_OK || st == OS_NOT_FOUND;
}

static void liberar(struct procs *p, struct procs_ent *e)
{
    vaciar(e);
    p->used--;
}

/* The result of e has nobody to collect it: logged and dropped. */
static void descartar(struct procs *p, struct procs_ent *e)
{
    p->o->log_end(p->o->ctx, e->proc, e->reason, e->code);
    liberar(p, e);
}

/* Parent of e alive (running or ending), or 0. */
static struct procs_ent *padre_de(struct procs *p, const struct procs_ent *e)
{
    struct procs_ent *q;

    if (os_procid_v(e->parent) == 0)
        return 0;
    q = procs_find(p, e->parent);
    return q != 0 && (q->state == PROCS_RUNNING || q->state == PROCS_CLEANUP_PENDING) ? q : 0;
}

/* End of e once its cleanup is complete. */
static void finalizar(struct procs *p, struct procs_ent *e)
{
    uint32_t i;

    /* Its children lose their parent; a pending wait of e has nobody left to answer. */
    for (i = 1; i < GEN_MAX_TASKS; i++) {
        struct procs_ent *h = &p->ent[i];

        if (h->state == PROCS_FREE || !igual(h->parent, e->proc))
            continue;
        h->parent = os_procid(0);
        if (h->waiting) {
            /* Frees the slot of the bank; the parent thread is already suspended. */
            p->o->wait_reply(p->o->ctx, h->token, OS_INTERRUPTED, 0, 0);
            h->waiting = 0;
        }
        if (h->state == PROCS_EXITED)
            descartar(p, h);
    }
    if (!e->asked && e->owner != p->c.self)
        p->o->notify_owner(p->o->ctx, e->owner);
    if (padre_de(p, e) == 0) {
        descartar(p, e);
        return;
    }
    e->state = PROCS_EXITED;
    if (e->waiting) {
        p->o->wait_reply(p->o->ctx, e->token, OS_OK, e->reason, e->code);
        liberar(p, e);
    }
}

/* Runs the steps of the termination still missing. Returns OK, or BUSY if a step failed. */
static enum os_status limpiar(struct procs *p, struct procs_ent *e)
{
    const struct procs_ops *o = p->o;

    e->state = PROCS_CLEANUP_PENDING;
    if (!e->quiet) {
        if (!bien(o->task_quiesce(o->ctx, e->proc)))
            return OS_BUSY;
        e->quiet = 1;
    }
    while (e->steps < p->c.n_participants) {
        if (!bien(o->proclife_exit(o->ctx, p->c.participants[e->steps], e->proc)))
            return OS_BUSY;
        e->steps++;
    }
    if (!e->destroyed) {
        if (!bien(o->task_destroy(o->ctx, e->proc)))
            return OS_BUSY;
        e->destroyed = 1;
    }
    finalizar(p, e);
    return OS_OK;
}

/* Retries every process in CLEANUP_PENDING (D-198). */
static void reintentar(struct procs *p)
{
    uint32_t i;

    for (i = 1; i < GEN_MAX_TASKS; i++) {
        if (p->ent[i].state == PROCS_CLEANUP_PENDING)
            limpiar(p, &p->ent[i]);
    }
}

/* Ends a running process with reason and code. */
static enum os_status terminar(struct procs *p, struct procs_ent *e, uint32_t reason, uint32_t code, int asked)
{
    if (e->state == PROCS_RUNNING) {
        e->reason = reason;
        e->code = code;
        e->asked = (uint8_t)asked;
    }
    return limpiar(p, e);
}

/* Creates the task and its entry; with prio != 0, also starts its thread 1. */
static enum os_status crear(struct procs *p, uint32_t kind, const uint8_t *image, uint32_t len, uint32_t owner,
                            os_procid_t parent, uint32_t prio, os_procid_t *proc)
{
    const struct procs_ops *o = p->o;
    struct procs_ent *e;
    enum os_status st;
    os_procid_t nuevo = os_procid(0);
    uint32_t i;

    if (p->used >= p->c.max_procs)
        return OS_QUOTA_EXCEEDED;
    st = o->task_create(o->ctx, kind, image, len, owner, &nuevo);
    if (st != OS_OK)
        return st;
    i = os_procid_index(nuevo);
    if (i == 0 || i >= GEN_MAX_TASKS || p->ent[i].state != PROCS_FREE) {
        /* The root task gave an index that is not free here: inconsistent. */
        o->task_quiesce(o->ctx, nuevo);
        o->task_destroy(o->ctx, nuevo);
        return OS_INTERNAL;
    }
    if (prio != 0) {
        st = o->task_create_thread(o->ctx, nuevo, 1, prio);
        if (st == OS_OK)
            st = o->task_start_thread(o->ctx, nuevo, 1);
        if (st != OS_OK) {
            o->task_quiesce(o->ctx, nuevo);
            o->task_destroy(o->ctx, nuevo);
            return st == OS_NO_MEMORY ? OS_NO_MEMORY : OS_INTERNAL;
        }
    }
    e = &p->ent[i];
    vaciar(e);
    e->proc = nuevo;
    e->state = PROCS_RUNNING;
    e->kind = kind;
    e->owner = owner;
    e->prio = prio;
    e->parent = parent;
    p->used++;
    *proc = nuevo;
    return OS_OK;
}

enum os_status procs_create(struct procs *p, const struct gen_caller *c, uint32_t kind, const uint8_t *image,
                            uint32_t len, os_procid_t parent, os_procid_t *proc)
{
    struct procs_ent *yo, *q;

    if (es_servidor(c)) {
        if (p->c.personality == 0 || c->pid != p->c.personality)
            return OS_ACCESS_DENIED;
        if (kind != GEN_KIND_OS2 && kind != GEN_KIND_NATIVE)
            return OS_INVALID_ARGUMENT;
        /* parent: 0 or a live process owned by the caller (precision of D-197). */
        if (os_procid_v(parent) != 0 &&
            ((q = procs_find(p, parent)) == 0 || q->state != PROCS_RUNNING || q->owner != c->pid))
            return OS_ACCESS_DENIED;
        /* The personality starts the threads of its processes. */
        return crear(p, kind, image, len, c->pid, parent, 0, proc);
    }
    yo = del_llamador(p, c);
    if (yo == 0 || yo->state != PROCS_RUNNING)
        return OS_ACCESS_DENIED;
    if (kind != GEN_KIND_NATIVE)
        return OS_INVALID_ARGUMENT;
    if (os_procid_v(parent) != 0 && !igual(parent, yo->proc))
        return OS_ACCESS_DENIED;
    /* Owned by proc, thread 1 with the exact priority of the creator. */
    return crear(p, kind, image, len, p->c.self, parent, yo->prio, proc);
}

enum os_status procs_boot(struct procs *p, const uint8_t *image, uint32_t len, uint32_t prio, os_procid_t *proc)
{
    return crear(p, GEN_KIND_NATIVE, image, len, p->c.self, os_procid(0), prio, proc);
}

enum os_status procs_terminate(struct procs *p, const struct gen_caller *c, os_procid_t proc, uint32_t reason,
                               uint32_t code)
{
    struct procs_ent *e;

    reintentar(p);
    e = procs_find(p, proc);
    if (e == 0)
        return OS_NOT_FOUND;
    if (!es_servidor(c) || c->pid != e->owner)
        return OS_ACCESS_DENIED;
    if (reason > PROCS_START_FAILED)
        return OS_INVALID_ARGUMENT;
    if (e->state == PROCS_EXITED)
        return OS_OK;   /* already ended */
    return terminar(p, e, reason, code, 1);
}

void procs_exit(struct procs *p, const struct gen_caller *c, uint32_t code)
{
    struct procs_ent *e = del_llamador(p, c);

    if (e != 0 && e->state == PROCS_RUNNING)
        terminar(p, e, PROCS_EXIT, code, 0);
}

void procs_fault(struct procs *p, os_procid_t proc, uint32_t type)
{
    struct procs_ent *e = procs_find(p, proc);

    if (e != 0 && e->state == PROCS_RUNNING && e->owner == p->c.self)
        terminar(p, e, PROCS_FAULT, type, 0);
}

enum os_status procs_wait(struct procs *p, const struct gen_caller *c, os_procid_t child, uint32_t *reason,
                          uint32_t *code)
{
    struct procs_ent *yo = del_llamador(p, c), *h;

    if (yo == 0 || yo->state != PROCS_RUNNING)
        return OS_ACCESS_DENIED;
    h = procs_find(p, child);
    if (h == 0)
        return OS_NOT_FOUND;
    if (!igual(h->parent, yo->proc))
        return OS_ACCESS_DENIED;
    if (h->state == PROCS_EXITED) {
        *reason = h->reason;
        *code = h->code;
        liberar(p, h);
        return OS_OK;
    }
    if (h->waiting)
        return OS_QUOTA_EXCEEDED;   /* one waiting thread per child */
    h->token = p->o->wait_defer(p->o->ctx);
    if (h->token == 0)
        return OS_QUOTA_EXCEEDED;
    h->waiting = 1;
    h->wait_tid = c->tid;
    return OS_OK;   /* deferred: the demultiplexer does not answer */
}

enum os_status procs_query(struct procs *p, const struct gen_caller *c, os_procid_t proc, uint32_t *state,
                           os_procid_t *parent, uint32_t *reason, uint32_t *code)
{
    struct procs_ent *e, *yo;

    reintentar(p);
    e = procs_find(p, proc);
    if (e == 0)
        return OS_NOT_FOUND;
    yo = del_llamador(p, c);
    if (!(es_servidor(c) && c->pid == e->owner) && !(yo != 0 && igual(e->parent, yo->proc)))
        return OS_ACCESS_DENIED;
    *state = e->state;
    *parent = e->parent;
    *reason = e->state == PROCS_RUNNING ? 0 : e->reason;
    *code = e->state == PROCS_RUNNING ? 0 : e->code;
    return OS_OK;
}

enum os_status procs_cancel(struct procs *p, const struct gen_caller *c, os_procid_t proc, uint32_t tid)
{
    uint32_t i;

    if (!es_servidor(c))
        return OS_ACCESS_DENIED;
    for (i = 1; i < GEN_MAX_TASKS; i++) {
        struct procs_ent *h = &p->ent[i];

        if (h->state != PROCS_FREE && h->waiting && h->wait_tid == tid && igual(h->parent, proc)) {
            h->waiting = 0;
            p->o->wait_reply(p->o->ctx, h->token, OS_INTERRUPTED, 0, 0);
        }
    }
    return OS_OK;
}
