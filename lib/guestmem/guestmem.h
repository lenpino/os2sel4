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
 */

#pragma once

#include <stdint.h>

#include "gen_guest.h"

/*
 * Bases of the host window (4 GB) and of the page map (256 KB). By default,
 * KAL42_GUEST_WINDOW and KAL42_PAGE_MAP; the host tests replace them
 * with their own buffers.
 */
void guestmem_bases(uint8_t *ventana, const volatile uint8_t *mapa);

/*
 * Thread-local page tlm of the calling thread and the guest address of its
 * frame (pgdir + 0x2000), per thread (D-205). Before the call, no page is
 * translated.
 */
void guestmem_hilo(uint32_t tlm, uint32_t frame);
