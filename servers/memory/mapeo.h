/*
 * Mappings of the memory spaces (Spec S5; amendment S8, R4; D-18, D-75,
 * D-77, D-81, D-82, D-84, D-86, D-131). A space belongs to one of two
 * backends:
 *
 * - Guest (MAPEO_INVITADO, D-75): every committed page is a frame mapped in
 *   the EPT of the process (slot 1024 + pid × 2), at the guest address, and
 *   in the host window of its task (slot 1025 + pid × 2), at
 *   KAL42_GUEST_WINDOW + address. It keeps the page map (D-86).
 * - Native (MAPEO_NATIVO): the frame is mapped in the VSpace of the task
 *   (slot 1025 + pid × 2, D-56) at the requested address, inside
 *   [MAPEO_NATIVO_BASE, MAPEO_NATIVO_BASE + 4 GB).
 *
 * Tables are created on first use and returned when the space is destroyed.
 * The load window is a region of the personality VSpace (slot 6) where
 * load_map maps transient copies of guest frames.
 */

#pragma once

#include <stdint.h>

#include "gen_cspace.h"
#include "os_tipos.h"

#define MAPEO_GB 4u                /* size of a space: 4 GB */
#define MAPEO_REGIONES 2048u       /* 2 MB regions (one level 1 table per side) */
#define MAPEO_MAPA_FRAMES 64u      /* D-86 page map: 256 KB */
#define MAPEO_TABLAS_MAPA_TAREA 2u /* its tables in the task, levels 2 and 1 */
#define MAPEO_TABLAS_VENTANA_MIN 2u /* load window: its level 2 table and one of level 1 */
#define MAPEO_EPOCA_FRAMES 2u      /* epoch pages of a guest space: G and the slots (Spec S10, R5b) */
#define MAPEO_TABLAS_XFER_TAREA 2u /* transfer windows: level 2 and level 1 tables in the task (Spec S11) */
/*
 * Level 1 tables of a server with window that a space uses (one more if the
 * windows of a PID straddle 2 MB); they belong to the 2 MB region (mapeo.c).
 */
#define MAPEO_TABLAS_XFER_SERVIDOR 2u

/* Backends (kind of vmctl.space_create). */
#define MAPEO_INVITADO 1u
#define MAPEO_NATIVO 2u
#define MAPEO_NATIVO_BASE 0x0000005000000000ull

/*
 * Sentinel of a guest space (D-212): one EPT page outside the arenas, in the
 * system region, never visible to the guest nor in the page map. seL4 17.0.0
 * runs invept when it maps an EPT frame but not when it unmaps one
 * (src/arch/x86/kernel/ept.c): unmapping and mapping the sentinel again after
 * a batch of unmaps flushes the translations of every VPID of that EPT.
 */
#define MAPEO_CENTINELA 0xF8000000u

/*
 * Tables of a space. Values are object indices (0 = no table). Named by
 * level (objetos.h): a table of level n maps 2^(12 + 9 n) bytes.
 */
struct mapeo_proc {
    uint32_t pid;
    uint32_t kind;                     /* MAPEO_INVITADO or MAPEO_NATIVO */
    uint32_t mapa[MAPEO_MAPA_FRAMES];     /* page map frames (D-86, guest only) */
    uint32_t mapa_table_2, mapa_table_1;  /* their tables in the task */
    uint32_t guest_table_3;               /* guest space (guest only) */
    uint32_t guest_table_2[MAPEO_GB];
    uint32_t host_table_2[MAPEO_GB];      /* host window (guest) or VSpace of the task (native) */
    uint16_t region[MAPEO_REGIONES];      /* 1 + index in the region table, or 0 */
    uint32_t centinela;                   /* sentinel frame (D-212, guest only), or 0 */
    int invalidar;                        /* a guest frame was unmapped since the last invept */
    /*
     * Epochs (Spec S10, R5b; D-213, guest only): the frames of G and of the
     * slots; the frames unmapped in the current batch, waiting for their t;
     * the RETIRED(t) frames, in order of t; and the counters of
     * vmctl.space_stats.
     */
    uint32_t epoca_g, epoca_s;
    uint32_t pendientes;
    uint32_t retirados, retirados_fin;
    uint32_t n_retirados, recuperados;
    /*
     * Transfer windows (Spec S11, R1; D-221, D-222): for every thread slot, the
     * frames of its window (0 = no window), the tables of the task and, per
     * server with window, the 2 MB regions whose level 1 table it uses
     * (region + 1, 0 = none; BUG-007).
     */
    uint32_t xfer[GEN_MAX_THREADS][GEN_WINDOW_PAGES];
    uint32_t xfer_table_2, xfer_table_1;
    uint32_t xfer_srv_region[GEN_WINDOW_N + 1][MAPEO_TABLAS_XFER_SERVIDOR];
};

