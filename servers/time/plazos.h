/*
 * Deadline queue of the time server (Spec ST, R3; D-189, D-190). Neutral C
 * without seL4, tested on the host (test/time/). Every entry is a deferred
 * wait: its deadline, the caller that waits (kind, pid and tid of the
 * badge), the operation that deferred it and its token (D-200). The entries
 * stay sorted by deadline; equal deadlines keep their arrival order.
 * Capacity: max_tasks × max_threads of servers.toml.
 *
 * Interruption (Spec H10, H10d, section 3; D-348, 4 and its precision of 23
 * December 2026): the decision of a wait and the life of the mark live here,
 * with the marks of lib/marks/, not in time.c. Waits of servers are never
 * marked (their pid is a server id).
 */

#pragma once

#include <stdint.h>

#include "marks.h"
#include "os_tipos.h"

struct plazo {
    uint64_t vence;      /* instant of the deadline, ns */
    uint64_t ficha;      /* token of the deferred reply */
    uint32_t kind;       /* GEN_KIND_* of the caller */
    uint32_t pid;        /* pid of the badge (server id for servers) */
    uint32_t tid;
    uint32_t op;         /* id of the operation that deferred (its reply) */
};

struct plazos {
    struct plazo *e;     /* cap entries, the first n in use */
    uint32_t cap, n;
};

void plazos_init(struct plazos *q, struct plazo *mem, uint32_t cap);

/* 1 if there is room for one more wait. */
int plazos_hay_lugar(const struct plazos *q);

/* Adds p in deadline order, after any entry with the same deadline.
 * QUOTA_EXCEEDED if the queue is full. */
enum os_status plazos_agregar(struct plazos *q, const struct plazo *p);

/* 1 and the earliest deadline in *vence, or 0 if the queue is empty. */
int plazos_proximo(const struct plazos *q, uint64_t *vence);

/* Takes out the earliest entry if it is due at ahora (vence <= ahora):
 * 1 and the entry in *p, or 0. */
int plazos_sacar_vencido(struct plazos *q, uint64_t ahora, struct plazo *p);

/* Takes out the wait of thread tid of process pid (a caller that is not a
 * server, kind_servidor being the kind of servers): 1 and the entry in *p,
 * or 0 (cancel). */
int plazos_quitar_hilo(struct plazos *q, uint32_t kind_servidor, uint32_t pid, uint32_t tid, struct plazo *p);

/*
 * time.drop (Spec S13, R3; D-252): every wait of thread tid of process pid (a
 * caller that is not a server) leaves the queue and then its token goes to
 * soltar, unanswered. Since H10d it also clears the mark of the thread (the
 * end of the thread). Returns how many (0: none, NOT_FOUND).
 */
uint32_t plazos_descartar_hilo(struct plazos *q, struct marks *k, uint32_t kind_servidor, uint32_t pid, uint32_t tid,
                               void (*soltar)(void *ctx, uint64_t ficha), void *ctx);

/*
 * The decision of a wait of the caller (kind, pid, tid) with deadline vence
 * at ahora (Spec H10, H10d): MARKS_ANSWER if the deadline is reached (OK at
 * once), MARKS_INTERRUPTED if the caller is marked, else MARKS_WAIT.
 */
enum marks_decision plazos_decidir(const struct marks *k, uint32_t kind_servidor, uint32_t kind, uint32_t pid,
                                   uint32_t tid, uint64_t vence, uint64_t ahora);

/* interrupt.raise: marks (pid, tid); 1 and its wait in *p, which the caller
 * answers INTERRUPTED, or 0. */
int plazos_raise(struct plazos *q, struct marks *k, uint32_t kind_servidor, uint32_t pid, uint32_t tid,
                 struct plazo *p);

/* interrupt.clear: clears the mark of (pid, tid). */
void plazos_clear(struct marks *k, uint32_t pid, uint32_t tid);

/* proclife.exit: clears the marks of pid and drops every wait of the process
 * (not a server) without an answer, through soltar. Returns how many. */
uint32_t plazos_salir(struct plazos *q, struct marks *k, uint32_t kind_servidor, uint32_t pid,
                      void (*soltar)(void *ctx, uint64_t ficha), void *ctx);

/* Takes out one wait of process pid (not a server): 1 and the entry in *p,
 * or 0 when none is left (proclife.exit). */
int plazos_quitar_proceso(struct plazos *q, uint32_t kind_servidor, uint32_t pid, struct plazo *p);

/* IRQ probe (Spec H6, decision of the stop of R2): 1 if an interrupt seen
 * at ahora arrived on time for a timer armed at armado for intervalo ns, 0 if
 * it is early (a stale interrupt, which the probe acknowledges and drops). */
int plazos_irq_a_tiempo(uint64_t armado, uint64_t ahora, uint64_t intervalo);

/*
 * The IRQ probe itself (correction of 2 December 2026, outside any spec),
 * with the device behind o so that the host can test it. Hypothesis, not
 * verified: since d529a7e the probe took its start after arming the timer,
 * so the good interrupt could look early, be dropped, and leave the probe
 * without any other («irq temprana descartada» precedes «sin interrupción en
 * 100 ms» in the two failures seen). Now:
 *   1. the start of each arming (t0) is read before arming it;
 *   2. an early interrupt is acknowledged, logged with the µs measured from
 *      t0 (o->temprana), and the timer is armed again, with a new t0;
 *   3. at most PLAZOS_SONDA_REARMES rearms: one more early interrupt ends
 *      the probe without an interrupt, so it never rearms without end;
 *   4. limite ns in total, from the first t0, whatever the rearms.
 * Returns PLAZOS_SONDA_OBSERVADA (the caller acknowledges that interrupt),
 * PLAZOS_SONDA_SIN_IRQ, or PLAZOS_SONDA_ERROR if o->armar failed (its error
 * in *err).
 */
#define PLAZOS_SONDA_REARMES 3u

enum plazos_sonda_res {
    PLAZOS_SONDA_OBSERVADA = 0,
    PLAZOS_SONDA_SIN_IRQ,
    PLAZOS_SONDA_ERROR,
};

struct plazos_sonda_ops {
    uint64_t (*ahora)(void *ctx);                 /* the clock, ns */
    int (*armar)(void *ctx, uint64_t ns);         /* arms the one-shot timer; 0 or an error */
    int (*irq)(void *ctx);                        /* polls the notification: 1 if the IRQ bit is set */
    void (*ack)(void *ctx);                       /* acknowledges the IRQ */
    void (*temprana)(void *ctx, uint64_t us);     /* logs a dropped early interrupt */
};

enum plazos_sonda_res plazos_sonda(const struct plazos_sonda_ops *o, void *ctx, uint64_t intervalo, uint64_t limite,
                                   int *err);
