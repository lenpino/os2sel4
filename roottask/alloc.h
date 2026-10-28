/*
 * Root task allocator (Spec S3, R4; D-12, D-54): own Untyped, memory pool,
 * reusable per-task Untyped and slots of its CSpace.
 */

#pragma once

#include <sel4/sel4.h>
#include <stdint.h>

/* Depth of a root task CPtr (single-level CNode). */
#define ROOT_DEPTH seL4_WordBits

/*
 * Initializes the allocator with the bootinfo. Before allocating anything it
 * sets the pool aside: largest first (at equal size, in bootinfo order) it
 * takes every non-device Untyped that does not exceed percent % of the
 * non-device bytes. percent = 0: no pool.
 */
void alloc_init(seL4_BootInfo *bi, uint32_t percent);

/* Pool set aside: caps in order, count, bytes and target. */
unsigned alloc_pool_count(void);
seL4_CPtr alloc_pool_cap(unsigned i);
/* Size of pool Untyped i: 2^bits bytes (Spec S10, R4: vmctl.pool_stats). */
unsigned alloc_pool_bits(unsigned i);
uint64_t alloc_pool_bytes(void);
uint64_t alloc_pool_target(void);

/* Free slots of the root task CSpace. 0 if none are left. */
seL4_CPtr slot_alloc(void);
void slot_free(seL4_CPtr slot);

/*
 * Creates an object in the root task Untyped and leaves the cap in dest. bits
 * is the object size (log2 of bytes); size_bits, the Retype argument.
 * Returns seL4_NoError or the seL4 error.
 */
seL4_Error ut_retype(seL4_Word type, seL4_Word size_bits, unsigned bits, seL4_CPtr dest);

/* Free bytes in the root task Untyped (task.stats). */
uint64_t ut_free_bytes(void);

/*
 * Own Untyped of a task, of 2^bits bytes. With bits = GEN_TASK_UNTYPED_BITS
 * it reuses a freed one or creates another; with another size (servers,
 * amendment S5) it always creates one. Returns the slot or 0 if there is no
 * memory.
 */
seL4_CPtr task_ut_get(unsigned bits);
/* Returns an already revoked task Untyped; only those of GEN_TASK_UNTYPED_BITS are reused. */
void task_ut_put(seL4_CPtr ut, unsigned bits);
