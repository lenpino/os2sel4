/*
 * Private mutex semaphores of the OS/2 personality (Spec SM; D-216 to D-219,
 * D-246). Standalone C, without seL4: the OS/2 server calls it, and the host
 * tests call it directly. R2 has the table of handles per process,
 * DosCreateMutexSem, DosCloseMutexSem and DosQueryMutexSem; R3 adds
 * DosRequestMutexSem and DosReleaseMutexSem with the waits as deferred replies;
 * R4 adds the deadlines and the single alarm that serves them (D-218); the end
 * of threads and processes comes in R5.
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

#include <stdbool.h>
#include <stdint.h>

#include "gen_cspace.h"

/* The sizes can be made smaller for a host test that hashes the whole state (test/h10d/). */
#ifndef OS2SEM_MAX_PROCS
#define OS2SEM_MAX_PROCS GEN_OS2_MAX_PROCS   /* processes of the personality (D-199) */
#endif
#ifndef OS2SEM_MAX_SEMS
#define OS2SEM_MAX_SEMS GEN_OS2_MAX_SEMS     /* os2_max_sems of servers.toml (D-217) */
#endif

/* DosCreateMutexSem: flAttr bit (docs/fuentes.md, row «Semáforo mutex»). */
#define OS2SEM_DC_SEM_SHARED 0x01u

/* Thread that owns or asks: values, not references (D-219, 2). */
struct os2sem_quien {
    uint32_t pid;   /* PID of the process (index of its procid) */
    uint32_t tid;   /* OS/2 TID */
    uint32_t gen;   /* generation of the thread record (D-208) */
};

/* DosRequestMutexSem, deadline as the monitor sends it (Spec SM; D-218, D-247). */
#define OS2SEM_PLAZO_INMEDIATO 0u                 /* SEM_IMMEDIATE_RETURN */
#define OS2SEM_PLAZO_INDEFINIDO UINT64_MAX        /* SEM_INDEFINITE_WAIT */
/* Recursion limit of the owner: one more gives 103 (SEMMTX, ArcaOS 20.45, 4 November 2026). */
#define OS2SEM_CUENTA_MAX 65535u
/* Waits of one mutex: a thread waits for at most one, so the other threads of the process bound it. */
#ifndef OS2SEM_MAX_ESPERAS
#define OS2SEM_MAX_ESPERAS (GEN_MAX_THREADS - 1u)
#endif
/* Result of os2sem_pedir when the reply was deferred: the server does not answer (as OS2EXEC_ESPERA_DIFERIDA). */
#define OS2SEM_DIFERIDA 0xFFFFFFFEu

enum os2sem_estado {
    OS2SEM_LIBRE = 0,        /* no owner, count 0 */
    OS2SEM_POSEIDO = 1,      /* a live owner and its count */
    OS2SEM_DUENO_MUERTO = 2, /* owner died (D-246): dueno and cuenta are history */
};

/*
 * A wait, by value (D-219, 2): the thread (PID, TID and generation of its
 * record), the token of its deferred reply (with the generation of D-200) and
 * its deadline: an absolute instant, or OS2SEM_PLAZO_INDEFINIDO. A wait of 0
 * never gets here. The deadline belongs to the wait, never to the alarm
 * (D-218, 3): the alarm only wakes the server up.
 */
struct os2sem_espera {
    struct os2sem_quien quien;
    uint64_t ficha;
    uint64_t plazo;
};

/*
 * What os2sem needs from the server (a simulated one in the host tests):
 * guardar defers the request in progress and returns the token of its reply,
 * or 0 if the bank of deferred replies is full; responder sends the APIRET of a
 * deferred reply; ahora reads the clock (clock_now) and returns false if it
 * fails; armar calls time.alarm with an instant (0 cancels) and returns false
 * if it fails; descartar drops the token of a wait without answering it (the
 * thread that held it is gone, R5). A wait leaves the queue and the deadlines
 * before it is answered or dropped.
 */
struct os2sem_ops {
    void *ctx;
    uint64_t (*guardar)(void *ctx);
    void (*responder)(void *ctx, uint64_t ficha, uint32_t rc);
    bool (*ahora)(void *ctx, uint64_t *t);
    bool (*armar)(void *ctx, uint64_t instante);
    void (*descartar)(void *ctx, uint64_t ficha);
};

/* One handle and its object (in SM the object has a single reference, D-219, 1). */
struct os2sem_entrada {
    uint32_t usada;
    uint32_t gen;                 /* generation of the entry; never 0 once used */
    uint32_t estado;              /* enum os2sem_estado */
    struct os2sem_quien dueno;    /* owner, or the owner that died */
    uint32_t cuenta;              /* recursion count (1 in owner died) */
    uint32_t nesperas;            /* waiters, in arrival order: the FIFO is provisional (D-217) */
    struct os2sem_espera espera[OS2SEM_MAX_ESPERAS];
};

struct os2sem_proceso {
    uint64_t proc;                /* procid of the process that uses the table, or 0 */
    struct os2sem_entrada e[OS2SEM_MAX_SEMS];
};

