/*
 * SKTERM.DLL (Spec S11, R4; D-251, precision of 9 November 2026): its
 * termination routine writes 64 KB of the marker 0xDD to sink, through the
 * transfer window of thread 1 (dtent.asm saves the registers and calls
 * DtEntrada).
 */

#include "s0.h"

#define H_SINK 3u
#define TAM 0x10000u
#define MARCA 0xDDu

/* Block that dtent.asm builds on the stack. */
typedef struct {
    ULONG fs, eax, ebx, ecx, edx, esi, edi, ebp, efl;
    ULONG ret, hmod, flag;
} SK_ENTRADA;

static UCHAR buf[TAM];

ULONG __syscall SkNada(void)
{
    return 0;
}

ULONG __syscall DtEntrada(SK_ENTRADA *b)
{
    ULONG i, n;

    if (b->flag == 1) {
        for (i = 0; i < TAM; i++)
            buf[i] = MARCA;
        DosWrite(H_SINK, buf, TAM, &n);
    }
    return 1;
}
