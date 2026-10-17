/*
 * Constants shared by s8test and s8native (Spec S8, «Imagen S8»).
 */

#pragma once

/* objects and objref rights (Spec S8, «Servicio objects»). */
#define S8_WRITE 0x2u
#define S8_QUERY 0x8u

/* vm y vmctl (Spec S8, «Memoria»). */
#define S8_PROT_R 0x1u
#define S8_PROT_W 0x2u
#define S8_EXACT 0x1u
#define S8_COMMIT 0x2u
#define S8_NATIVO 0x0000005000000000ull

/* Console object (decision 43) and indices 0, 1 and 2 (D-126). */
#define S8_OBJ_CONSOLA 1u
