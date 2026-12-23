/*
 * Private mutex semaphores of the OS/2 personality (Spec SM, R2). See os2sem.h.
 */

#include "os2sem.h"

#include "gen_errors.h"

#define HMTX_GEN_MAX 0xFFFFu   /* the generation takes the upper 16 bits of the HMTX */

void os2sem_init(struct os2sem *s)
{
    uint32_t i, k;

    for (i = 0; i < OS2SEM_MAX_PROCS; i++) {
        s->p[i].proc = 0;
        for (k = 0; k < OS2SEM_MAX_SEMS; k++) {
            s->p[i].e[k].usada = 0;
            s->p[i].e[k].gen = 0;
            s->p[i].e[k].estado = OS2SEM_LIBRE;
            s->p[i].e[k].dueno.pid = s->p[i].e[k].dueno.tid = s->p[i].e[k].dueno.gen = 0;
            s->p[i].e[k].cuenta = 0;
            s->p[i].e[k].nesperas = 0;
        }
    }
    s->alarma = 0;          /* the slot in time starts empty */
    s->alarma_valida = 1;
}

/* Table of slot for procid proc, cleared if another process used the slot; 0 if there is no slot. */
static struct os2sem_proceso *tabla(struct os2sem *s, uint32_t slot, uint64_t proc)
{
    struct os2sem_proceso *t;
    uint32_t k;

    if (slot >= OS2SEM_MAX_PROCS || proc == 0)
        return 0;
    t = &s->p[slot];
    if (t->proc != proc) {
        for (k = 0; k < OS2SEM_MAX_SEMS; k++) {
            t->e[k].usada = 0;
            t->e[k].gen = 0;
            t->e[k].estado = OS2SEM_LIBRE;
            t->e[k].cuenta = 0;
            t->e[k].nesperas = 0;
        }
        t->proc = proc;
    }
    return t;
}

/* Entry that hmtx names, or 0: a closed, never-issued or stale handle (generation) is invalid. */
static struct os2sem_entrada *buscar(struct os2sem_proceso *t, uint32_t hmtx)
{
    uint32_t idx = (hmtx & 0xFFFFu), gen = hmtx >> 16;
    struct os2sem_entrada *e;

    if (idx == 0 || idx > OS2SEM_MAX_SEMS)
        return 0;
    e = &t->e[idx - 1u];
    return (e->usada && e->gen == gen) ? e : 0;
}

uint32_t os2sem_crear(struct os2sem *s, uint32_t slot, uint64_t proc, struct os2sem_quien q, uint32_t named,
                      uint32_t attr, uint32_t owned, uint32_t hmtx_in, uint32_t *hmtx)
{
    struct os2sem_proceso *t = tabla(s, slot, proc);
    struct os2sem_entrada *e = 0;
    uint32_t k;

    *hmtx = hmtx_in;
    if (t == 0)
        return ERROR_NOT_ENOUGH_MEMORY;
    if ((attr & ~OS2SEM_DC_SEM_SHARED) != 0)
        return ERROR_INVALID_PARAMETER;
    if (named != 0 || (attr & OS2SEM_DC_SEM_SHARED) != 0)
        return ERROR_NOT_SUPPORTED;
    for (k = 0; k < OS2SEM_MAX_SEMS && e == 0; k++) {
        if (!t->e[k].usada)
            e = &t->e[k];
    }
    if (e == 0)
        return ERROR_TOO_MANY_HANDLES;
    e->gen = e->gen >= HMTX_GEN_MAX ? 1u : e->gen + 1u;
    e->usada = 1;
    e->estado = owned != 0 ? OS2SEM_POSEIDO : OS2SEM_LIBRE;
    e->dueno = owned != 0 ? q : (struct os2sem_quien){ 0, 0, 0 };
    e->cuenta = owned != 0 ? 1u : 0u;
    e->nesperas = 0;
    *hmtx = e->gen << 16 | (uint32_t)(e - t->e + 1);
    return 0;
}

uint32_t os2sem_cerrar(struct os2sem *s, uint32_t slot, uint64_t proc, uint32_t hmtx)
{
    struct os2sem_proceso *t = tabla(s, slot, proc);
    struct os2sem_entrada *e = t != 0 ? buscar(t, hmtx) : 0;

    if (e == 0)
        return ERROR_INVALID_HANDLE;
    if (e->estado == OS2SEM_POSEIDO)
        return ERROR_SEM_BUSY;
    e->usada = 0;
    e->estado = OS2SEM_LIBRE;
    e->cuenta = 0;
    e->nesperas = 0;
    return 0;
}

