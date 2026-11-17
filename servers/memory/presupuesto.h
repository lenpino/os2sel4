/*
 * Budgets of the memory server (Spec S10, R4; D-211): the critical reserve
 * of the infrastructure, the quota of every space for the commits of the
 * application and the shared rest, each with its part of objects (4 KB) and
 * of slots. The partition is by counters, not by physical deposits: an
 * object of a free list is charged to the budget that asks for it, and a
 * table retained in its free list keeps counting against the critical reserve
 * while it is retained (D-83: tables are never destroyed).
 *
 * Every object of a space is created and returned through pres_nuevo and
 * pres_soltar, with its class:
 * - PRES_USUARIO: a frame committed by the application (vmctl or vm without
 *   INTERNAL), charged to the quota of its space and to the shared rest.
 * - PRES_INTERNO: an infrastructure frame (internal region of D-205, page map
 *   of D-86, sentinel of D-212), charged to the critical reserve and, as
 *   accounting only, to the internal frames of its space.
 * - PRES_TABLA: a paging table, charged to the critical reserve when it is
 *   created from the pool and to the tables of its space while it is active.
 * Space 0 is the global infrastructure (permanent tables of memory and the
 * tables of the load window).
 */

#pragma once

#include <stdint.h>

#include "objetos.h"
#include "os_tipos.h"

enum pres_clase { PRES_USUARIO, PRES_INTERNO, PRES_TABLA };

/* Cause of a NO_MEMORY (vmctl.space_stats, last_failure). */
enum pres_causa {
    PRES_NINGUNA = 0,
    PRES_CUOTA = 1,             /* quota of the space */
    PRES_RESTO = 2,             /* objects of the shared rest */
    PRES_RANURAS = 3,           /* slots of the shared rest */
    PRES_CRITICA = 4,           /* objects of the critical reserve */
    PRES_CRITICA_RANURAS = 5,   /* slots of the critical reserve */
    PRES_CAPACIDAD = 6,         /* the pool or the CNode, with budget left */
};

/* A budget of [memory_policy]: min(max(base × percent / 100, min), max). */
struct pres_regla {
    uint32_t percent;
    uint64_t min, max;
};

struct pres_politica {
    struct pres_regla critica, cuota, ranuras;   /* bytes, bytes and slots */
};

/* Effective values, in objects (4 KB) or slots. */
struct pres_valores {
    uint64_t pool;             /* pages of the pool */
    uint64_t objetos;          /* objects that fit in the slots */
    uint64_t capacidad;        /* the smaller of both */
    uint64_t minimo;           /* absolute minimum of the critical reserve */
    uint64_t critica, critica_ranuras;
    uint64_t cuota;
    uint64_t resto, resto_ranuras;
};

/* Accounting of a space (vmctl.space_stats). */
struct pres_cuenta {
    uint32_t usuario, interno, tablas;
    uint32_t causa;   /* of the last NO_MEMORY of the space */
};

/*
 * Absolute minimum of the critical reserve, in objects: the permanent tables
 * of memory, one page of the load window and the infrastructure of one guest
 * space with one thread (page map, its tables, EPT root, epoch pages, sentinel and the
 * internal regions of lib/os2exec/internas.h with their tables, page 0 of the
 * LDT included since Spec H6b, R3). Computed
 * from the same constants that the infrastructure uses. Since R5 and R7 it
 * also counts the epoch pages and what the creation of threads adds.
 */
uint64_t pres_minimo(void);

/*
 * Effective values of pol for a pool of pool pages and objetos objects. The
 * configuration may raise the minimum, never lower it. Returns 0, or a
 * message that says what does not fit.
 */
const char *pres_calcular(const struct pres_politica *pol, uint64_t pool, uint64_t objetos, struct pres_valores *v);

/*
 * Computes the budgets of the generated policy (GEN_POLICY_*) with the pool of
 * objetos.c, logs them on COM2 («memoria: presupuestos ...») and charges to
 * the global infrastructure the tables that obj_init already created. Returns
 * OS_OK, or OS_NO_MEMORY after logging what does not fit.
 */
enum os_status pres_init(void);

/* Like pres_init with another policy (host tests). */
enum os_status pres_init_con(const struct pres_politica *pol);

/*
 * New object of type t for space espacio (0 = global) and class c. para
 * names the use in the COM2 warning of an exhausted critical reserve
 * («memoria: reserva crítica agotada ...», D-211). Returns OS_OK or
 * OS_NO_MEMORY (the cause is kept in the account of the space), or
 * OS_INTERNAL.
 */
enum os_status pres_nuevo(enum obj_tipo t, uint32_t espacio, enum pres_clase c, const char *para, uint32_t *k);

/* Returns object k and removes its charge (a table stays in the critical reserve). */
void pres_soltar(uint32_t k);

/* Account of space espacio (0 = global infrastructure). */
const struct pres_cuenta *pres_cuenta(uint32_t espacio);

/* Clears the cause of the last failure of a new space. */
void pres_espacio_nuevo(uint32_t espacio);

/* Effective values and objects in use of the critical reserve and the shared rest. */
const struct pres_valores *pres_valores(void);
uint64_t pres_critica_usada(void);
uint64_t pres_resto_usado(void);
