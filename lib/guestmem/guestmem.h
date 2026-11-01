/*
 * Validated access to guest memory (Spec S4, "Acceso a la memoria del
 * invitado"; D-18, D-52, D-86, D-94). Implements gen_guest_check,
 * gen_guest_read and gen_guest_write (gen_guest.h) on the host window and
 * the page map of the task. Standalone C, without seL4: tested in the host.
 *
 * A range [addr, addr + n) is valid if it does not go beyond 2^32 and all its
 * pages are committed (and writable, when writing). n = 0 is valid. The
 * window is only touched after validating the whole range.
 *
 * Since Spec S10 (R3; D-205), the thread-local page of the calling thread
 * (guestmem_hilo) is translated to the frame of its per-thread block before
 * the page map is consulted: that page is always valid, for reading and
 * writing, and a range that crosses it is split at its edges.
 *
 * Since Spec S10 (R5b; D-207, D-213), every gen_guest_check, gen_guest_read
 * and gen_guest_write is one epoch span of the calling thread: epoch_enter,
 * the page map read with C11 atomics, the translation and the copy, then
 * epoch_exit. No host pointer nor translation leaves the call, so none
 * survives from one span to the next, and no span contains an IPC (the
 * generated code calls these functions before and after its IPC, never
 * across it). Without guestmem_ranura the calling thread has no slot and
 * every access is invalid.
 */

#pragma once

#include <stdint.h>

#include "epoch.h"
#include "gen_guest.h"

/*
 * Bases of the host window (4 GB) and of the page map (256 KB). By default,
 * KAL42_GUEST_WINDOW and KAL42_PAGE_MAP; the host tests replace them
 * with their own buffers.
 */
void guestmem_bases(uint8_t *ventana, const volatile uint8_t *mapa);

/*
 * Epoch pages of the task (Spec S10, R5b): by default KAL42_EPOCH_GLOBAL (G,
 * read-only) and KAL42_EPOCH_SLOTS; the host tests replace them.
 */
void guestmem_epocas(const struct epoch_global *g, struct epoch_slots *s);

/*
 * Slot of the calling thread: the index of its TCB in the task (D-213, B1),
 * per thread. Returns 0, or 1 if k >= EPOCH_SLOTS (the thread has no slot).
 */
int guestmem_ranura(uint32_t k);

/*
 * Value of the slot of the calling thread (Spec S10, R9): 0 if it is not
 * inside a span. UINT64_MAX if the thread has no slot.
 */
uint64_t guestmem_epoca_propia(void);

/*
 * Thread-local page tlm of the calling thread and the guest address of its
 * frame (pgdir + 0x2000), per thread (D-205). Before the call, no page is
 * translated.
 */
void guestmem_hilo(uint32_t tlm, uint32_t frame);

/*
 * Forced window of case 10 of s10p (Spec S10, R5b; only with
 * OS2_PRUEBA_EPOCA): four guest words at dir, armed (thread B), notice (the
 * monitor), freed (thread B) and windows (the count). When armed is 1, the
 * next gen_guest_write to another page, once validated inside its span,
 * clears armed, sets notice, waits until thread B sets freed, counts the
 * window, copies and only then clears notice. 0 disables it.
 */
void guestmem_prueba(uint32_t dir);
