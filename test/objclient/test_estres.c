/*
 * Stress test of lib/objclient (BUG-003): threads that miss the cache at the
 * same time count every query to objects. Built twice by the Makefile, with
 * ThreadSanitizer (the counter must not be a data race) and with ASan and
 * UBSan. Each thread forgets and routes its own index, so the only shared
 * state is the cache and the counter.
 */

#define _POSIX_C_SOURCE 200809L   /* pthread_barrier_t under -std=c11 */

#include <pthread.h>
#include <stdint.h>
#include <stdio.h>

#include "objclient.h"

#define HILOS 4u
#define VUELTAS 10000u

static struct objclient_ent cache[HILOS];
static pthread_barrier_t salida;
static int fallas;

static enum os_status consultar(uint32_t index, os_handle_t *h, uint32_t *owner, uint32_t *rights,
                                uint32_t *attrs)
{
    *attrs = 0;
    *h = os_handle_make(index, 1);
    *owner = 1;
    *rights = 0xFu;
    return OS_OK;
}

static void *hilo(void *arg)
{
    uint32_t index = (uint32_t)(uintptr_t)arg, server, i;
    os_handle_t h;

    pthread_barrier_wait(&salida);
    for (i = 0; i < VUELTAS; i++) {
        objclient_forget(index);
        if (objclient_route(index, &server, &h) != OS_OK || server != 1 || os_handle_index(h) != index)
            __atomic_fetch_add(&fallas, 1, __ATOMIC_RELAXED);
    }
    return 0;
}

int main(void)
{
    pthread_t t[HILOS];
    uintptr_t i;

    objclient_init(cache, HILOS, consultar);
    if (pthread_barrier_init(&salida, 0, HILOS) != 0)
        return 1;
    for (i = 0; i < HILOS; i++)
        if (pthread_create(&t[i], 0, hilo, (void *)i) != 0)
            return 1;
    for (i = 0; i < HILOS; i++)
        pthread_join(t[i], 0);
    printf("estres objclient: %u consultas, %u esperadas, %d fallas\n", objclient_queries(), HILOS * VUELTAS,
           fallas);
    return objclient_queries() != HILOS * VUELTAS || fallas != 0;
}
