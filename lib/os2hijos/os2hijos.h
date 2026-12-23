/*
 * Child processes of the OS/2 personality (Spec H7, R2; D-26, D-286; HIJOS,
 * docs/fuentes.md, rows «Procesos, handles, pipes y excepciones» and
 * «Observado en ArcaOS 20.45, 25 de noviembre de 2026»). The relation
 * parent-child, the RESULTCODES, the modes of DosExecPgm and DosWaitChild live
 * in the personality (D-286, 1); proc stays neutral. The deferred replies are
 * tokens of the bank of the personality (D-286, 2): this module keeps them
 * and says which reply goes to which token; the server sends them.
 *
 * A node is a process created by DosExecPgm, or one of the startup list (no
 * parent). A node outlives its process while:
 *   - it holds a result not collected yet (EXEC_ASYNCRESULT): until a
 *     DosWaitChild takes it or its parent ends;
 *   - it has live descendants: as an anchor of the tree of its parent
 *     (DCWA_PROCESSTREE, case «nieto» of HIJOS), until they end.
 * Semantics (the observed ones in HIJOS; the rest is inferred and marked):
 *   - EXEC_SYNC: the parent thread waits (a token); the end of the child
 *     answers it with its codes. Not seen by DosWaitChild (inferred).
 *   - EXEC_ASYNC: the child counts as a live child (NOWAIT 129); it leaves no
 *     result, and a wait on it ends with 128 when it ends (HIJOS,
 *     2026-11-25b).
 *   - EXEC_ASYNCRESULT: the result stays until a DosWaitChild takes it.
 *   - pid 0: any child; the oldest result first (inferred); no child, 128.
 *   - A pid that is not a child (or a collected one), 128.
 *   - A parent that ends drops the results of its children, which keep
 *     running (HIJOS, «nieto»).
 *   - DCWA_PROCESSTREE on X: 129 (NOWAIT) while X or a descendant lives,
 *     even if X was collected; when all ended, X's result if it is still
 *     there, else 128 (inferred). With pid 0 it acts like DCWA_PROCESS
 *     (inferred).
 *   - DosKillProcess: a live child, or with the tree also its live
 *     descendants; else 303.
 *
 * Neutral code with no external symbols.
 */

#pragma once

#include <stdint.h>

/* bsedos.h (docs/fuentes.md, «Procesos, handles, pipes y excepciones»). */
#define OS2HIJOS_EXEC_SYNC 0u
#define OS2HIJOS_EXEC_ASYNC 1u
#define OS2HIJOS_EXEC_ASYNCRESULT 2u
#define OS2HIJOS_DCWA_PROCESS 0u
#define OS2HIJOS_DCWA_PROCESSTREE 1u
#define OS2HIJOS_DCWW_WAIT 0u
#define OS2HIJOS_DCWW_NOWAIT 1u
#define OS2HIJOS_DKP_PROCESSTREE 0u
#define OS2HIJOS_DKP_PROCESS 1u

/* bseerr.h and cp1.inf (toc:1947, toc:706). */
#define OS2HIJOS_ERROR_NOT_ENOUGH_MEMORY 8u
#define OS2HIJOS_ERROR_INVALID_DATA 13u
#define OS2HIJOS_ERROR_WAIT_NO_CHILDREN 128u
#define OS2HIJOS_ERROR_CHILD_NOT_COMPLETE 129u
#define OS2HIJOS_ERROR_INVALID_PROCID 303u

#define OS2HIJOS_DIFERIDA 0xFFFFFFFEu   /* the reply was deferred: the server does not answer */
#define OS2HIJOS_SIN_MODO 0xFFu         /* a process of the startup list: no parent, no mode */

#ifndef OS2HIJOS_NODOS
#define OS2HIJOS_NODOS 64u      /* live processes, held results and anchors */
#endif
#ifndef OS2HIJOS_ESPERAS
#define OS2HIJOS_ESPERAS 240u   /* pending DosWaitChild: one per OS/2 thread (16 × 15) */
#endif

struct os2hijos_nodo {
    uint8_t usado;
    uint8_t vivo;               /* its process runs */
    uint8_t modo;               /* OS2HIJOS_EXEC_* or OS2HIJOS_SIN_MODO */
    uint8_t con_resultado;      /* ended, with a result not collected (EXEC_ASYNCRESULT) */
    uint8_t recogido;           /* its result was taken, or dropped: only an anchor */
    uint32_t pid;               /* the PID that the guest sees */
    uint64_t procid;            /* the full identity (with generation) */
    int32_t padre;              /* node of the parent, or -1 */
    uint32_t orden;             /* order of the end, for pid 0 (oldest first) */
    uint32_t terminate, result;
    uint64_t ficha_sync;        /* token of the EXEC_SYNC of the parent, or 0 */
};

