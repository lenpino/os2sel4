/*
 * Stress test of lib/epoch with pthreads (Spec S10, R5a; D-213), built once
 * with ThreadSanitizer and once with ASan and UBSan. LECTORES readers repeat
 * spans (epoch_enter, load the page map entry, read the whole frame with
 * plain loads, epoch_exit) while the collector commits a frame, retires it
 * (map invalid, epoch_retire) and reclaims the retired frames whose condition
 * (E) holds, writing them with plain stores. If the protocol let a frame be
 * reclaimed while a reader accesses it, the reader would see a torn frame or
 * a FREE state, and ThreadSanitizer would report the race between the plain
 * accesses: the only order between them is the one of the seq_cst atomics.
 *
 * With CONTROL_SIN_CONDICION (negative control, make control) the collector
 * reclaims without evaluating (E): the test must fail.
 */

#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>

#include "epoch.h"

#define LECTORES 3
#define FRAMES 8
#define PALABRAS 64
#define CICLOS 20000

enum { LIBRE, VIVO, RETIRADO };

static struct epoch_global global;
static struct epoch_slots ranuras;
static _Atomic int32_t mapa = -1;            /* frame of the page, or -1 */
static _Atomic uint32_t estado[FRAMES];
static uint64_t datos[FRAMES][PALABRAS];     /* the frames: plain memory */
static _Atomic uint64_t violaciones, accesos, recuperados;
static _Atomic int fin;

static void *lector(void *arg)
{
    uint32_t k = (uint32_t)(uintptr_t)arg;

    while (!atomic_load(&fin)) {
        int32_t f;

        epoch_enter(&global, &ranuras, k);
        f = atomic_load(&mapa);
        if (f >= 0) {
            uint64_t v = datos[f][0];
            unsigned i;

            if (atomic_load(&estado[f]) == LIBRE)
                atomic_fetch_add(&violaciones, 1);
            for (i = 1; i < PALABRAS; i++) {
                if (datos[f][i] != v)
                    atomic_fetch_add(&violaciones, 1);
            }
            if (atomic_load(&estado[f]) == LIBRE)
                atomic_fetch_add(&violaciones, 1);
            atomic_fetch_add(&accesos, 1);
        }
        epoch_exit(&ranuras, k);
    }
    return NULL;
}

static void llenar(int32_t f, uint64_t v)
{
    unsigned i;

    for (i = 0; i < PALABRAS; i++)
        datos[f][i] = v;
}

int main(void)
{
    pthread_t h[LECTORES];
    int32_t libres[FRAMES], n_libres = 0, ret_f[FRAMES];
    uint64_t ret_t[FRAMES];
    unsigned n_ret = 0, i, j, c;

    epoch_init(&global, &ranuras);
    for (i = 0; i < FRAMES; i++)
        libres[n_libres++] = (int32_t)i;
    for (i = 0; i < LECTORES; i++)
        pthread_create(&h[i], NULL, lector, (void *)(uintptr_t)i);
    for (c = 1; c <= CICLOS; c++) {
        int32_t f;

        /* Reclamation (E) of the retired frames, without blocking; then a free frame. */
        for (i = 0; i < n_ret;) {
#ifdef CONTROL_SIN_CONDICION
            if (1) {
#else
            if (epoch_reclaimable(&ranuras, ret_t[i])) {
#endif
                atomic_store(&estado[ret_f[i]], LIBRE);
                llenar(ret_f[i], 0xDEADDEADDEADDEADull);   /* zeroed or poisoned for another space */
                libres[n_libres++] = ret_f[i];
                ret_f[i] = ret_f[--n_ret];
                ret_t[i] = ret_t[n_ret];
                atomic_fetch_add(&recuperados, 1);
            } else {
                i++;
            }
        }
        if (n_libres == 0) {
            sched_yield();
            c--;
            continue;
        }
        f = libres[--n_libres];
        llenar(f, c);
        atomic_store(&estado[f], VIVO);
        atomic_store(&mapa, f);
        for (j = 0; j < 50; j++)
            sched_yield();
        /* Retirement: map invalid (the EPT and its sentinel are not modelled), then G. */
        atomic_store(&mapa, -1);
        atomic_store(&estado[f], RETIRADO);
        ret_f[n_ret] = f;
        ret_t[n_ret++] = epoch_retire(&global);
    }
    atomic_store(&fin, 1);
    for (i = 0; i < LECTORES; i++)
        pthread_join(h[i], NULL);
    printf("estrés de épocas: %u ciclos, %llu accesos, %llu frames recuperados, %llu violaciones\n", (unsigned)CICLOS,
           (unsigned long long)atomic_load(&accesos), (unsigned long long)atomic_load(&recuperados),
           (unsigned long long)atomic_load(&violaciones));
    return atomic_load(&violaciones) != 0 || atomic_load(&accesos) == 0 || atomic_load(&recuperados) == 0;
}
