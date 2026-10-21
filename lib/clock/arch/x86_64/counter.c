/*
 * Counter of lib/clock on x86_64 (Spec ST, R1; D-189): the TSC. LFENCE
 * keeps RDTSC from running ahead of the loads of the sequence window.
 */

#include "clock.h"

uint64_t clock_arch_counter(void)
{
    uint32_t lo, hi;

    __asm__ volatile("lfence\n\trdtsc" : "=a"(lo), "=d"(hi) : : "memory");
    return ((uint64_t)hi << 32) | lo;
}
