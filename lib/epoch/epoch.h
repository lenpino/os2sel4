/*
 * Epochs v1 (Spec S10, R5; D-207, D-213): the page of a space and the
 * operations of a reader (the monitor, in the TCB of its thread) and of the
 * collector (memory). Neutral C11: every operation on the page is an atomic
 * with memory_order_seq_cst and without locks; the total order of seq_cst is
 * the basis of the correctness (D-213), not loose barriers.
 *
 * Page: the global epoch G, written only by the collector and never wrapping,
 * and one slot S[k] per participant k (the index of the TCB in the task),
 * written only by its owner, except that the owner of the space clears the
 * slot of a TCB it has stopped for good (D-213, B2). A slot is QUIESCENT (0)
 * or ACTIVE(e) with e >= 1: G starts at 1, so that an active slot is never 0.
 *
 * Reader k: e = epoch_enter(p, k); resolve the whole destination again (the
 * thread-local translation, the page map, the host address), keeping no host
 * pointer nor translation from an earlier span; access; epoch_exit(p, k). No
 * IPC nor lock between enter and exit (D-207).
 * Retirement (collector): store the page map entry as invalid; unmap from the
 * EPT and invalidate (D-212); t = epoch_retire(p): the frame is RETIRED(t).
 * Reclamation (E): a frame RETIRED(t) may be reclaimed when
 * epoch_reclaimable(p, t, n) is true: every slot is 0 or >= t.
 */

#pragma once

#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>

#define EPOCH_PAGE_SIZE 4096u
#define EPOCH_SLOTS 511u     /* the slots that fit after G in one page */
#define EPOCH_INITIAL 1u     /* first value of G: an active slot is never 0 */

struct epoch_page {
    _Atomic uint64_t g;
    _Atomic uint64_t s[EPOCH_SLOTS];
};

_Static_assert(sizeof(struct epoch_page) == EPOCH_PAGE_SIZE, "página de épocas de 4 KB");

/* Collector, when the space is created: G = EPOCH_INITIAL and every slot QUIESCENT. */
void epoch_init(struct epoch_page *p);

/* Reader k: loads G and publishes it in S[k]; returns the epoch e (>= 1). */
uint64_t epoch_enter(struct epoch_page *p, uint32_t k);

/* Reader k: S[k] = 0, after its last access of the span. */
void epoch_exit(struct epoch_page *p, uint32_t k);

/* Owner of the space (D-213, B2): S[k] = 0 for a TCB stopped for good. */
void epoch_clear(struct epoch_page *p, uint32_t k);

/* Collector: t = G + 1 with fetch_add, after invalidating the map and the EPT. */
uint64_t epoch_retire(struct epoch_page *p);

/* Collector (E): true if every slot of 0 .. n - 1 is 0 or >= t. Never blocks. */
bool epoch_reclaimable(struct epoch_page *p, uint64_t t, uint32_t n);
