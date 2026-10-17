/*
 * Validated access to guest memory (Spec S4, "Acceso a la memoria del
 * invitado"; D-18, D-52, D-86, D-94). Implements gen_guest_check,
 * gen_guest_read and gen_guest_write (gen_guest.h) on the host window and
 * the page map of the task. Standalone C, without seL4: tested in the host.
 *
 * A range [addr, addr + n) is valid if it does not go beyond 2^32 and all its
 * pages are committed (and writable, when writing). n = 0 is valid. The
 * window is only touched after validating the whole range.
 */

#pragma once

#include <stdint.h>

#include "gen_guest.h"

/*
 * Bases of the host window (4 GB) and of the page map (256 KB). By default,
 * OS2SEL4_GUEST_WINDOW and OS2SEL4_PAGE_MAP; the host tests replace them
 * with their own buffers.
 */
void guestmem_bases(uint8_t *ventana, const volatile uint8_t *mapa);
