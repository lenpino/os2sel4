/*
 * First frame of a strand on x86_64. See strand_arch.h and switch.S.
 */

#include "strand_arch.h"

#define FRAME_WORDS 8u   /* control state, r15, r14, r13, r12, rbx, rbp, return address */

void strand_arch_first(void);

void *strand_arch_prepare(void *top, void (*entry)(void))
{
    uint64_t *f = (uint64_t *)top - FRAME_WORDS;
    uint32_t mxcsr;
    uint16_t cw;

    __asm__ volatile("stmxcsr %0" : "=m"(mxcsr));
    __asm__ volatile("fnstcw %0" : "=m"(cw));
    f[0] = (uint64_t)cw << 32 | mxcsr;
    f[1] = f[2] = f[3] = f[4] = 0;
    f[5] = (uint64_t)(uintptr_t)entry;                /* rbx */
    f[6] = 0;                                         /* rbp */
    f[7] = (uint64_t)(uintptr_t)strand_arch_first;    /* the ret leaves the pointer in top, aligned */
    return f;
}
