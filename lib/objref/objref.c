/*
 * Referencias de un servidor dueño (Spec S8, R5; D-122). Ver objref.h.
 */

#include "objref.h"

void objref_init(struct objref_tabla *t, struct objref_ent *e, uint32_t max, uint32_t *vigente, uint32_t max_pids)
{
    uint32_t i;

    t->e = e;
    t->max = max;
    t->n = 0;
    t->vigente = vigente;
    t->max_pids = max_pids;
    for (i = 0; i < max; i++)
        e[i].usada = 0;
    for (i = 0; i < max_pids; i++)
        vigente[i] = 0;
}

/* Entrada de (índice del PID, índice del handle), o -1. */
static int buscar(const struct objref_tabla *t, uint32_t pid, uint32_t indice)
{
    uint32_t i;

    for (i = 0; i < t->max; i++) {
        const struct objref_ent *x = &t->e[i];

        if (x->usada && os_procid_index(x->proc) == pid && os_handle_index(x->h) == indice)
            return (int)i;
    }
    return -1;
}

enum os_status objref_alta(struct objref_tabla *t, os_procid_t proc, os_handle_t h, os_objid_t obj, uint32_t rights)
{
    uint32_t pid = os_procid_index(proc), i;
    int k;

    if (pid >= t->max_pids)
        return OS_INVALID_ARGUMENT;
    if ((rights & ~OBJREF_DERECHOS) != 0)
        return OS_ACCESS_DENIED;
    k = buscar(t, pid, os_handle_index(h));
    if (k < 0) {
        for (i = 0; i < t->max && t->e[i].usada; i++)
            ;
        if (i == t->max)
            return OS_QUOTA_EXCEEDED;
        k = (int)i;
        t->n++;
    }
    t->e[k].usada = 1;
    t->e[k].proc = proc;
    t->e[k].h = h;
    t->e[k].obj = obj;
    t->e[k].rights = rights;
    t->vigente[pid] = os_procid_gen(proc);
    return OS_OK;
}

void objref_baja(struct objref_tabla *t, os_procid_t proc, os_handle_t h)
{
    int k = buscar(t, os_procid_index(proc), os_handle_index(h));

    if (k < 0 || os_procid_v(t->e[k].proc) != os_procid_v(proc) || os_handle_v(t->e[k].h) != os_handle_v(h))
        return;
    t->e[k].usada = 0;
    t->n--;
}

uint32_t objref_baja_total(struct objref_tabla *t, os_procid_t proc)
{
    uint32_t i, n = 0;

    for (i = 0; i < t->max; i++) {
        if (t->e[i].usada && os_procid_v(t->e[i].proc) == os_procid_v(proc)) {
            t->e[i].usada = 0;
            n++;
        }
    }
    t->n -= n;
    return n;
}

enum os_status objref_validar(const struct objref_tabla *t, uint32_t pid, os_handle_t h, uint32_t derecho,
                              os_objid_t *obj)
{
    int k;

    if (pid >= t->max_pids)
        return OS_INVALID_HANDLE;
    k = buscar(t, pid, os_handle_index(h));
    if (k < 0 || os_procid_gen(t->e[k].proc) != t->vigente[pid] || os_handle_v(t->e[k].h) != os_handle_v(h))
        return OS_INVALID_HANDLE;
    if ((t->e[k].rights & derecho) != derecho)
        return OS_ACCESS_DENIED;
    *obj = t->e[k].obj;
    return OS_OK;
}
