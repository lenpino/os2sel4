/* Concurrent cache misses must not race on the shared query counter. */
#include <assert.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include "objclient.h"

#define THREADS 4
#define ROUNDS 10000
static struct objclient_ent entries[THREADS];
static pthread_barrier_t start;

static enum os_status query(uint32_t index, os_handle_t *h, uint32_t *owner, uint32_t *rights,
                                uint32_t *attrs)
{
    *attrs = 0;
    *h = os_handle_make(index, 1);
    *owner = 1;
    *rights = 2;
    return OS_OK;
}

static void *worker(void *arg)
{
    uint32_t index = (uint32_t)(uintptr_t)arg, owner;
    os_handle_t h;
    pthread_barrier_wait(&start);
    for (unsigned i = 0; i < ROUNDS; i++) {
        objclient_forget(index);
        assert(objclient_route(index, &owner, &h) == OS_OK);
    }
    return NULL;
}

int main(void)
{
    pthread_t threads[THREADS];
    objclient_init(entries, THREADS, query);
    assert(pthread_barrier_init(&start, NULL, THREADS) == 0);
    for (uintptr_t i = 0; i < THREADS; i++)
        assert(pthread_create(&threads[i], NULL, worker, (void *)i) == 0);
    for (unsigned i = 0; i < THREADS; i++)
        assert(pthread_join(threads[i], NULL) == 0);
    printf("queries=%u expected=%u\n", objclient_queries(), THREADS * ROUNDS);
    assert(objclient_queries() == THREADS * ROUNDS);
    return 0;
}
