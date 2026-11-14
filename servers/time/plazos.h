/*
 * Deadline queue of the time server (Spec ST, R3; D-189, D-190). Neutral C
 * without seL4, tested on the host (test/time/). Every entry is a deferred
 * wait: its deadline, the caller that waits (kind, pid and tid of the
 * badge), the operation that deferred it and its token (D-200). The entries
 * stay sorted by deadline; equal deadlines keep their arrival order.
 * Capacity: max_tasks × max_threads of servers.toml.
 */

#pragma once

#include <stdint.h>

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
 * soltar, unanswered. Returns how many (0: none, NOT_FOUND).
 */
uint32_t plazos_descartar_hilo(struct plazos *q, uint32_t kind_servidor, uint32_t pid, uint32_t tid,
                               void (*soltar)(void *ctx, uint64_t ficha), void *ctx);

/* Takes out one wait of process pid (not a server): 1 and the entry in *p,
 * or 0 when none is left (proclife.exit). */
int plazos_quitar_proceso(struct plazos *q, uint32_t kind_servidor, uint32_t pid, struct plazo *p);

/* IRQ probe (Spec H6, decision of the stop of R2): 1 if an interrupt seen
 * at ahora arrived on time for a timer armed at armado for intervalo ns, 0 if
 * it is early (a stale interrupt, which the probe acknowledges and drops). */
int plazos_irq_a_tiempo(uint64_t armado, uint64_t ahora, uint64_t intervalo);
