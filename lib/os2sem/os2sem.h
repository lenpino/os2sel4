/*
 * Private mutex semaphores of the OS/2 personality (Spec SM; D-216 to D-219,
 * D-246). Standalone C, without seL4: the OS/2 server calls it, and the host
 * tests call it directly. R2 has the table of handles per process,
 * DosCreateMutexSem, DosCloseMutexSem and DosQueryMutexSem; request and
 * release come in R3 and the deadlines in R4.
 *
 * The HMTX is opaque (D-113, D-217): (generation << 16) | (index + 1) in a
 * table of the calling process, separate from the handles of objects. The
 * generation of an entry grows each time it is reused, so a closed handle
 * never matches a later one. The numeric form is not promised to the guest;
 * SEMMTX compares return codes, not handle values.
 *
 * Who owns a mutex is stored by value: PID, OS/2 TID and generation of the
 * thread record (D-208), never a pointer to a thread record (D-219, 2). The
 * data of an owner that died stay in the object as history (D-246, 3).
 *
 * Every function returns the APIRET and takes the process by its table slot
 * and its procid (the two differ over time: a slot is reused, a procid never).
 * A table is cleared when its slot is first used by a procid other than the
 * previous one, so no handle survives into the next process of the slot.
 */

#pragma once

#include <stdint.h>

#include "gen_cspace.h"

#define OS2SEM_MAX_PROCS GEN_OS2_MAX_PROCS   /* processes of the personality (D-199) */
#define OS2SEM_MAX_SEMS GEN_OS2_MAX_SEMS     /* os2_max_sems of servers.toml (D-217) */

/* DosCreateMutexSem: flAttr bit (docs/fuentes.md, row «Semáforo mutex»). */
#define OS2SEM_DC_SEM_SHARED 0x01u

/* Thread that owns or asks: values, not references (D-219, 2). */
struct os2sem_quien {
    uint32_t pid;   /* PID of the process (index of its procid) */
    uint32_t tid;   /* OS/2 TID */
    uint32_t gen;   /* generation of the thread record (D-208) */
};

enum os2sem_estado {
    OS2SEM_LIBRE = 0,        /* no owner, count 0 */
    OS2SEM_POSEIDO = 1,      /* a live owner and its count */
    OS2SEM_DUENO_MUERTO = 2, /* owner died (D-246): dueno and cuenta are history */
};

/* One handle and its object (in SM the object has a single reference, D-219, 1). */
struct os2sem_entrada {
    uint32_t usada;
    uint32_t gen;                 /* generation of the entry; never 0 once used */
    uint32_t estado;              /* enum os2sem_estado */
    struct os2sem_quien dueno;    /* owner, or the owner that died */
    uint32_t cuenta;              /* recursion count (1 in owner died) */
};

struct os2sem_proceso {
    uint64_t proc;                /* procid of the process that uses the table, or 0 */
    struct os2sem_entrada e[OS2SEM_MAX_SEMS];
};

struct os2sem {
    struct os2sem_proceso p[OS2SEM_MAX_PROCS];
};

void os2sem_init(struct os2sem *s);

/*
 * DosCreateMutexSem for the thread q of the process in slot. named is the raw
 * pszName, attr is flAttr and owned is fState. Returns 87 for a bit of attr
 * other than DC_SEM_SHARED, 50 for a name or DC_SEM_SHARED (a temporary
 * deviation of os2sel4, not IBM semantics: D-219, 6), 290 if the table of the
 * process is full and 8 for a slot that does not exist; otherwise 0 and the
 * HMTX in *hmtx, owned by q with count 1 if owned is nonzero. hmtx_in is the
 * guest value of *phmtx: on every error *hmtx is hmtx_in, so the guest keeps
 * what it had.
 */
uint32_t os2sem_crear(struct os2sem *s, uint32_t slot, uint64_t proc, struct os2sem_quien q, uint32_t named,
                      uint32_t attr, uint32_t owned, uint32_t hmtx_in, uint32_t *hmtx);

/*
 * DosCloseMutexSem: 6 for an invalid handle (also a closed one), 301 for a
 * mutex that has an owner, and 0 for a free one or one in owner died (the
 * last one observed, D-246); a closed handle is gone for good.
 */
uint32_t os2sem_cerrar(struct os2sem *s, uint32_t slot, uint64_t proc, uint32_t hmtx);

/*
 * DosQueryMutexSem (D-246, 4). pid_in, tid_in and count_in are the guest
 * values of the three outputs; the API writes only what D-246 observed, and
 * the rest come back as they came in:
 *   free            0: pid and tid as they came, count 0
 *   owned           0: pid, tid and count of the owner
 *   owner died      105: pid and tid of the dead owner, count 1
 *   invalid handle  6: the three as they came (nothing written)
 * (D-246, 4, as refined by the second run of SEMMTX on 4 November 2026.)
 */
uint32_t os2sem_consultar(struct os2sem *s, uint32_t slot, uint64_t proc, uint32_t hmtx, uint32_t pid_in,
                          uint32_t tid_in, uint32_t count_in, uint32_t *pid, uint32_t *tid, uint32_t *count);
