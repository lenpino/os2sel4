/*
 * Mapped clock (Spec ST, "Página de hora"; D-190). The time server writes
 * the clock page once, before task.ready; every task maps it read-only at
 * OS2SEL4_CLOCK_PAGE and reads the monotonic clock without IPC:
 *   ns = ns_base + ((counter - counter_base) * mult) >> shift
 * with a 128-bit product. The sequence counter is odd while time writes;
 * a reader retries until it sees the same even value before and after
 * reading. Neutral code: the counter itself is read in arch/<arch>/.
 */

#pragma once

#include <stdint.h>

#include "os_tipos.h"

#define CLOCK_PAGE_MAGIC 0x4B4C4353u   /* "SCLK" in memory order */
#define CLOCK_PAGE_VERSION 1u          /* changes if the format changes */

#define CLOCK_FLAG_VALID 1u            /* bit 0: the parameters are valid */
#define CLOCK_FLAG_INVARIANT 2u        /* bit 1: the counter is invariant */

#define CLOCK_NS_PER_MS 1000000ull

/* Format of the clock page, version 1 (offsets of the spec). */
struct clock_page {
    uint32_t magic;          /* 0x00 */
    uint32_t version;        /* 0x04 */
    uint64_t seq;            /* 0x08: odd while time writes */
    uint64_t counter_base;   /* 0x10: counter at calibration */
    uint64_t ns_base;        /* 0x18: instant at counter_base */
    uint32_t mult;           /* 0x20 */
    uint32_t shift;          /* 0x24 */
    uint64_t counter_hz;     /* 0x28: calibrated frequency of the counter */
    uint32_t flags;          /* 0x30: CLOCK_FLAG_* */
    uint32_t reserved;
};

_Static_assert(__builtin_offsetof(struct clock_page, seq) == 0x08, "clock page: seq");
_Static_assert(__builtin_offsetof(struct clock_page, counter_base) == 0x10, "clock page: counter_base");
_Static_assert(__builtin_offsetof(struct clock_page, ns_base) == 0x18, "clock page: ns_base");
_Static_assert(__builtin_offsetof(struct clock_page, mult) == 0x20, "clock page: mult");
_Static_assert(__builtin_offsetof(struct clock_page, shift) == 0x24, "clock page: shift");
_Static_assert(__builtin_offsetof(struct clock_page, counter_hz) == 0x28, "clock page: counter_hz");
_Static_assert(__builtin_offsetof(struct clock_page, flags) == 0x30, "clock page: flags");

/* Nanoseconds at counter value c (unsigned difference; 128-bit product). */
uint64_t clock_scale(uint64_t c, uint64_t counter_base, uint64_t ns_base, uint32_t mult, uint32_t shift);

/*
 * mult and shift for a counter of hz Hz: the largest shift <= 32 whose mult
 * fits in 32 bits. INVALID_ARGUMENT if hz is 0.
 */
enum os_status clock_mult_shift(uint64_t hz, uint32_t *mult, uint32_t *shift);

/*
 * Writer (the time server only): publishes the parameters of a counter of
 * hz Hz that reads counter_base at instant ns_base, with the sequence
 * protocol. flags gets CLOCK_FLAG_VALID added. INVALID_ARGUMENT (and the
 * page unchanged) if hz is 0.
 */
enum os_status clock_publish(volatile struct clock_page *p, uint64_t counter_base, uint64_t ns_base, uint64_t hz,
                             uint32_t flags);

/*
 * Reads the instant from page p; counter reads the counter inside the
 * sequence window. NOT_SUPPORTED if the page is not valid (bit 0 of flags,
 * magic or version); it never happens after time has started (D-190).
 */
enum os_status clock_read(const volatile struct clock_page *p, uint64_t (*counter)(void), os_instant_t *now);

/* Counter of the architecture (arch/<arch>/; x86_64: rdtsc). */
uint64_t clock_arch_counter(void);

/* clock_read on the page at OS2SEL4_CLOCK_PAGE with the counter of arch/. */
enum os_status clock_now(os_instant_t *now);

/* --- Conversions ---------------------------------------------------------------- */

static inline os_duration_t clock_duration_ms(uint32_t ms)
{
    return os_duration((uint64_t)ms * CLOCK_NS_PER_MS);
}

/* Whole milliseconds of an instant, modulo 2^32 (QSV_MS_COUNT, D-191). */
static inline uint32_t clock_ms_count(os_instant_t t)
{
    return (uint32_t)(os_instant_v(t) / CLOCK_NS_PER_MS);
}

/* Instant d after t. */
static inline os_instant_t clock_add(os_instant_t t, os_duration_t d)
{
    return os_instant(os_instant_v(t) + os_duration_v(d));
}
