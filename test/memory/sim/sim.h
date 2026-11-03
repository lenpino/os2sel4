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
#include "objetos.h"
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

/*
 * Model of the seL4 state (D-240): which caps are mapped and where, which
 * copies of a host cap exist in the load window, and which of the objects are
 * in their free list. Every invocation updates it, and obj_soltar reports an
 * object that goes back to its list while it is still mapped or has live
 * copies, so a test checks the effect on the resources and not only that a
 * function was called.
 */
/* Cap of the frame mapped in vspace at dir, or 0. */
seL4_CPtr sim_mapeado_en(seL4_CPtr vspace, uint64_t dir);
/* Cap of the table mapped in vspace at dir, or 0. */
seL4_CPtr sim_tabla_en(seL4_CPtr vspace, uint64_t dir);
/* Number of tables of the type mapped in vspace at dir. */
unsigned sim_tablas_en(enum obj_tipo tipo, seL4_CPtr vspace, uint64_t dir);
/* Number of live mappings (frames and tables) and of live copies in the load window. */
unsigned sim_mapeos_vivos(void);
unsigned sim_copias_vivas(void);
/* Is cap mapped? */
int sim_mapeado(seL4_CPtr cap);
/* Is object k in the free list of its type? */
int sim_en_lista(uint32_t k);

/*
 * Controlled error injection: after `despues` successful invocations of op,
 * the next one gives err (once). memoria_error does not fail the test while
 * sim_errores_esperados is set; it counts the errors seen in sim_errores_vistos.
 */
enum sim_op { SIM_MAPA_INVITADO, SIM_MAPA_HOST, SIM_COPIA, SIM_TABLA, SIM_NOPS };
void sim_inyectar(enum sim_op op, unsigned despues, seL4_Error err);
void sim_inyectar_limpiar(void);   /* cancels the injections not yet fired */
extern int sim_errores_esperados;
extern unsigned sim_errores_vistos;

/* COM2 of memory (kal42_puts), since the last sim_salida_borrar. */
const char *sim_salida(void);
void sim_salida_borrar(void);

/* Callers. */
extern const struct gen_caller PERSONALIDAD, PROC;
