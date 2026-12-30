/*
 * Linked to the tests of the FAT16 PFS for a second run of each one, with --wrap (Spec SR, R2;
 * section 6, 3): the partition opens over the view that waits (lib/bloques/submit.h) and
 * not over the device of the test, which completes each request late, after the view has
 * begun to wait for it. The tests do not change.
 */

#include <stdlib.h>

#include "particion.h"
#include "submit.h"

static struct view_late {
    const struct blq_dispositivo *device;
    struct blq_wait_view view;
    struct blq_request r;          /* in the device */
    int held;
    uint64_t id, ready;
} view_late;

static void view_info(void *ctx, struct blq_info *info)
{
    struct view_late *l = ctx;

    l->device->info(l->device->ctx, info);
}

static void view_submit(void *ctx, struct blq_wait_view *v, const struct blq_request *r)
{
    struct view_late *l = ctx;

    if (v != &l->view || l->held)
        abort();
    l->r = *r;
    l->held = 1;
}

static uint64_t view_expect(void *ctx)
{
    struct view_late *l = ctx;

    return ++l->id;
}

static void view_ready(void *ctx, uint64_t id)
{
    ((struct view_late *)ctx)->ready = id;
}

/* The request ends here: nothing before it could have used what it did. */
static void view_wait(void *ctx, uint64_t id)
{
    struct view_late *l = ctx;
    const struct blq_dispositivo *d = l->device;
    const struct blq_request *r = &l->r;
    struct blq_diagnostico diag;
    enum blq_resultado e;

    if (!l->held || r->id != id)
        abort();
    l->held = 0;
    if (r->op == BLQ_OP_LEER)
        e = d->leer(d->ctx, r->lba, r->n, r->into, &diag);
    else if (r->op == BLQ_OP_ESCRIBIR)
        e = d->escribir(d->ctx, r->lba, r->n, r->from, &diag);
    else
        e = d->vaciar(d->ctx, &diag);
    if (blq_wait_complete(&l->view, id - 1u, BLQ_OK, 0) || !blq_wait_complete(&l->view, id, e, &diag) ||
        blq_wait_complete(&l->view, id, BLQ_OK, 0) || l->ready != id)
        abort();
}

enum blq_mbr __real_blq_particion_abrir(struct blq_particion *p, const struct blq_dispositivo *device,
                                         struct blq_mbr_entrada *e, struct blq_diagnostico *diag);
enum blq_mbr __wrap_blq_particion_abrir(struct blq_particion *p, const struct blq_dispositivo *device,
                                         struct blq_mbr_entrada *e, struct blq_diagnostico *diag);

enum blq_mbr __wrap_blq_particion_abrir(struct blq_particion *p, const struct blq_dispositivo *device,
                                         struct blq_mbr_entrada *e, struct blq_diagnostico *diag)
{
    static const struct blq_async below = { &view_late, view_info, view_submit };
    static const struct blq_waiter waiter = { &view_late, view_expect, view_ready, view_wait };

    view_late.device = device;
    blq_wait_view_init(&view_late.view, &below, &waiter);
    return __real_blq_particion_abrir(p, &view_late.view.device, e, diag);
}
