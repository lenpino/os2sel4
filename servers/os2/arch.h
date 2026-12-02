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

/*
 * Spec H7b, R2 (D-297, D-302): the raw data of a report of the monitor
 * (os2proc.exception) and its translation by cause. acceso is the field of
 * the same name of the report: the values of ACCESS_* of
 * idl/os2/os2proc.toml (checked equal at compile time in os2.c).
 */
#define ARCH_ACCESO_LECTURA 0x1u
#define ARCH_ACCESO_ESCRITURA 0x2u
#define ARCH_ACCESO_ESPACIO 0x8u
#define ARCH_ACCESO_LIMITE 0x10u

struct arch_falla {
    uint32_t kind, vector, error, addr, insn, acceso;
};

struct arch_xcpt {
    uint32_t numero, nparam, info[2];
};

/* 1 and the number and parameters of the OS/2 exception of f, or 0 if its cause has no number yet. */
int arch_traducir(const struct arch_falla *f, struct arch_xcpt *x);

/* 1 if the four bytes insn (little-endian) start a privileged instruction of ring 3 (for #GP(0)). */
int arch_privilegiada(uint32_t insn);