uint32_t os2sem_consultar(struct os2sem *s, uint32_t slot, uint64_t proc, uint32_t hmtx, uint32_t pid_in,
                          uint32_t tid_in, uint32_t count_in, uint32_t *pid, uint32_t *tid, uint32_t *count)
{
    struct os2sem_proceso *t = tabla(s, slot, proc);
    struct os2sem_entrada *e = t != 0 ? buscar(t, hmtx) : 0;

    *pid = pid_in;
    *tid = tid_in;
    *count = count_in;
    if (e == 0)
        return ERROR_INVALID_HANDLE;   /* writes nothing (D-246, 4, precisada) */
    if (e->estado == OS2SEM_LIBRE) {
        *count = 0;                    /* the only output a free mutex writes */
        return 0;
    }
    *pid = e->dueno.pid;
    *tid = e->dueno.tid;
    *count = e->cuenta;
    return e->estado == OS2SEM_DUENO_MUERTO ? ERROR_SEM_OWNER_DIED : 0;
}

/* The same thread: PID, TID and generation of its record (D-219, 2). */
static int mismo(struct os2sem_quien a, struct os2sem_quien b)
{
    return a.pid == b.pid && a.tid == b.tid && a.gen == b.gen;
}

/* A finite deadline that the instant t has reached. */
static int vencida(const struct os2sem_espera *w, uint64_t t)
{
    return w->plazo != OS2SEM_PLAZO_INDEFINIDO && w->plazo <= t;
}

uint64_t os2sem_proximo_plazo(const struct os2sem *s)
{
    uint64_t min = 0;
    uint32_t i, k, j;

    for (i = 0; i < OS2SEM_MAX_PROCS; i++) {
        if (s->p[i].proc == 0)
            continue;   /* a table never used has no entries */
        for (k = 0; k < OS2SEM_MAX_SEMS; k++) {
            const struct os2sem_entrada *e = &s->p[i].e[k];

            if (!e->usada)
                continue;
            for (j = 0; j < e->nesperas; j++) {
                uint64_t d = e->espera[j].plazo;

                if (d != OS2SEM_PLAZO_INDEFINIDO && (min == 0 || d < min))
                    min = d;
            }
        }
    }
    return min;
}

uint32_t os2sem_esperas(const struct os2sem *s)
{
    uint32_t n = 0, i, k;

    for (i = 0; i < OS2SEM_MAX_PROCS; i++) {
        if (s->p[i].proc == 0)
            continue;
        for (k = 0; k < OS2SEM_MAX_SEMS; k++) {
            if (s->p[i].e[k].usada)
                n += s->p[i].e[k].nesperas;
        }
    }
    return n;
}

/*
 * Leaves the alarm at the nearest deadline (0 cancels it). It does not call
 * armar if that is already the armed instant (D-218, 3).
 */
static void rearmar(struct os2sem *s, const struct os2sem_ops *o)
{
    uint64_t p = os2sem_proximo_plazo(s);

    if (s->alarma_valida && s->alarma == p)
        return;
    if (o->armar(o->ctx, p)) {
        s->alarma = p;
        s->alarma_valida = 1;
    } else {
        s->alarma_valida = 0;
    }
}

uint32_t os2sem_pedir(struct os2sem *s, uint32_t slot, uint64_t proc, struct os2sem_quien q, uint32_t hmtx,
                      uint64_t plazo, const struct os2sem_ops *o)
{
    struct os2sem_proceso *t = tabla(s, slot, proc);
    struct os2sem_entrada *e = t != 0 ? buscar(t, hmtx) : 0;
    uint64_t ficha;

    if (e == 0)
        return ERROR_INVALID_HANDLE;
    if (e->estado == OS2SEM_DUENO_MUERTO)
        return ERROR_SEM_OWNER_DIED;
    if (e->estado == OS2SEM_LIBRE) {
        e->estado = OS2SEM_POSEIDO;
        e->dueno = q;
        e->cuenta = 1;
        return 0;
    }
    if (mismo(e->dueno, q)) {
        if (e->cuenta >= OS2SEM_CUENTA_MAX)
            return ERROR_TOO_MANY_SEM_REQUESTS;
        e->cuenta++;
        return 0;
    }
    if (plazo == OS2SEM_PLAZO_INMEDIATO)
        return ERROR_TIMEOUT;
    if (e->nesperas >= OS2SEM_MAX_ESPERAS)
        return ERROR_NOT_ENOUGH_MEMORY;
    ficha = o->guardar(o->ctx);
    if (ficha == 0)
        return ERROR_NOT_ENOUGH_MEMORY;
    e->espera[e->nesperas].quien = q;
    e->espera[e->nesperas].ficha = ficha;
    e->espera[e->nesperas].plazo = plazo;
    e->nesperas++;
    if (plazo != OS2SEM_PLAZO_INDEFINIDO)
        rearmar(s, o);
    return OS2SEM_DIFERIDA;
}

