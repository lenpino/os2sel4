/*
 * Tick grid of the OS/2 personality (ST amendment E1; D-215). A virtual,
 * global grid anchored at instant 0 of the boot, of period
 * OS2TICK_PERIOD_NS, derived from os2_timer_interval of servers.toml (the
 * same source as QSV_TIMER_INTERVAL). The time server and lib/clock keep
 * their full resolution: the grid is a policy of the personality only.
 * Neutral code with no external symbols.
 */

#pragma once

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
 * after now + ms (D-215). ms is widened to 64 bits before scaling; a
 * deadline beyond the last representable point of the grid saturates to
 * UINT64_MAX (never reached).
 */
os_instant_t tick_deadline(os_instant_t now, uint32_t ms);

/* QSV_MS_COUNT: the milliseconds of the last tick, modulo 2^32 (D-215). */
uint32_t tick_ms_count(os_instant_t now);
