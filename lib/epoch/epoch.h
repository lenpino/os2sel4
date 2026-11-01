/*
 * Epochs v1 (Spec S10, R5; D-207, D-213 and its modification of R5b): the
 * two pages of a space and the operations of a reader (the monitor, in the
 * TCB of its thread) and of the collector (memory). Neutral C11: every
 * operation on the pages is an atomic with memory_order_seq_cst and without
 * locks; the total order of seq_cst is the basis of the correctness (D-213),
 * not loose barriers.
 *
 * Two pages per guest space:
 * - global (struct epoch_global): the global epoch G, written only by the
 *   collector with fetch_add and never wrapping. Read-write in memory and
 *   read-only in the task: a monitor cannot write G. A reader only reads it
 *   (const).
 * - slots (struct epoch_slots): one slot S[k] per participant k (the index of
 *   the TCB in the task), read-write in the task and in memory. Written only
 *   by its owner, except that the owner of the space clears the slot of a TCB
 *   it has stopped for good (D-213, B2).
 * A slot is QUIESCENT (0) or ACTIVE(e) with e >= 1: G starts at 1, so that an
 * active slot is never 0.
 *
 * Reader k: e = epoch_enter(g, s, k); resolve the whole destination again
 * (the thread-local translation, the page map, the host address), keeping no
 * host pointer nor translation from an earlier span; access;
 * epoch_exit(s, k). No IPC nor lock between enter and exit (D-207).
 * Retirement (collector): store the page map entry as invalid; unmap from the
 * EPT and invalidate (D-212); t = epoch_retire(g), the value after the
 * increment: the frame is RETIRED(t).
 * Reclamation (E): a frame RETIRED(t) may be reclaimed when
 * epoch_reclaimable(s, t) is true: every slot is 0 or >= t.
 *
 * The reclamation evaluates all the EPOCH_SLOTS slots of the page, not the
 * slots of the live threads: a thread that the personality or memory no
 * longer counts as live may still be inside a span until its TCB is
 * suspended for good and its slot cleared (B2), and a TCB index used once may
 * hold a stale active slot. Evaluating the whole page needs no state that
 * depends on the life of the threads (Spec S10, implementation decision of
 * R5a). A thread whose TCB index is >= EPOCH_SLOTS has no slot: its creation
 * fails with 8 (R7).
 *
 * An index k >= EPOCH_SLOTS is a programming error of the caller: the
 * operations of the reader and of the owner do not touch the pages and
 * report it (epoch_enter returns 0, which is never an epoch; epoch_exit and
 * epoch_clear return false). The monitor treats it as an internal error
 * (kind 5, D-92).
 *
 * Trust (D-207): since R5b a monitor cannot write G (read-only page in the
 * task). Memory still trusts that the monitor of every space writes only its
 * own slot: the page of slots is read-write in the task, and a defective
 * monitor that wrote its slot or the slot of another TCB could make memory
 * reclaim a frame that a thread of that process still accesses, and that
 * frame could then be handed to another space.
 */

#pragma once

#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>

#define EPOCH_PAGE_SIZE 4096u
#define EPOCH_SLOTS 512u     /* a whole page of slots */
#define EPOCH_INITIAL 1u     /* first value of G: an active slot is never 0 */

struct epoch_global {
    _Atomic uint64_t g;
};

struct epoch_slots {
    _Atomic uint64_t s[EPOCH_SLOTS];
};

_Static_assert(sizeof(struct epoch_global) <= EPOCH_PAGE_SIZE, "G cabe en su página");
_Static_assert(sizeof(struct epoch_slots) == EPOCH_PAGE_SIZE, "página de ranuras de 4 KB");

/* Collector, when the space is created: G = EPOCH_INITIAL and every slot QUIESCENT. */
void epoch_init(struct epoch_global *g, struct epoch_slots *s);

/* Reader k: loads G and publishes it in S[k]; returns the epoch e (>= 1), or 0 if k >= EPOCH_SLOTS. */
uint64_t epoch_enter(const struct epoch_global *g, struct epoch_slots *s, uint32_t k);

/* Reader k: S[k] = 0, after its last access of the span. false if k >= EPOCH_SLOTS. */
bool epoch_exit(struct epoch_slots *s, uint32_t k);

/* Owner of the space (D-213, B2): S[k] = 0 for a TCB stopped for good. false if k >= EPOCH_SLOTS. */
bool epoch_clear(struct epoch_slots *s, uint32_t k);

/*
 * Value of S[k] (Spec S10, R9): 0 outside a span. The monitor reads its own
 * slot to check that it is not inside a span when the thread starts and when
 * it stops after DosExit (D-208, step 4). UINT64_MAX if k >= EPOCH_SLOTS.
 */
uint64_t kal42_epoch_slot(const struct epoch_slots *s, uint32_t k);

/* Collector: fetch_add(G, 1) after invalidating the map and the EPT; returns t, the value after the increment. */
uint64_t epoch_retire(struct epoch_global *g);

/* Collector (E): true if every one of the EPOCH_SLOTS slots is 0 or >= t. Never blocks. */
bool epoch_reclaimable(const struct epoch_slots *s, uint64_t t);
