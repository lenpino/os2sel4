/*
 * Architecture interface of the time server (Spec ST; D-181, D-189): the
 * counter of lib/clock and the one-shot timer whose expiry raises the
 * interrupt of servers.toml (GEN_SLOT_IRQ, notification bit
 * KAL42_NOTIFY_IRQ). Implemented in arch/<arch>/, chosen by CMake.
 * x86_64: TSC calibrated against channel 2 of the PIT; channel 0 of the PIT
 * in mode 0 (one-shot), through the IOAPIC.
 */

#pragma once

#include <sel4/sel4.h>
#include <stdint.h>

/* Source of the clock reported by time.info. */
#define TIME_SOURCE_TSC_PIT 1u   /* TSC calibrated with the PIT (D-189) */

/*
 * Calibrates the counter of lib/clock and leaves its frequency in *hz.
 * Wraps the I/O of the device: returns the seL4 error of the first port
 * access that fails.
 */
seL4_Error arch_counter_calibrate(uint64_t *hz);

/* 1 if the counter keeps its rate in every power state, 0 otherwise. */
int arch_counter_invariant(void);

/* Source of the clock (TIME_SOURCE_*) and resolution of the timer, in ns. */
uint32_t arch_clock_source(void);
uint64_t arch_timer_resolution_ns(void);

/* Longest interval the timer can be armed for, in ns. */
uint64_t arch_timer_max_ns(void);

/*
 * Arms the timer to raise its interrupt once, after ns (at least one tick,
 * at most arch_timer_max_ns()). Wraps the I/O: returns its seL4 error.
 */
seL4_Error arch_timer_arm(uint64_t ns);

/* The count arch_timer_arm(ns) loads, in ticks of the timer, and a count in
 * ns. Diagnosis only (late.h). */
uint32_t arch_timer_count(uint64_t ns);
uint64_t arch_timer_count_ns(uint32_t count);

/* Disarms the timer: no interrupt until the next arch_timer_arm. */
seL4_Error arch_timer_disarm(void);
