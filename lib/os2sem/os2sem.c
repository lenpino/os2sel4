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
    return OS2SEM_DIFERIDA;
}

uint32_t os2sem_liberar(struct os2sem *s, uint32_t slot, uint64_t proc, struct os2sem_quien q, uint32_t hmtx,
                        const struct os2sem_ops *o)
{
    struct os2sem_proceso *t = tabla(s, slot, proc);
    struct os2sem_entrada *e = t != 0 ? buscar(t, hmtx) : 0;
    struct os2sem_espera w;
    uint32_t i;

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
    /* The first waiter leaves the queue and owns the mutex before it is answered. */
    w = e->espera[0];
    for (i = 1; i < e->nesperas; i++)
        e->espera[i - 1] = e->espera[i];
    e->nesperas--;
    e->dueno = w.quien;
    e->cuenta = 1;
    o->responder(o->ctx, w.ficha, 0);
    return 0;
}
