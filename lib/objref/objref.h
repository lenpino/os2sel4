/*
 * References of an owner server (Spec S8, R5; D-122, D-124, D-125). objects
 * registers them with objref.add and removes them with objref.drop and
 * objref.drop_all; the owner validates every io operation with them without
 * additional IPC. Standalone C, without seL4: tested in the host (test/objref/).
 *
 * A reference is identified by (PID index, handle index): the badge only
 * carries the PID index (D-55, D-132). For the process generation, the table
 * keeps the current one of each index (that of the last add) and a reference
 * of another generation is not valid.
 */

#pragma once

#include <stdint.h>

#include "os_tipos.h"

/* Neutral rights (Spec S8, «Servicio objects»). */
#define OBJREF_READ 0x1u
#define OBJREF_WRITE 0x2u
#define OBJREF_SEEK 0x4u
#define OBJREF_QUERY 0x8u
#define OBJREF_DERECHOS (OBJREF_READ | OBJREF_WRITE | OBJREF_SEEK | OBJREF_QUERY)

struct objref_ent {
    int usada;
    os_procid_t proc;
    os_handle_t h;
    os_objid_t obj;
    uint32_t rights;
};

/* Table with caller storage: max entries and max_pids indices. */
struct objref_tabla {
    struct objref_ent *e;
    uint32_t max, n;
    uint32_t *vigente;       /* current generation per PID index */
    uint32_t max_pids;
};

void objref_init(struct objref_tabla *t, struct objref_ent *e, uint32_t max, uint32_t *vigente, uint32_t max_pids);

/*
 * objref.add: registers the reference. One of (PID index, handle index) that
 * already exists is replaced. Returns OS_OK, OS_ACCESS_DENIED (reserved
 * rights), OS_QUOTA_EXCEEDED (table full) or OS_INVALID_ARGUMENT (PID index
 * out of range).
 */
enum os_status objref_alta(struct objref_tabla *t, os_procid_t proc, os_handle_t h, os_objid_t obj, uint32_t rights);

/* objref.drop: removes the reference with that procid and that handle, if any. */
void objref_baja(struct objref_tabla *t, os_procid_t proc, os_handle_t h);

/* objref.drop_all: removes those of the process; returns how many. */
uint32_t objref_baja_total(struct objref_tabla *t, os_procid_t proc);

/*
 * Validates an io operation of the badge process (index pid) on h: a
 * reference of that PID index and handle index, of the current process
 * generation and of the generation of h; otherwise OS_INVALID_HANDLE. If any
 * of the rights in derecho is missing, OS_ACCESS_DENIED (derecho 0: existence
 * only). Leaves the object in *obj.
 */
enum os_status objref_validar(const struct objref_tabla *t, uint32_t pid, os_handle_t h, uint32_t derecho,
                              os_objid_t *obj);
