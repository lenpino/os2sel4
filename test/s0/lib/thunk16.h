/*
 * Calls from an S0 probe to 16-bit _Far16 _Pascal entry points (Spec H6,
 * R1; lib/thunk16.asm). Test code, without runtime.
 *
 * docs/fuentes.md, rows «Transición a 16 bits de las sondas»: the
 * compatibility mapping sel = (addr >> 13) | 7 for addresses below 512 MB
 * (D-03), 64 KB per selector, and the _Pascal order of the arguments.
 */

#ifndef THUNK16_H
#define THUNK16_H

#include "s0.h"

/* Row «OBJ_TILE»: bsememf.h of the Toolkit 4.5, line 55. */
#define OBJ_TILE 0x40u

/* Start of the region the compatibility mapping covers (D-03). */
#define S0_TILED_FIN 0x20000000u
#define S0_TILE 0x10000u

/* Sets the 16-bit stack: a 64 KB block aligned to 64 KB below 512 MB. */
void __syscall s0_pila16(void *base);
/* Calls the 16:16 address dir with the cb bytes of args (already in _Pascal
 * order, the rightmost argument at the lowest address) and returns AX. */
ULONG __syscall s0_llamar16(ULONG dir, const void *args, ULONG cb);

#endif