uint32_t os2sem_liberar(struct os2sem *s, uint32_t slot, uint64_t proc, struct os2sem_quien q, uint32_t hmtx,
                        const struct os2sem_ops *o)
{
    struct os2sem_proceso *t = tabla(s, slot, proc);
    struct os2sem_entrada *e = t != 0 ? buscar(t, hmtx) : 0;
    struct os2sem_espera w;
    uint64_t reloj = 0;
    uint32_t i, finito = 0;

    if (e == 0)
        return ERROR_INVALID_HANDLE;
    if (e->estado == OS2SEM_DUENO_MUERTO)
        return ERROR_SEM_OWNER_DIED;
    if (e->estado != OS2SEM_POSEIDO || !mismo(e->dueno, q))
        return ERROR_NOT_OWNER;
    if (--e->cuenta > 0)
        return 0;
    if (e->nesperas == 0) {
        e->estado = OS2SEM_LIBRE;
        e->dueno = (struct os2sem_quien){ 0, 0, 0 };
        return 0;
    }
    /*
     * The waiters leave the queue one by one, each before its reply: the ones
     * that have expired get 640 and the first that has not becomes the owner
     * with count 1 (D-218, 4). The clock is read once, and only if some wait has
     * a finite deadline.
     */
    for (i = 0; i < e->nesperas; i++) {
        if (e->espera[i].plazo != OS2SEM_PLAZO_INDEFINIDO) {
            finito = 1;
            break;
        }
    }
    if (finito && !o->ahora(o->ctx, &reloj))
        finito = 0;
    e->estado = OS2SEM_LIBRE;
    e->dueno = (struct os2sem_quien){ 0, 0, 0 };
    e->cuenta = 0;
    while (e->nesperas > 0) {
        w = e->espera[0];
        for (i = 1; i < e->nesperas; i++)
            e->espera[i - 1] = e->espera[i];
        e->nesperas--;
        if (finito && vencida(&w, reloj)) {
            o->responder(o->ctx, w.ficha, ERROR_TIMEOUT);
            continue;
        }
        e->estado = OS2SEM_POSEIDO;
        e->dueno = w.quien;
        e->cuenta = 1;
        o->responder(o->ctx, w.ficha, 0);
        break;
    }
    rearmar(s, o);   /* waiters left the queue: the nearest deadline may have changed */
    return 0;
}

void os2sem_vencer(struct os2sem *s, const struct os2sem_ops *o)
{
    uint64_t t = 0;
    uint32_t i, k, j, n;
    uint64_t fichas[OS2SEM_MAX_ESPERAS];

    s->alarma = 0;   /* the alarm that went off left the slot empty */
    s->alarma_valida = 1;
    if (!o->ahora(o->ctx, &t)) {
        s->alarma_valida = 0;
        return;
    }
    for (i = 0; i < OS2SEM_MAX_PROCS; i++) {
        if (s->p[i].proc == 0)
            continue;
        for (k = 0; k < OS2SEM_MAX_SEMS; k++) {
            struct os2sem_entrada *e = &s->p[i].e[k];

            if (!e->usada || e->nesperas == 0)
                continue;
            /* Out of the queue first (the rest keep their order), then the replies. */
            for (j = 0, n = 0; j < e->nesperas; j++) {
                if (vencida(&e->espera[j], t))
                    fichas[n++] = e->espera[j].ficha;
                else
                    e->espera[j - n] = e->espera[j];
            }
            e->nesperas -= n;
            for (j = 0; j < n; j++)
                o->responder(o->ctx, fichas[j], ERROR_TIMEOUT);
        }
    }
    rearmar(s, o);
}

