/*
 * Per-process handle tables of the objects server (Spec S8, R6; D-111,
 * D-113, D-122, D-124). Handle = index (bits 0-31) and generation (bits
 * 32-63); the generation of an entry grows when it is freed, so an old handle
 * is not valid even if the index is reused. Standalone C, without seL4:
 * tested in the host (test/objects/). The caller provides the storage.
 *
 * An entry goes through three states: free, reserved (while objects waits for
 * the reply of the owner's objref.add) and occupied (published). Only an
 * occupied one is visible to query and close (D-119: it is published after
 * the owner accepts). A fourth state, pending, keeps the owner of a
 * reference that objects could not drop after an open (BUG-002): invisible
 * to query and close, it is dropped with objref.drop_all at proclife.exit.
 *
 * Every occupied entry keeps the word of the personality (attrs; Spec H7,
 * R3; D-294), which this module stores, copies and frees with the entry but
 * never interprets: the masks of tabla_fijar_attrs come from the caller.
 */

#pragma once

#include <stdint.h>

#include "os_tipos.h"

#define TABLA_MENOR_LIBRE 0xFFFFFFFFu   /* install: the lowest free index */

enum tabla_estado {
    TABLA_LIBRE = 0,
    TABLA_RESERVADA,
    TABLA_OCUPADA,
    TABLA_PENDIENTE,
};

struct tabla_ent {
    uint32_t gen;
    uint32_t estado;        /* enum tabla_estado */
    uint32_t owner;         /* id of the owner server */
    uint32_t rights;
    uint32_t attrs;         /* word of the personality (D-294); 0 while free */
    os_objid_t obj;
};

struct tabla_proc {
    int viva;
    int nueva;              /* created by the reservation in flight (BUG-008) */
    os_procid_t proc;
    uint32_t n;             /* reserved or occupied entries */
    struct tabla_ent *e;    /* max_handles entries */
};

struct tabla {
    uint32_t max_procs, max_handles;
    struct tabla_proc *p;   /* max_procs */
    struct tabla_ent *ents; /* max_procs × max_handles */
    uint32_t usados;        /* occupied entries in total */
    uint32_t procs;         /* live tables */
};

void tabla_init(struct tabla *t, struct tabla_proc *p, struct tabla_ent *ents, uint32_t max_procs,
                uint32_t max_handles);

/*
 * install, first part: reserves the index (exact, or the lowest free one
 * with TABLA_MENOR_LIBRE) in the table of proc, which is created if missing.
 * Leaves the handle in *h. Returns OS_OK, OS_INVALID_ARGUMENT (PID index or
 * handle index out of range), OS_ALREADY_EXISTS (exact index occupied),
 * OS_QUOTA_EXCEEDED (table full) or OS_NOT_FOUND (there is a table of
 * another generation of that PID index).
 */
enum os_status tabla_reservar(struct tabla *t, os_procid_t proc, uint32_t index, os_handle_t *h);

/* install, second part: the owner accepted; the reserved entry is published with attrs. */
void tabla_publicar(struct tabla *t, os_procid_t proc, os_handle_t h, uint32_t owner, os_objid_t obj,
                    uint32_t rights, uint32_t attrs);

/*
 * inherit (Spec H7, R3; D-287): creates the empty live table of proc, so that
 * a child that inherits nothing still has a table for its opens. OS_OK,
 * OS_INVALID_ARGUMENT (bad procid) or OS_ALREADY_EXISTS (the PID index has a
 * live table, of this or of another generation).
 */
enum os_status tabla_crear(struct tabla *t, os_procid_t proc);

/*
 * set_attrs (D-294): attrs = (attrs & ~mask) | (value & mask) on the occupied
 * entry of the index in the table of pid. OS_OK, OS_NOT_FOUND (no table),
 * OS_INVALID_ARGUMENT (index out of range) or OS_INVALID_HANDLE (entry not
 * occupied).
 */
enum os_status tabla_fijar_attrs(struct tabla *t, uint32_t pid, uint32_t index, uint32_t mask, uint32_t value);

/*
 * install or open, second part: the owner rejected; the reserved entry goes
 * back to free. The table is deleted only if this reservation created it; a
 * table that existed before, even empty, stays (BUG-008).
 */
void tabla_cancelar(struct tabla *t, os_procid_t proc, os_handle_t h);

/*
 * open, second part: the owner keeps a reference that objects could not
 * drop; the reserved entry becomes pending with its owner (BUG-002).
 */
void tabla_pendiente(struct tabla *t, os_procid_t proc, os_handle_t h, uint32_t owner);

/*
 * query: occupied entry of the index in the table of PID index pid (badge).
 * Returns OS_OK with *e, OS_NOT_FOUND (no table), OS_INVALID_ARGUMENT (index
 * out of range) or OS_INVALID_HANDLE (entry not occupied).
 */
enum os_status tabla_consultar(const struct tabla *t, uint32_t pid, uint32_t index, const struct tabla_ent **e,
                               os_handle_t *h);

/*
 * close, first part: occupied entry of h (index and generation) in the table
 * of pid. Returns OS_OK with *e, OS_NOT_FOUND (no table) or OS_INVALID_HANDLE
 * (index out of range, entry not occupied or another generation).
 */
enum os_status tabla_validar(const struct tabla *t, uint32_t pid, os_handle_t h, const struct tabla_ent **e);

/* close, second part: frees the entry of h; its generation grows. */
void tabla_liberar(struct tabla *t, uint32_t pid, os_handle_t h);

/* Live table of proc (same index and generation), or NULL. */
struct tabla_proc *tabla_de(struct tabla *t, os_procid_t proc);

/*
 * proc_exit: distinct owners with occupied or pending entries in table tp, in
 * owners (up to max); returns how many.
 */
uint32_t tabla_duenos(const struct tabla_proc *tp, uint32_t max_handles, uint32_t *owners, uint32_t max);

/*
 * proc_exit: the owner accepted objref.drop_all; frees the occupied and
 * pending entries of owner in tp. The table stays, so a retry still finds
 * the owners whose drop failed (D-198, BUG-002).
 */
void tabla_soltar_dueno(struct tabla *t, struct tabla_proc *tp, uint32_t owner);

/* proc_exit, end: deletes the table of proc. The generations are kept. */
void tabla_borrar(struct tabla *t, struct tabla_proc *tp);
