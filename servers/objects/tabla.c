/*
 * Per-process handle tables of the objects server (Spec S8, R6; D-124). See
 * tabla.h.
 */

#include "tabla.h"

void tabla_init(struct tabla *t, struct tabla_proc *p, struct tabla_ent *ents, uint32_t max_procs,
                uint32_t max_handles)
{
    uint32_t i;

    t->max_procs = max_procs;
    t->max_handles = max_handles;
    t->p = p;
    t->ents = ents;
    t->usados = t->procs = 0;
    for (i = 0; i < max_procs; i++) {
        p[i].viva = 0;
        p[i].nueva = 0;
        p[i].n = 0;
        p[i].e = &ents[(uint64_t)i * max_handles];
    }
    for (i = 0; i < max_procs * max_handles; i++) {
        ents[i].gen = 0;
        ents[i].estado = TABLA_LIBRE;
        ents[i].attrs = 0;
    }
}

struct tabla_proc *tabla_de(struct tabla *t, os_procid_t proc)
{
    uint32_t i = os_procid_index(proc);

    if (i >= t->max_procs || !t->p[i].viva || os_procid_v(t->p[i].proc) != os_procid_v(proc))
        return 0;
    return &t->p[i];
}

enum os_status tabla_reservar(struct tabla *t, os_procid_t proc, uint32_t index, os_handle_t *h)
{
    uint32_t i = os_procid_index(proc), k;
    struct tabla_proc *tp;

    if (i == 0 || i >= t->max_procs || (os_procid_v(proc) >> 24 & 0xFFu) != 0)
        return OS_INVALID_ARGUMENT;
    if (index != TABLA_MENOR_LIBRE && index >= t->max_handles)
        return OS_INVALID_ARGUMENT;
    tp = &t->p[i];
    if (tp->viva && os_procid_v(tp->proc) != os_procid_v(proc))
        return OS_NOT_FOUND;   /* table of another generation without proc_exit */
    if (index == TABLA_MENOR_LIBRE) {
        for (k = 0; k < t->max_handles && tp->e[k].estado != TABLA_LIBRE; k++)
            ;
        if (k == t->max_handles)
            return OS_QUOTA_EXCEEDED;
    } else {
        k = index;
        if (tp->e[k].estado != TABLA_LIBRE)
            return OS_ALREADY_EXISTS;
    }
    if (!tp->viva) {
        tp->viva = 1;
        tp->proc = proc;
        tp->n = 0;
        tp->nueva = 1;
        t->procs++;
    }
    tp->e[k].estado = TABLA_RESERVADA;
    tp->n++;
    *h = os_handle_make(k, tp->e[k].gen);
    return OS_OK;
}

/* Entry of h in tp if it is in the requested state and with its generation, or NULL. */
static struct tabla_ent *entrada(struct tabla_proc *tp, uint32_t max, os_handle_t h, uint32_t estado)
{
    uint32_t k = os_handle_index(h);

    if (k >= max || tp->e[k].estado != estado || tp->e[k].gen != os_handle_gen(h))
        return 0;
    return &tp->e[k];
}

void tabla_publicar(struct tabla *t, os_procid_t proc, os_handle_t h, uint32_t owner, os_objid_t obj,
                    uint32_t rights, uint32_t attrs)
{
    struct tabla_proc *tp = tabla_de(t, proc);
    struct tabla_ent *e = tp ? entrada(tp, t->max_handles, h, TABLA_RESERVADA) : 0;

    if (e == 0)
        return;
    tp->nueva = 0;
    e->estado = TABLA_OCUPADA;
    e->owner = owner;
    e->obj = obj;
    e->rights = rights;
    e->attrs = attrs;
    t->usados++;
}

enum os_status tabla_crear(struct tabla *t, os_procid_t proc)
{
    uint32_t i = os_procid_index(proc);
    struct tabla_proc *tp;

    if (i == 0 || i >= t->max_procs || (os_procid_v(proc) >> 24 & 0xFFu) != 0)
        return OS_INVALID_ARGUMENT;
    tp = &t->p[i];
    if (tp->viva)
        return OS_ALREADY_EXISTS;
    tp->viva = 1;
    tp->proc = proc;
    tp->n = 0;
    tp->nueva = 0;
    t->procs++;
    return OS_OK;
}

enum os_status tabla_fijar_attrs(struct tabla *t, uint32_t pid, uint32_t index, uint32_t mask, uint32_t value)
{
    struct tabla_ent *e;

