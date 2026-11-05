/*
 * Tick grid of the OS/2 personality (ST amendment E1; D-215). A virtual,
 * global grid anchored at instant 0 of the boot, of period
 * OS2TICK_PERIOD_NS, derived from os2_timer_interval of servers.toml (the
 * same source as QSV_TIMER_INTERVAL). The time server and lib/clock keep
 * their full resolution: the grid is a policy of the personality only.
 * Neutral code with no external symbols.
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "gen_cspace.h"
#include "os_tipos.h"

/* Period of the grid: os2_timer_interval is in tenths of ms. */
#define OS2TICK_PERIOD_NS ((uint64_t)GEN_OS2_TIMER_INTERVAL * 100000u)
#define OS2TICK_NS_PER_MS 1000000u

/* Last point of the grid at or before now. */
os_instant_t tick_floor(os_instant_t now);

/*
 * Deadline of DosSleep(ms) with ms > 0: the first point of the grid strictly
 * after now + ms (D-215), in *deadline. ms is widened to 64 bits before
 * scaling. false, with *deadline unchanged, if the deadline does not fit in
 * 64 bits (ST E1, R2: an overflow is detected, never saturated).
 */
bool tick_deadline(os_instant_t now, uint32_t ms, os_instant_t *deadline);

/*
 * The conversion monitor.tick_deadline (ST E1, R2): reads the clock once with
 * now (clock_now in the monitor, the base of time.wait_until, D-190) and
 * computes tick_deadline. false if the clock fails or the deadline overflows;
 * the dispatch then reports an internal error (D-92).
 */
bool tick_sleep_deadline(enum os_status (*now)(os_instant_t *), uint32_t ms, os_instant_t *deadline);

/*
 * Deadline of DosRequestMutexSem(ms) with ms other than 0 and 0xFFFFFFFF (Spec
 * SM; D-218, D-247): the first instant the clock can represent that is not
 * before now + ms milliseconds. The instants of the clock are nanoseconds, so
 * that is now + ms * 1e6, with no rounding to the tick grid (it is not the
 * rule of DosSleep). false, with *deadline unchanged, if the sum does not fit
 * in 64 bits or lands on UINT64_MAX, which means "indefinite".
 */
bool sem_deadline(os_instant_t now, uint32_t ms, os_instant_t *deadline);

/*
 * The conversion monitor.sem_deadline for a finite ms: reads the clock once
 * with now (clock_now in the monitor) and computes sem_deadline. false if the
 * clock fails or the deadline overflows; the dispatch then reports an internal
 * error (D-92).
 */
bool sem_wait_deadline(enum os_status (*now)(os_instant_t *), uint32_t ms, os_instant_t *deadline);

/* QSV_MS_COUNT: the milliseconds of the last tick, modulo 2^32 (D-215). */
uint32_t tick_ms_count(os_instant_t now);