struct os2sem {
    struct os2sem_proceso p[OS2SEM_MAX_PROCS];
    /*
     * The alarm of the server in time (D-218, 2): the instant last armed, 0 if
     * none, valid only if alarma_valida. After a failed call to armar it is not
     * valid, and the next change of the waits arms it again.
     */
    uint64_t alarma;
    uint32_t alarma_valida;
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

/*
 * DosRequestMutexSem for the thread q. 6 for an invalid handle; 105 on a mutex
 * in owner died, without changing it (D-246); a free mutex goes to q with
 * count 1 (0); one that q owns grows its count (0), up to OS2SEM_CUENTA_MAX,
 * and one more gives 103; one owned by someone else answers 640 at once if
 * plazo is OS2SEM_PLAZO_INMEDIATO, and otherwise the wait is deferred
 * (OS2SEM_DIFERIDA): o->guardar returns its token, which is queued with q and
 * its deadline, and the alarm is armed if the new deadline is the nearest.
 * 8 if the bank of deferred replies or the queue is full (an implementation
 * error: stubgen sizes the bank for one wait per thread).
 */
uint32_t os2sem_pedir(struct os2sem *s, uint32_t slot, uint64_t proc, struct os2sem_quien q, uint32_t hmtx,
                      uint64_t plazo, const struct os2sem_ops *o);

/*
 * DosReleaseMutexSem for the thread q. 6 for an invalid handle; 105 on a mutex
 * in owner died; 288 if q is not the owner (also a thread that reuses the TID
 * of the owner: the generation differs). While the count stays above 0 that is
 * all. At 0 the first waiter, if any, leaves the queue, becomes the owner with
 * count 1 and its deferred reply is answered 0 (o->responder), exactly once;
 * without waiters the mutex is free. Before that, with the clock read once, the
 * waiters whose deadline has passed are taken out and answered 640 (D-218, 4),
 * and the alarm is recalculated. If the clock fails the first waiter wins.
 */
uint32_t os2sem_liberar(struct os2sem *s, uint32_t slot, uint64_t proc, struct os2sem_quien q, uint32_t hmtx,
                        const struct os2sem_ops *o);

/*
 * The alarm went off (D-218, 3; srv_on_alarm). The slot of the server in time is
 * empty now. Reads the clock, answers 640 to every wait whose deadline has
 * passed, in all the processes, taking each out of its queue before the reply,
 * and only then arms the alarm for the nearest pending deadline, or cancels it
 * if none remains. A notification with nothing expired changes nothing but
 * re-arms the alarm. If the clock fails nothing is resolved and the alarm stays
 * unarmed until the next change of the waits.
 */
void os2sem_vencer(struct os2sem *s, const struct os2sem_ops *o);

/*
 * The nearest finite deadline among all the waits, or 0 if there is none (the
 * instant the alarm must have, D-218, 3). For the tests and for the invariant
 * "no alarm without waits".
 */
uint64_t os2sem_proximo_plazo(const struct os2sem *s);

/* Waits queued in all the mutexes of all the processes (the counter of the SM image, D-218). */
uint32_t os2sem_esperas(const struct os2sem *s);

/*
 * The thread q of the process in slot ended without ending the process
 * (EXIT_THREAD, Spec SM R5; D-246, 1). Every mutex that q owns passes to owner
 * died for good: PID, TID and generation of q stay as history (by value) with
 * count 1, and each of its waits leaves the queue and the deadlines and is
 * answered 105 exactly once; nobody becomes the owner. The waits of q itself
 * (a thread that is stopped while it waits) leave the queue and their tokens
 * are dropped with o->descartar, unanswered. Then the alarm is recalculated.
 */
void os2sem_hilo_fin(struct os2sem *s, uint32_t slot, uint64_t proc, struct os2sem_quien q,
                     const struct os2sem_ops *o);

/*
 * A signal interrupts the wait of the thread q of the process in slot (Spec
 * H10, H10d, rule 6): the wait leaves its queue and the deadlines, the alarm
 * is recalculated, and its token goes to *ficha, unanswered; the server
 * answers it 95. Nothing else changes: q owns nothing new and no other wait
 * is answered. Returns 1, or 0 if q has no wait.
 */
int os2sem_interrupt(struct os2sem *s, uint32_t slot, uint64_t proc, struct os2sem_quien q,
                     const struct os2sem_ops *o, uint64_t *ficha);

/*
 * Phase 1 of the termination of the process proc of slot (Spec S13, R1;
 * D-250, 5, and D-251, 4 and 5), with its threads already stopped. Every wait
 * of the process leaves its queue and the deadlines, and its token is dropped
 * with o->descartar, unanswered (a wait of uno included). Every mutex that a
 * thread other than uno owns passes to uno with its count: no owner died, no
 * moment without an owner and no reply to anyone. The mutexes of uno and the
 * ones already in owner died stay as they are (the latter provisional, not
 * observed). Then the alarm is recalculated. The table stays: it is released
 * in phase 3 (os2sem_proceso_fin). Does nothing if the slot holds another
 * process or none.
 */
void os2sem_terminando(struct os2sem *s, uint32_t slot, uint64_t proc, struct os2sem_quien uno,
                       const struct os2sem_ops *o);

/*
 * The process proc of slot ended (Spec SM, R5; D-209, D-246). Its table is
 * released: the tokens of all its waits are dropped with o->descartar without
 * a reply, the waits leave the deadlines and the alarm is recalculated. Does
 * nothing if the slot holds another process or none.
 */
void os2sem_proceso_fin(struct os2sem *s, uint32_t slot, uint64_t proc, const struct os2sem_ops *o);
