/*
 * Simulated backend of the host tests of the memory server (Spec S10, R1 and
 * R4): objetos.h (objects with a free list per type, as objetos.c), arch.h,
 * lib/sel4arch and the seL4 invocations, which record every frame mapping and
 * unmapping, and what memory.c links but the tests never run. The real
 * memory.c, mapeo.c, presupuesto.c and reservas.c run over it.
 */

#pragma once

#include <stdint.h>

#include "gen_cspace.h"
#include "gen_transport.h"
#include "os_tipos.h"
#include "sel4/sel4.h"

/* Failures of the test (falla prints and counts). */
extern int fallos;
void falla(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void exigir(const char *paso, enum os_status st, enum os_status esperado);

/* Recorded events. */
enum evento_tipo { EV_MAPA_INVITADO, EV_MAPA_HOST, EV_DESMAPA };
struct evento {
    enum evento_tipo tipo;
    seL4_CPtr cap;
    uint64_t dir;
};
extern struct evento eventos[];
extern unsigned n_eventos;

/* >= 0: frames still handed out before obj_nuevo gives NO_MEMORY; -1, no limit. */
extern int fallar_frames;

/* Simulated pool: its pages (obj_capacidad). */
extern uint64_t sim_pool_paginas;

/* COM2 of memory (kal42_puts), since the last sim_salida_borrar. */
const char *sim_salida(void);
void sim_salida_borrar(void);

/* Callers. */
extern const struct gen_caller PERSONALIDAD, PROC;
