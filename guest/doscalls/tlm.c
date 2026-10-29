/*
 * Thread-local memory of the guest DOSCALLS.DLL (Spec S10, R6; D-43, D-193,
 * D-206): DosAllocThreadLocalMemory (DOSCALLS.454) and
 * DosFreeThreadLocalMemory (DOSCALLS.455) are local, without VMCALL. Open
 * Watcom C, without runtime (-zl).
 *
 * The block holds 31 DWORDs, from 0x1BC00030 to 0x1BC000AB, at the same
 * linear address in every thread; the monitor maps that page of each thread
 * to its own frame (D-205, D-206). The state is two bitmaps of 31 bits in the
 * data object of DOSCALLS, private to each process (D-148): the DWORDs in use
 * and the first DWORD of every block. Both change together with one lock
 * cmpxchg8b, without locks, so two threads never get the same DWORD. A block
 * is the first hole that fits, from the lowest DWORD; every allocation zeroes
 * the block in the view of the calling thread.
 *
 * Codes (D-193, observed in ArcaOS, TLM; docs/fuentes.md): cb of 0 or more
 * than 8 -> 87; no hole -> 8; freeing an address that is not the start of a
 * block in use (a double free included) -> 87.
 */

#define NO_ERROR 0u
#define ERROR_NOT_ENOUGH_MEMORY 8u
#define ERROR_INVALID_PARAMETER 87u

#define TLM_BLOQUE 0x1BC00030ul   /* first DWORD (D-193) */
#define TLM_DWORDS 31u
#define TLM_MAX_CB 8u

typedef unsigned long ULONG;

/* DWORDs in use (low half) and first DWORD of each block (high half). */
static volatile ULONG estado[2];

/*
 * lock cmpxchg8b: if *p equals viejo_hi:viejo_lo, stores nuevo_hi:nuevo_lo and
 * returns 1; otherwise returns 0.
 */
extern ULONG cas64(volatile ULONG *p, ULONG viejo_lo, ULONG viejo_hi, ULONG nuevo_lo, ULONG nuevo_hi);
#pragma aux cas64 = \
    "lock cmpxchg8b [esi]" \
    "setz al" \
    "movzx eax, al" \
    parm [esi] [eax] [edx] [ebx] [ecx] \
    value [eax] \
    modify exact [eax edx];

ULONG __syscall dos_alloc_thread_local_memory(ULONG cb, ULONG **p)
{
    ULONG usados, inicios, mascara, i, k;
    volatile ULONG *bloque;

    if (cb == 0 || cb > TLM_MAX_CB)
        return ERROR_INVALID_PARAMETER;
    mascara = (1ul << cb) - 1;
    for (;;) {
        usados = estado[0];
        inicios = estado[1];
        for (i = 0; i + cb <= TLM_DWORDS; i++) {
            if ((usados & (mascara << i)) == 0)
                break;
        }
        if (i + cb > TLM_DWORDS)
            return ERROR_NOT_ENOUGH_MEMORY;
        if (cas64(estado, usados, inicios, usados | (mascara << i), inicios | (1ul << i)))
            break;
    }
    bloque = (volatile ULONG *)(TLM_BLOQUE + 4 * i);
    for (k = 0; k < cb; k++)
        bloque[k] = 0;
    *p = (ULONG *)bloque;
    return NO_ERROR;
}

ULONG __syscall dos_free_thread_local_memory(ULONG p)
{
    ULONG usados, inicios, mascara, i, j;

    if (p < TLM_BLOQUE || (p - TLM_BLOQUE) % 4 != 0 || (p - TLM_BLOQUE) / 4 >= TLM_DWORDS)
        return ERROR_INVALID_PARAMETER;
    i = (p - TLM_BLOQUE) / 4;
    for (;;) {
        usados = estado[0];
        inicios = estado[1];
        if ((inicios & (1ul << i)) == 0)
            return ERROR_INVALID_PARAMETER;
        /* The block: from i while the DWORDs are in use and none starts another block. */
        mascara = 0;
        for (j = i; j < TLM_DWORDS && (usados & (1ul << j)) != 0 && (j == i || (inicios & (1ul << j)) == 0); j++)
            mascara |= 1ul << j;
        if (cas64(estado, usados, inicios, usados & ~mascara, inicios & ~(1ul << i)))
            return NO_ERROR;
    }
}
