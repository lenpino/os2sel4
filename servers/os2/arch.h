/*
 * Architecture part of the OS/2 server (Spec H7, R2; D-143, D-145): what the
 * personality needs to know of the exceptions that the monitor reports
 * (os2proc.exception, D-89), whose kinds and vectors are those of the
 * architecture. The implementation lives in arch/<arch>/.
 */

#pragma once

#include <stdint.h>

/*
 * The number of the OS/2 exception (bsexcpt.h) of a report of the monitor
 * with its kind and vector, or 0 if no number is established for that cause
 * yet: H7b translates the exceptions (D-105). The codeResult of TC_EXCEPTION
 * is its 16 low bits (an inferred rule, Spec H7, decisions of R2).
 */
uint32_t arch_numero_excepcion(uint32_t kind, uint32_t vector);