    if (pid >= t->max_procs || !t->p[pid].viva)
        return OS_NOT_FOUND;
    if (index >= t->max_handles)
        return OS_INVALID_ARGUMENT;
    e = &t->p[pid].e[index];
    if (e->estado != TABLA_OCUPADA)
        return OS_INVALID_HANDLE;
    e->attrs = (e->attrs & ~mask) | (value & mask);
    return OS_OK;
}

void tabla_cancelar(struct tabla *t, os_procid_t proc, os_handle_t h)
{
    struct tabla_proc *tp = tabla_de(t, proc);
    struct tabla_ent *e = tp ? entrada(tp, t->max_handles, h, TABLA_RESERVADA) : 0;

    if (e == 0)
        return;
    e->estado = TABLA_LIBRE;   /* never published: the generation does not change */
    tp->n--;
    if (tp->n == 0 && tp->nueva) {
        tp->viva = 0;          /* the table was created for this reservation */
        t->procs--;
    }
    tp->nueva = 0;
}

void tabla_pendiente(struct tabla *t, os_procid_t proc, os_handle_t h, uint32_t owner)
{
    struct tabla_proc *tp = tabla_de(t, proc);
    struct tabla_ent *e = tp ? entrada(tp, t->max_handles, h, TABLA_RESERVADA) : 0;

    if (e == 0)
        return;
    tp->nueva = 0;
    e->estado = TABLA_PENDIENTE;
    e->owner = owner;
    e->rights = 0;
}

enum os_status tabla_consultar(const struct tabla *t, uint32_t pid, uint32_t index, const struct tabla_ent **e,
                               os_handle_t *h)
{
    const struct tabla_proc *tp;

    if (pid >= t->max_procs || !t->p[pid].viva)
        return OS_NOT_FOUND;
    if (index >= t->max_handles)
        return OS_INVALID_ARGUMENT;
    tp = &t->p[pid];
    if (tp->e[index].estado != TABLA_OCUPADA)
        return OS_INVALID_HANDLE;
    *e = &tp->e[index];
    *h = os_handle_make(index, tp->e[index].gen);
    return OS_OK;
}

enum os_status tabla_validar(const struct tabla *t, uint32_t pid, os_handle_t h, const struct tabla_ent **e)
{
    struct tabla_ent *x;

    if (pid >= t->max_procs || !t->p[pid].viva)
        return OS_NOT_FOUND;
    x = entrada(&t->p[pid], t->max_handles, h, TABLA_OCUPADA);
    if (x == 0)
        return OS_INVALID_HANDLE;
    *e = x;
    return OS_OK;
}

void tabla_liberar(struct tabla *t, uint32_t pid, os_handle_t h)
{
    struct tabla_ent *e;

    if (pid >= t->max_procs || !t->p[pid].viva)
        return;
    e = entrada(&t->p[pid], t->max_handles, h, TABLA_OCUPADA);
    if (e == 0)
        return;
    e->estado = TABLA_LIBRE;
    e->attrs = 0;   /* the word goes away with its handle (D-294, 4) */
    e->gen++;   /* an old handle is not valid even if the index is reused (D-113) */
    t->p[pid].n--;
    t->usados--;
}

uint32_t tabla_duenos(const struct tabla_proc *tp, uint32_t max_handles, uint32_t *owners, uint32_t max)
{
    uint32_t k, j, n = 0;

    for (k = 0; k < max_handles; k++) {
        if (tp->e[k].estado != TABLA_OCUPADA && tp->e[k].estado != TABLA_PENDIENTE)
            continue;
        for (j = 0; j < n && owners[j] != tp->e[k].owner; j++)
            ;
        if (j == n && n < max)
            owners[n++] = tp->e[k].owner;
    }
    return n;
}

void tabla_soltar_dueno(struct tabla *t, struct tabla_proc *tp, uint32_t owner)
{
    uint32_t k;

    for (k = 0; k < t->max_handles; k++) {
        struct tabla_ent *e = &tp->e[k];

        if (e->owner != owner || (e->estado != TABLA_OCUPADA && e->estado != TABLA_PENDIENTE))
            continue;
        if (e->estado == TABLA_OCUPADA) {
            t->usados--;
            e->gen++;
        }
        e->estado = TABLA_LIBRE;
        e->attrs = 0;
        tp->n--;
    }
}

void tabla_borrar(struct tabla *t, struct tabla_proc *tp)
{
    uint32_t k;

    for (k = 0; k < t->max_handles; k++) {
        if (tp->e[k].estado == TABLA_OCUPADA) {
            t->usados--;
            tp->e[k].gen++;
        }
        tp->e[k].estado = TABLA_LIBRE;
        tp->e[k].attrs = 0;
    }
    tp->n = 0;
    tp->viva = 0;
    t->procs--;
}
