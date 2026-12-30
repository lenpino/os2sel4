/*
 * Block requests that may complete later. See submit.h.
 */

#include "submit.h"

int blq_wait_complete(struct blq_wait_view *v, uint64_t id, enum blq_resultado result,
                      const struct blq_diagnostico *diag)
{
    if (!v->pending || id != v->id) {
        v->stale++;
        return 0;
    }
    v->pending = 0;
    v->result = result;
    if (result != BLQ_OK)
        v->diag = *diag;
    if (id != 0)
        v->waiter->ready(v->waiter->ctx, id);
    return 1;
}

static enum blq_resultado ask(struct blq_wait_view *v, struct blq_request r, struct blq_diagnostico *diag)
{
    r.id = v->waiter->expect(v->waiter->ctx);
    v->id = r.id;
    v->pending = 1;
    v->below->submit(v->below->ctx, v, &r);
    if (r.id != 0 || v->pending)
        v->waiter->wait(v->waiter->ctx, r.id);
    if (v->result != BLQ_OK)
        *diag = v->diag;
    return v->result;
}

static void view_info(void *ctx, struct blq_info *info)
{
    const struct blq_wait_view *v = ctx;

    v->below->info(v->below->ctx, info);
}

static enum blq_resultado view_read(void *ctx, uint64_t lba, uint32_t n, uint8_t *buf, struct blq_diagnostico *diag)
{
    return ask(ctx, (struct blq_request){ .op = BLQ_OP_LEER, .lba = lba, .n = n, .into = buf }, diag);
}

static enum blq_resultado view_write(void *ctx, uint64_t lba, uint32_t n, const uint8_t *buf,
                                     struct blq_diagnostico *diag)
{
    return ask(ctx, (struct blq_request){ .op = BLQ_OP_ESCRIBIR, .lba = lba, .n = n, .from = buf }, diag);
}

static enum blq_resultado view_flush(void *ctx, struct blq_diagnostico *diag)
{
    return ask(ctx, (struct blq_request){ .op = BLQ_OP_VACIAR }, diag);
}

void blq_wait_view_init(struct blq_wait_view *v, const struct blq_async *below, const struct blq_waiter *waiter)
{
    v->device = (struct blq_dispositivo){ .ctx = v, .info = view_info, .leer = view_read, .escribir = view_write,
                                          .vaciar = view_flush };
    v->below = below;
    v->waiter = waiter;
    v->pending = 0;
    v->id = 0;
    v->result = BLQ_OK;
    v->stale = 0;
}

static void immediate_info(void *ctx, struct blq_info *info)
{
    const struct blq_immediate *d = ctx;

    d->device->info(d->device->ctx, info);
}

static void immediate_submit(void *ctx, struct blq_wait_view *v, const struct blq_request *r)
{
    const struct blq_dispositivo *d = ((const struct blq_immediate *)ctx)->device;
    struct blq_diagnostico diag;
    enum blq_resultado res;

    if (r->op == BLQ_OP_LEER)
        res = d->leer(d->ctx, r->lba, r->n, r->into, &diag);
    else if (r->op == BLQ_OP_ESCRIBIR)
        res = d->escribir(d->ctx, r->lba, r->n, r->from, &diag);
    else
        res = d->vaciar(d->ctx, &diag);
    (void)blq_wait_complete(v, r->id, res, &diag);
}

void blq_immediate_init(struct blq_immediate *d, const struct blq_dispositivo *device)
{
    d->async = (struct blq_async){ .ctx = d, .info = immediate_info, .submit = immediate_submit };
    d->device = device;
}
