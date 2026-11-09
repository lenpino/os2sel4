/*
 * Objects of the memory server (Spec S5, "Frames, caps y tablas"; D-54,
 * D-83; amendment S8): frames of the spaces and tables of the guest space,
 * the host window, the native VSpaces and the load window, created on demand
 * from the pool of Untypeds and reused through a free list per type.
 *
 * All objects are 4 KB. Object k (1 .. OBJ_MAX - 1) takes two fixed slots of
 * the memory CNode: the first is its cap (the one mapped in the guest space,
 * or the table one) and the second, only for frames, the copy mapped in the
 * host window. The transient copies of the load window derive from the
 * second one and have their own slot region.
 */

#pragma once

#include <sel4/sel4.h>
#include <stdint.h>

#include "gen_cspace.h"
#include "os_tipos.h"

/* Slot layout from 4096 (Spec S5). */
#define RANURAS_MEMORIA (1u << GEN_CNODE_BITS_MEMORY)
#define VENTANA_PAGINAS (1u << (GEN_LOAD_WINDOW_BITS - 12))
#define RANURA_VENTANA 4096u                              /* + load window page */
/*
 * Spec S11 (D-222): every frame of a transfer window is mapped once per server
 * with window = true; the first uses the host copy, each other server has its
 * own copy in this region: one slot per page, window and extra server.
 */
#define RANURA_XFER (RANURA_VENTANA + VENTANA_PAGINAS)
#define XFER_EXTRA (GEN_WINDOW_N > 1 ? GEN_WINDOW_N - 1u : 0u)
#define XFER_RANURAS ((uint32_t)GEN_MAX_TASKS * GEN_MAX_THREADS * GEN_WINDOW_PAGES * XFER_EXTRA)
#define RANURA_OBJETOS (RANURA_XFER + XFER_RANURAS)  /* + 2k y + 2k + 1 */
#define OBJ_MAX ((RANURAS_MEMORIA - RANURA_OBJETOS) / 2)

_Static_assert(RANURA_OBJETOS < RANURAS_MEMORIA, "la ventana de carga no deja ranuras para objetos");

/*
 * Object types (Spec SP, R6; D-182): frames and paging tables by space and
 * level. Host tables are those of a VSpace (host window, native VSpace, load
 * window and the memory VSpace itself); guest tables, those of the guest
 * space of an OS/2 process. Levels count from the leaf: a table of level n
 * maps 2^(12 + 9 n) bytes (level 1, 2 MB; level 2, 1 GB; level 3, 512 GB).
 * Only arch/<arch>/ translates them to seL4 object types (arch_obj_type).
 */
enum obj_tipo {
    OBJ_FRAME = 1,
    OBJ_GUEST_TABLE_3,
    OBJ_GUEST_TABLE_2,
    OBJ_GUEST_TABLE_1,
    OBJ_HOST_TABLE_2,
    OBJ_HOST_TABLE_1,
    OBJ_NTIPOS,
};

/* Tables that obj_init creates (the temporary mapping, levels 2 and 1). */
#define OBJ_TABLAS_INICIALES 2u

/*
 * Reads the pool from the boot page and prepares the temporary mapping used
 * to zero reused frames. Returns a neutral status.
 */
enum os_status obj_init(void);

/* Pages of the pool and objects that fit in the slots (Spec S10, R4; D-211). */
void obj_capacidad(uint64_t *pool_paginas, uint64_t *objetos);

/*
 * Diagnostics of the pool (vmctl.pool_stats, Spec S10, R4): index of the
 * Untyped in use, number of pool Untypeds, size of the one in use (0 if all
 * are exhausted) and bytes handed out from it.
 */
void obj_pool(uint32_t *actual, uint32_t *total, uint64_t *bytes, uint64_t *usados);

/*
 * New object of type t in *k: from the free list or created from the pool. A
 * frame is handed out zeroed, with its two caps and reference count 1.
 * Returns OS_OK, OS_NO_MEMORY (pool or slots exhausted; since Spec S10, R4,
 * D-211, also the slots) or OS_INTERNAL. The spaces go through presupuesto.h.
 */
enum os_status obj_nuevo(enum obj_tipo t, uint32_t *k);

/*
 * Returns object k to the free list of its type. A frame first loses a
 * reference and only goes back to the list when it reaches 0 (D-83). Its
 * caps must already be unmapped.
 */
void obj_soltar(uint32_t k);

/* Cap of the object (guest space or table) and, for frames, that of the host window. */
static inline seL4_CPtr obj_cap(uint32_t k)
{
    return RANURA_OBJETOS + 2 * (seL4_CPtr)k;
}

static inline seL4_CPtr obj_cap_host(uint32_t k)
{
    return RANURA_OBJETOS + 2 * (seL4_CPtr)k + 1;
}

/* vmctl.stats counters. */
uint64_t obj_frames_libres(void);
uint64_t obj_frames_usados(void);

/*
 * Counters of type t (vmctl.stats, tables): created from the pool
 * (cumulative) and retained in its free list. Active = creados - retenidos.
 */
void obj_conteo(enum obj_tipo t, uint32_t *creados, uint32_t *retenidos);

/* Logs on COM2 an unexpected seL4 error («memoria: ...»). */
void memoria_error(const char *donde, seL4_Error err);

/* Status of a seL4 error: OS_NO_MEMORY if memory is lacking, OS_INTERNAL otherwise. */
enum os_status estado_de(seL4_Error err);
