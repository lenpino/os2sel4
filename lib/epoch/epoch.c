/*
 * Epochs v1 (Spec S10, R5; D-213). See epoch.h. Every access to the pages is
 * a C11 atomic with memory_order_seq_cst (the default of the plain atomic
 * functions).
 */

#include "epoch.h"

void epoch_init(struct epoch_global *g, struct epoch_slots *s)
{
    uint32_t k;

    for (k = 0; k < EPOCH_SLOTS; k++)
        atomic_store(&s->s[k], 0);
    atomic_store(&g->g, EPOCH_INITIAL);
}

uint64_t epoch_enter(const struct epoch_global *g, struct epoch_slots *s, uint32_t k)
{
    uint64_t e;

    if (k >= EPOCH_SLOTS)
        return 0;
    e = atomic_load(&g->g);
    atomic_store(&s->s[k], e);
    return e;
}

bool epoch_exit(struct epoch_slots *s, uint32_t k)
{
    if (k >= EPOCH_SLOTS)
        return false;
    atomic_store(&s->s[k], 0);
    return true;
}

bool epoch_clear(struct epoch_slots *s, uint32_t k)
{
    if (k >= EPOCH_SLOTS)
        return false;
    atomic_store(&s->s[k], 0);
    return true;
}

uint64_t kal42_epoch_slot(const struct epoch_slots *s, uint32_t k)
{
    if (k >= EPOCH_SLOTS)
        return UINT64_MAX;
    return atomic_load(&s->s[k]);
}

uint64_t epoch_retire(struct epoch_global *g)
{
    return atomic_fetch_add(&g->g, 1) + 1;
}

bool epoch_reclaimable(const struct epoch_slots *s, uint64_t t)
{
    uint32_t k;

    /* The whole page, not the live threads (epoch.h). */
    for (k = 0; k < EPOCH_SLOTS; k++) {
        uint64_t v = atomic_load(&s->s[k]);

        if (v != 0 && v < t)
            return false;
    }
    return true;
}