/*
 * Creates the permanent tables of the page map in the memory VSpace. Every
 * object of mapeo.c goes through presupuesto.h (Spec S10, R4; D-211): frames
 * of the application, internal frames and tables, charged to their space.
 */
enum os_status mapeo_init(void);

/* Tables that mapeo_init creates (minimum of the critical reserve, D-211). */
uint32_t mapeo_tablas_permanentes(void);

/*
 * Prepares m for the space of pid. Guest: creates the level 3 table of the
 * guest space and maps it in the guest space of the process, and creates the page map (D-86), read-write in
 * memory and read-only at KAL42_PAGE_MAP of the task. Native: nothing to
 * create. Returns OS_OK, OS_NO_MEMORY or OS_INTERNAL (the slot has no usable
 * EPT). On failure, m may be half built: the caller uses mapeo_destruir.
 */
enum os_status mapeo_crear(struct mapeo_proc *m, uint32_t pid, uint32_t kind);

/*
 * Creates a zeroed frame and maps it at vaddr (page aligned, within the
 * backend range), writable by the process only if escritura. Guest: in the
 * EPT and read-write in the host window, and marks the page in the map
 * unless interna (an internal region of D-205 is not committed nor writable
 * in the map). Returns OS_OK, OS_NO_MEMORY (budget, pool or slots),
 * OS_QUOTA_EXCEEDED (2 MB regions) or OS_INTERNAL.
 */
enum os_status mapeo_pagina(struct mapeo_proc *m, uint64_t vaddr, int escritura, int interna);

/*
 * Unmaps the frame at vaddr, if any, returns it (with its copies in the load
 * window) and clears the page in the map.
 */
void mapeo_quitar(struct mapeo_proc *m, uint64_t vaddr);

/*
 * Guest only: creates the sentinel frame and maps it read-only at
 * MAPEO_CENTINELA of the guest space (D-212). The caller has reserved that
 * page. Returns OS_OK, OS_NO_MEMORY, OS_QUOTA_EXCEEDED or OS_INTERNAL.
 */
enum os_status mapeo_centinela(struct mapeo_proc *m);

/*
 * If a guest frame was unmapped since the last call, unmaps and maps the
 * sentinel again, which runs a single-context invept (D-212), and then
 * retires the frames of the batch: t = epoch_retire(G) and they become
 * RETIRED(t) (D-213: the map was already invalid and the EPT invalidated).
 * Called before answering every operation that may unmap.
 */
void mapeo_invalidar(struct mapeo_proc *m);

/*
 * Reclaims the RETIRED(t) frames of m whose condition (E) holds
 * (epoch_reclaimable): out of the host window, revoked and back to their
 * list, where they are zeroed when handed out again. Never blocks. Returns
 * how many it reclaimed.
 */
uint32_t mapeo_recuperar(struct mapeo_proc *m);

/*
 * B2 of D-213 (Spec S13, R1; D-251, 3): S[k] = 0 in the epoch page of the
 * guest space m, whose TCB k the caller stopped for good. INVALID_ARGUMENT for
 * a space without epoch pages (native) or k >= EPOCH_SLOTS.
 */
enum os_status mapeo_epoca_limpiar(struct mapeo_proc *m, uint32_t k);

/*
 * Spec S11, R1 (D-221): creates the transfer window of slot k of m and maps it,
 * read-write, in the task and in every server with window = true, charged to
 * the quota of the space (D-211). With a window already there, it does nothing
 * (*creada = 0); with a new one, *creada = 1. Returns OS_OK, OS_NO_MEMORY or
 * OS_INTERNAL; on failure nothing of this call is left.
 */
enum os_status mapeo_ventana_crear(struct mapeo_proc *m, uint32_t k, uint32_t *creada);

/* Unmaps the window of slot k everywhere and returns its frames; no window: nothing (D-221). */
void mapeo_ventana_quitar(struct mapeo_proc *m, uint32_t k);

/* Object of the frame mapped at vaddr, or 0. */
uint32_t mapeo_frame(const struct mapeo_proc *m, uint64_t vaddr);

/*
 * Unmaps everything and returns frames and tables (D-84), after quiesce: the
 * RETIRED frames are reclaimed without evaluating (E). m ends up empty.
 */
void mapeo_destruir(struct mapeo_proc *m);

/*
 * Load window (D-82), guest only: maps read-write the pages of [addr, addr +
 * size), already committed in m, in contiguous pages of the window (first
 * hole) and leaves in *off the offset of the first one. Returns OS_OK,
 * OS_QUOTA_EXCEEDED (no hole), OS_NO_MEMORY, OS_INVALID_ADDRESS (page not
 * committed) or OS_INTERNAL.
 */
enum os_status ventana_mapear(const struct mapeo_proc *m, uint64_t addr, uint64_t size, uint64_t *off);

/* Removes from the load window all the mappings of pid. */
void ventana_quitar(uint32_t pid);