void os2sem_hilo_fin(struct os2sem *s, uint32_t slot, uint64_t proc, struct os2sem_quien q,
                     const struct os2sem_ops *o)
{
    struct os2sem_proceso *t;
    uint64_t fichas[OS2SEM_MAX_ESPERAS];
    uint32_t k, j, n;

    if (slot >= OS2SEM_MAX_PROCS || proc == 0 || s->p[slot].proc != proc)
        return;   /* no table: the process never created a mutex */
    t = &s->p[slot];
    for (k = 0; k < OS2SEM_MAX_SEMS; k++) {
        struct os2sem_entrada *e = &t->e[k];

        if (!e->usada)
            continue;
        /* Its own waits first: out of the queue, tokens dropped without a reply. */
        for (j = 0, n = 0; j < e->nesperas; j++) {
            if (mismo(e->espera[j].quien, q))
                fichas[n++] = e->espera[j].ficha;
            else
                e->espera[j - n] = e->espera[j];
        }
        e->nesperas -= n;
        for (j = 0; j < n; j++)
            o->descartar(o->ctx, fichas[j]);
        if (e->estado != OS2SEM_POSEIDO || !mismo(e->dueno, q))
            continue;
        /* Owner died: the history stays by value, and every wait gets 105 once, out of the queue first. */
        e->estado = OS2SEM_DUENO_MUERTO;
        e->cuenta = 1;
        n = e->nesperas;
        for (j = 0; j < n; j++)
            fichas[j] = e->espera[j].ficha;
        e->nesperas = 0;
        for (j = 0; j < n; j++)
            o->responder(o->ctx, fichas[j], ERROR_SEM_OWNER_DIED);
    }
    rearmar(s, o);
}

int os2sem_interrupt(struct os2sem *s, uint32_t slot, uint64_t proc, struct os2sem_quien q,
                     const struct os2sem_ops *o, uint64_t *ficha)
{
    struct os2sem_proceso *t;
    uint32_t k, j;

    if (slot >= OS2SEM_MAX_PROCS || proc == 0 || s->p[slot].proc != proc)
        return 0;
    t = &s->p[slot];
    for (k = 0; k < OS2SEM_MAX_SEMS; k++) {
        struct os2sem_entrada *e = &t->e[k];

        if (!e->usada)
            continue;
        for (j = 0; j < e->nesperas; j++) {
            if (!mismo(e->espera[j].quien, q))
                continue;
            *ficha = e->espera[j].ficha;
            for (; j + 1 < e->nesperas; j++)
                e->espera[j] = e->espera[j + 1];
            e->nesperas--;
            rearmar(s, o);
            return 1;
        }
    }
    return 0;
}

void os2sem_terminando(struct os2sem *s, uint32_t slot, uint64_t proc, struct os2sem_quien uno,
                       const struct os2sem_ops *o)
{
    struct os2sem_proceso *t;
    uint32_t k, j;

    if (slot >= OS2SEM_MAX_PROCS || proc == 0 || s->p[slot].proc != proc)
        return;
    t = &s->p[slot];
    for (k = 0; k < OS2SEM_MAX_SEMS; k++) {
        struct os2sem_entrada *e = &t->e[k];
        uint32_t n = e->nesperas;
        uint64_t fichas[OS2SEM_MAX_ESPERAS];

        if (!e->usada)
            continue;
        e->nesperas = 0;   /* out of the queue and the deadlines before the tokens are dropped */
        for (j = 0; j < n; j++)
            fichas[j] = e->espera[j].ficha;
        for (j = 0; j < n; j++)
            o->descartar(o->ctx, fichas[j]);
        /* The owner passes to thread 1 with its count: a single change, no owner died (D-250, 5). */
        if (e->estado == OS2SEM_POSEIDO && !mismo(e->dueno, uno))
            e->dueno = uno;
    }
    rearmar(s, o);
}

void os2sem_proceso_fin(struct os2sem *s, uint32_t slot, uint64_t proc, const struct os2sem_ops *o)
{
    struct os2sem_proceso *t;
    uint32_t k, j;

    if (slot >= OS2SEM_MAX_PROCS || proc == 0 || s->p[slot].proc != proc)
        return;
    t = &s->p[slot];
    for (k = 0; k < OS2SEM_MAX_SEMS; k++) {
        struct os2sem_entrada *e = &t->e[k];
        uint32_t n = e->nesperas;
        uint64_t fichas[OS2SEM_MAX_ESPERAS];

        e->nesperas = 0;   /* out of the queue and the deadlines before the tokens are dropped */
        for (j = 0; j < n; j++)
            fichas[j] = e->espera[j].ficha;
        for (j = 0; j < n; j++)
            o->descartar(o->ctx, fichas[j]);
        e->usada = 0;
        e->gen = 0;
        e->estado = OS2SEM_LIBRE;
        e->cuenta = 0;
    }
    t->proc = 0;
    rearmar(s, o);
}
