/*
 * Exceptions of the monitor on x86_64 (Spec H7, R2; D-143). See arch.h.
 *
 * Only the causes with an established number: a division by zero (#DE,
 * XCPT_INTEGER_DIVIDE_BY_ZERO) and an access fault (#GP, #PF, or a violation
 * of the second-level translation, kind 2: XCPT_ACCESS_VIOLATION). Their
 * values come from bsexcpt.h (docs/fuentes.md, «Procesos, handles, pipes y
 * excepciones») and match what ArcaOS gave in HIJOS (codeResult 155 and 5).
 * Any other cause has no number until H7b (D-105).
 */

#include "arch.h"

#define KIND_EXCEPCION 1u          /* os2proc.exception: an exception, with its vector */
#define KIND_SEGUNDO_NIVEL 2u      /* os2proc.exception: a violation of the second-level translation */
#define VECTOR_DE 0u
#define VECTOR_GP 13u
#define VECTOR_PF 14u

#define XCPT_ACCESS_VIOLATION 0xC0000005u
#define XCPT_INTEGER_DIVIDE_BY_ZERO 0xC000009Bu

uint32_t arch_numero_excepcion(uint32_t kind, uint32_t vector)
{
    if (kind == KIND_EXCEPCION && vector == VECTOR_DE)
        return XCPT_INTEGER_DIVIDE_BY_ZERO;
    if ((kind == KIND_EXCEPCION && (vector == VECTOR_GP || vector == VECTOR_PF)) || kind == KIND_SEGUNDO_NIVEL)
        return XCPT_ACCESS_VIOLATION;
    return 0;
}
