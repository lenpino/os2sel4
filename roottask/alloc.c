/*
 * Root task allocator (Spec S3, R4). See alloc.h.
 *
 * The Untyped of the root task is split with one watermark per cap, like the
 * kernel one (every object is aligned to its size). The root task does not
 * free individual objects: what is recycled are the task Untypeds, which are
 * revoked whole (D-54).
 */

#include "alloc.h"
#include "gen_cspace.h"

#define MAX_UT CONFIG_MAX_NUM_BOOTINFO_UNTYPED_CAPS
#define MAX_SLOTS (1u << CONFIG_ROOT_CNODE_SIZE_BITS)

static struct {
    seL4_CPtr cap;
    unsigned bits;
    uint64_t used;
    int pool;
} uts[MAX_UT];
static unsigned n_uts;

static seL4_CPtr pool[GEN_POOL_MAX];
static uint8_t pool_bits[GEN_POOL_MAX];
static unsigned n_pool;
static uint64_t pool_bytes, pool_target;

static seL4_CPtr slot_first, slot_end;
static uint8_t slot_used[MAX_SLOTS];

static seL4_CPtr task_uts[GEN_MAX_TASKS + 16];
static unsigned n_task_uts;

static void apartar_pool(uint32_t percent)
{
    uint64_t total = 0;
    unsigned i;

    for (i = 0; i < n_uts; i++)
        total += (uint64_t)1 << uts[i].bits;
    pool_target = total / 100 * percent;
    if (percent == 0)
        return;
    /* Largest first; at equal size, in bootinfo order. */
    for (;;) {
        int mejor = -1;

        for (i = 0; i < n_uts; i++) {
            uint64_t tam = (uint64_t)1 << uts[i].bits;

            if (uts[i].pool || pool_bytes + tam > pool_target || n_pool == GEN_POOL_MAX)
                continue;
            if (mejor < 0 || uts[i].bits > uts[mejor].bits)
                mejor = (int)i;
        }
        if (mejor < 0)
            break;
        uts[mejor].pool = 1;
        pool_bits[n_pool] = (uint8_t)uts[mejor].bits;
        pool[n_pool++] = uts[mejor].cap;
        pool_bytes += (uint64_t)1 << uts[mejor].bits;
    }
}

void alloc_init(seL4_BootInfo *bi, uint32_t percent)
{
    seL4_Word i;

    for (i = 0; i < bi->untyped.end - bi->untyped.start && n_uts < MAX_UT; i++) {
        seL4_UntypedDesc *d = &bi->untypedList[i];

        if (d->isDevice)
            continue;
        uts[n_uts].cap = bi->untyped.start + i;
        uts[n_uts].bits = d->sizeBits;
        n_uts++;
    }
    slot_first = bi->empty.start;
    slot_end = bi->empty.end < MAX_SLOTS ? bi->empty.end : MAX_SLOTS;
    apartar_pool(percent);
}

unsigned alloc_pool_count(void)
{
    return n_pool;
}

seL4_CPtr alloc_pool_cap(unsigned i)
{
    return pool[i];
}

unsigned alloc_pool_bits(unsigned i)
{
    return pool_bits[i];
}

uint64_t alloc_pool_bytes(void)
{
    return pool_bytes;
}

uint64_t alloc_pool_target(void)
{
    return pool_target;
}

seL4_CPtr slot_alloc(void)
{
    seL4_CPtr s;

    for (s = slot_first; s < slot_end; s++) {
        if (!slot_used[s]) {
            slot_used[s] = 1;
            return s;
        }
    }
    return 0;
}

void slot_free(seL4_CPtr slot)
{
    if (slot >= slot_first && slot < slot_end)
        slot_used[slot] = 0;
}

seL4_Error ut_retype(seL4_Word type, seL4_Word size_bits, unsigned bits, seL4_CPtr dest)
{
    uint64_t tam = (uint64_t)1 << bits;
    unsigned i;

    for (i = 0; i < n_uts; i++) {
        uint64_t ini = (uts[i].used + tam - 1) & ~(tam - 1);
        seL4_Error err;

        if (uts[i].pool || bits > uts[i].bits || ini + tam > ((uint64_t)1 << uts[i].bits))
            continue;
        err = seL4_Untyped_Retype(uts[i].cap, type, size_bits, seL4_CapInitThreadCNode, 0, 0, dest, 1);
        if (err != seL4_NoError)
            return err;
        uts[i].used = ini + tam;
        return seL4_NoError;
    }
    return seL4_NotEnoughMemory;
}

uint64_t ut_free_bytes(void)
{
    uint64_t libres = 0;
    unsigned i;

    for (i = 0; i < n_uts; i++) {
        if (!uts[i].pool)
            libres += ((uint64_t)1 << uts[i].bits) - uts[i].used;
    }
    return libres;
}

seL4_CPtr task_ut_get(unsigned bits)
{
    seL4_CPtr s;

    if (bits == GEN_TASK_UNTYPED_BITS && n_task_uts > 0)
        return task_uts[--n_task_uts];
    s = slot_alloc();
    if (s == 0)
        return 0;
    if (ut_retype(seL4_UntypedObject, bits, bits, s) != seL4_NoError) {
        slot_free(s);
        return 0;
    }
    return s;
}

void task_ut_put(seL4_CPtr ut, unsigned bits)
{
    if (bits == GEN_TASK_UNTYPED_BITS && n_task_uts < sizeof task_uts / sizeof task_uts[0])
        task_uts[n_task_uts++] = ut;
}
