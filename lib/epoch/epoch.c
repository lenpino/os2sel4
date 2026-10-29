/*
 * Epochs v1 (Spec S10, R5; D-213). See epoch.h. Every access to the page is
 * a C11 atomic with memory_order_seq_cst (the default of the plain atomic
 * functions).
 */

#include "epoch.h"

void epoch_init(struct epoch_page *p)
{
    uint32_t k;

    for (k = 0; k < EPOCH_SLOTS; k++)
        atomic_store(&p->s[k], 0);
    atomic_store(&p->g, EPOCH_INITIAL);
}

uint64_t epoch_enter(struct epoch_page *p, uint32_t k)
{
    uint64_t e;

    if (k >= EPOCH_SLOTS)
        return 0;
    e = atomic_load(&p->g);
    atomic_store(&p->s[k], e);
    return e;
}

bool epoch_exit(struct epoch_page *p, uint32_t k)
{
    if (k >= EPOCH_SLOTS)
        return false;
    atomic_store(&p->s[k], 0);
    return true;
}

bool epoch_clear(struct epoch_page *p, uint32_t k)
{
    if (k >= EPOCH_SLOTS)
        return false;
    atomic_store(&p->s[k], 0);
    return true;
}

uint64_t epoch_retire(struct epoch_page *p)
{
    return atomic_fetch_add(&p->g, 1) + 1;
}

bool epoch_reclaimable(struct epoch_page *p, uint64_t t)
{
    uint32_t k;

    /* The whole page, not the live threads (epoch.h). */
    for (k = 0; k < EPOCH_SLOTS; k++) {
        uint64_t s = atomic_load(&p->s[k]);

        if (s != 0 && s < t)
            return false;
    }
    return true;
}
