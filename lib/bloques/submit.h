/*
 * Block requests that may complete later (Spec SR, 4.1; D-358, 7), and the view of
 * them with the contract of bloques.h, which waits. Standalone C, without seL4.
 *
 * A device takes a request with submit and completes it, exactly once and in a finite
 * time, also with an error, with blq_wait_complete. It may do it before submit
 * returns, as a device that works with the processor does, and in any order with the
 * requests of other views. The buffer is of the device until the completion: a device
 * that can still reach it does not complete the request. The interface says nothing of
 * how a device works, nor of who runs it.
 *
 * What a physical file system sees is struct blq_dispositivo, as before: one request at
 * a time for each view, in the order in which it asks. The view adds no request, no
 * retry and no flush, so the order and the durability of the writes (D-323) are those
 * of the file system and the device.
 */

#pragma once

#include <stdint.h>

#include "bloques.h"

struct blq_request {
    enum blq_operacion op;
    uint64_t lba;            /* first block; 0 for BLQ_OP_VACIAR */
    uint32_t n;              /* blocks; 0 for BLQ_OP_VACIAR */
    uint8_t *into;           /* BLQ_OP_LEER: n blocks */
    const uint8_t *from;     /* BLQ_OP_ESCRIBIR: n blocks */
    uint64_t id;             /* for blq_wait_complete */
};

struct blq_wait_view;

struct blq_async {
    void *ctx;
    void (*info)(void *ctx, struct blq_info *info);
    /* Takes r, which it copies if it needs it later, for the view v. */
    void (*submit)(void *ctx, struct blq_wait_view *v, const struct blq_request *r);
};

/*
 * Who waits. expect gives the identifier of the next wait, never the one of an earlier
 * wait, or 0 where nobody may wait: then the device must complete before submit
 * returns. ready says that id completed. wait returns once ready was said for id, and is
 * called exactly once for each identifier other than 0; with 0, only for a device that
 * did not complete, and it does not return.
 */
struct blq_waiter {
    void *ctx;
    uint64_t (*expect)(void *ctx);
    void (*ready)(void *ctx, uint64_t id);
    void (*wait)(void *ctx, uint64_t id);
};

struct blq_wait_view {
    struct blq_dispositivo device;    /* what the layers above use */
    const struct blq_async *below;
    const struct blq_waiter *waiter;
    int pending;                      /* id was submitted and has not completed */
    uint64_t id;
    enum blq_resultado result;
    struct blq_diagnostico diag;      /* of a result other than BLQ_OK */
    uint64_t stale;                   /* completions that matched no request, ignored */
};

void blq_wait_view_init(struct blq_wait_view *v, const struct blq_async *below, const struct blq_waiter *waiter);

/*
 * The device: the request id of v ended with result; diag is read only if it is not
 * BLQ_OK. Returns 0, changes nothing and counts it if v does not expect id: a late or
 * repeated completion.
 */
int blq_wait_complete(struct blq_wait_view *v, uint64_t id, enum blq_resultado result,
                      const struct blq_diagnostico *diag);

/* A device of bloques.h, which completes every request before submit returns. */
struct blq_immediate {
    struct blq_async async;
    const struct blq_dispositivo *device;
};

void blq_immediate_init(struct blq_immediate *d, const struct blq_dispositivo *device);