struct os2hijos_espera {
    uint8_t usado;
    uint32_t accion;
    uint32_t pid;
    int32_t padre;              /* node of the waiting process */
    uint64_t ficha;
};

struct os2hijos {
    struct os2hijos_nodo nodo[OS2HIJOS_NODOS];
    struct os2hijos_espera espera[OS2HIJOS_ESPERAS];
    uint32_t orden;
};

/* A reply to send: to a DosWaitChild, or (sync = 1) to the EXEC_SYNC of a DosExecPgm. */
struct os2hijos_respuesta {
    uint64_t ficha;
    uint32_t sync;
    uint32_t apiret;
    uint32_t terminate, result, pid;
};

/* Deferral of the request in progress: guardar returns its token, or 0 if the bank is full. */
struct os2hijos_diferir {
    uint64_t (*guardar)(void *ctx);
    void *ctx;
};

void os2hijos_init(struct os2hijos *h);

/*
 * A new process: procid, its pid and the mode of its creation, with its
 * parent padre (procid, 0 for the startup list). Returns 0, or -1 if the
 * table is full (the caller gives ERROR_NO_PROC_SLOTS) or the parent is
 * unknown.
 */
int os2hijos_alta(struct os2hijos *h, uint64_t padre, uint64_t procid, uint32_t pid, uint32_t modo);

/* The token of the EXEC_SYNC of the parent of procid (taken after the creation). */
void os2hijos_ficha_sync(struct os2hijos *h, uint64_t procid, uint64_t ficha);

/*
 * The end of procid with its codes. Leaves in r (room for OS2HIJOS_ESPERAS +
 * 1) the replies it makes due, and returns how many: the EXEC_SYNC of its
 * parent, and the DosWaitChild that this end satisfies. The pending waits of
 * procid itself (it was the parent) are not here: os2hijos_fichas_de takes
 * them first.
 */
uint32_t os2hijos_fin(struct os2hijos *h, uint64_t procid, uint32_t terminate, uint32_t result,
                      struct os2hijos_respuesta *r);

/*
 * The tokens that procid holds as a waiting parent (its DosWaitChild and the
 * EXEC_SYNC it waits on a child), in f (room for OS2HIJOS_ESPERAS + 1), no
 * longer pending. Returns how many. The server drops them unanswered (its
 * threads are stopped, D-209). The child of an EXEC_SYNC keeps running.
 */
uint32_t os2hijos_fichas_de(struct os2hijos *h, uint64_t procid, uint64_t *f);

/*
 * DosWaitChild of procid: an APIRET with the codes and the pid in *out, or
 * OS2HIJOS_DIFERIDA after saving the token of d. ERROR_NOT_ENOUGH_MEMORY if
 * the bank or the table of waits is full (an implementation error).
 */
uint32_t os2hijos_esperar(struct os2hijos *h, uint64_t procid, uint32_t accion, uint32_t opcion, uint32_t pid,
                          const struct os2hijos_diferir *d, struct os2hijos_respuesta *out);

/*
 * A signal interrupts the pending DosWaitChild whose deferred reply is
 * ficha (Spec H10, H10d, rule 6): the wait leaves the table, unanswered; the
 * server answers it 95. Returns 1, or 0 if no pending wait has that token
 * (it was answered or dropped before). The EXEC_SYNC of a DosExecPgm is
 * never interrupted (D-346, 3) and is not looked at.
 */
int os2hijos_interrupt(struct os2hijos *h, uint64_t ficha);

/*
 * DosKillProcess of procid: leaves in m (room for OS2HIJOS_NODOS) the procids
 * of the live processes to end with TC_KILLPROCESS, and their count in *n.
 * Returns 0, ERROR_INVALID_DATA (action) or ERROR_INVALID_PROCID.
 */
uint32_t os2hijos_matar(const struct os2hijos *h, uint64_t procid, uint32_t accion, uint32_t pid, uint64_t *m,
                        uint32_t *n);

/* Nodes in use (for the leak checks). */
uint32_t os2hijos_en_uso(const struct os2hijos *h);
