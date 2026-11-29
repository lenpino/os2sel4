/*
 * Client route cache (Spec S8, R7; D-123). See objclient.h.
 *
 * The spinlock is a safeguard: in milestone 4 there is one thread per
 * process; its replacement is decided with DosCreateThread (Spec S8, «Riesgos»).
 */

#include "objclient.h"

static struct objclient_ent *cache;
static uint32_t n_cache;
static objclient_query_fn consultar;
static uint32_t consultas;
static volatile int cerrojo;

static void tomar(void)
{
    while (__atomic_exchange_n(&cerrojo, 1, __ATOMIC_ACQUIRE) != 0)
        while (__atomic_load_n(&cerrojo, __ATOMIC_RELAXED) != 0)
            ;
}

static void soltar(void)
{
    __atomic_store_n(&cerrojo, 0, __ATOMIC_RELEASE);
}

void objclient_init(struct objclient_ent *e, uint32_t n, objclient_query_fn query)
{
    uint32_t i;

    for (i = 0; i < n; i++)
        e[i].valida = 0;
    cache = e;
    n_cache = n;
    consultar = query;
    consultas = 0;
    cerrojo = 0;
}

enum os_status objclient_route(uint32_t index, uint32_t *server, os_handle_t *h)
{
    uint32_t owner = 0, rights = 0, attrs = 0;
    os_handle_t nuevo;
    enum os_status st;

    if (index >= n_cache || consultar == 0)
        return OS_INVALID_HANDLE;
    tomar();
    if (cache[index].valida) {
        *server = cache[index].owner;
        *h = cache[index].h;
        soltar();
        return OS_OK;
    }
    soltar();
    __atomic_fetch_add(&consultas, 1u, __ATOMIC_RELAXED);   /* threads miss outside the lock */
    st = consultar(index, &nuevo, &owner, &rights, &attrs);
    if (st == OS_INVALID_ARGUMENT || st == OS_NOT_FOUND)
        st = OS_INVALID_HANDLE;   /* for the router, the index does not exist */
    if (st != OS_OK)
        return st;
    tomar();
    cache[index].owner = owner;
    cache[index].h = nuevo;
    cache[index].valida = 1;
    soltar();
    *server = owner;
    *h = nuevo;
    return OS_OK;
}

void objclient_forget(uint32_t index)
{
    if (index >= n_cache)
        return;
    tomar();
    cache[index].valida = 0;
    soltar();
}

uint32_t objclient_queries(void)
{
    return __atomic_load_n(&consultas, __ATOMIC_RELAXED);
}
