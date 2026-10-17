/*
 * Constantes compartidas por s8test y s8native (Spec S8, «Imagen S8»).
 */

#pragma once

/* Derechos de objects y objref (Spec S8, «Servicio objects»). */
#define S8_WRITE 0x2u
#define S8_QUERY 0x8u

/* vm y vmctl (Spec S8, «Memoria»). */
#define S8_PROT_R 0x1u
#define S8_PROT_W 0x2u
#define S8_EXACT 0x1u
#define S8_COMMIT 0x2u
#define S8_NATIVO 0x0000005000000000ull

/* Objeto consola (decisión 43) e índices 0, 1 y 2 (D-126). */
#define S8_OBJ_CONSOLA 1u
