/*
 * SHA-256 of the H9b manifest (Spec H9, «H9b», «Probe and manifest»).
 * Algorithm: FIPS PUB 180-4, section 6.2. Not compatibility data: the hash
 * only lets the host compare the bytes that each client read.
 *
 * Portable C89 without a runtime: Open Watcom compiles it for H9BOS2.EXE
 * (-zl, no library) and gcc for the host test (test/h9b/test_h9bsha.c) and,
 * in R3, for the native client. No 64-bit arithmetic (Open Watcom would call
 * runtime helpers for it) and no library calls (memcpy, memset).
 */

#ifndef H9BSHA_H
#define H9BSHA_H

/* 32 bits in Open Watcom 386 and in gcc on x86_64 and i386. */
typedef unsigned int h9b_u32;

typedef struct {
    h9b_u32 h[8];
    h9b_u32 bits_alto, bits_bajo; /* message length in bits, high and low words */
    unsigned char bloque[64];
    h9b_u32 usados;               /* bytes in bloque */
} h9b_sha256;

void h9b_sha256_ini(h9b_sha256 *s);
void h9b_sha256_agregar(h9b_sha256 *s, const void *datos, h9b_u32 n);
/* Writes the 32 bytes of the digest and leaves s unusable until the next
 * h9b_sha256_ini. */
void h9b_sha256_fin(h9b_sha256 *s, unsigned char resumen[32]);

#endif
