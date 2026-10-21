/*
 * Mapped clock (Spec ST, R1; D-190). See clock.h.
 */

#include "clock.h"
#include "os2sel4_boot.h"

#define NS_PER_S 1000000000ull

uint64_t clock_scale(uint64_t c, uint64_t counter_base, uint64_t ns_base, uint32_t mult, uint32_t shift)
{
    unsigned __int128 p = (unsigned __int128)(c - counter_base) * mult;

    return ns_base + (uint64_t)(p >> shift);
}

enum os_status clock_mult_shift(uint64_t hz, uint32_t *mult, uint32_t *shift)
{
    uint32_t s;

    if (hz == 0)
        return OS_INVALID_ARGUMENT;
    /* 10^9 × 2^32 < 2^64: the quotient never needs 128 bits. */
    for (s = 32;; s--) {
        uint64_t m = (NS_PER_S << s) / hz;

        if (m <= 0xFFFFFFFFull || s == 0) {
            *mult = (uint32_t)m;
            *shift = s;
            return OS_OK;
        }
    }
}

enum os_status clock_publish(volatile struct clock_page *p, uint64_t counter_base, uint64_t ns_base, uint64_t hz,
                             uint32_t flags)
{
    uint32_t mult, shift;
    uint64_t seq = p->seq;

    if (clock_mult_shift(hz, &mult, &shift) != OS_OK)
        return OS_INVALID_ARGUMENT;
    p->seq = seq | 1u;
    __atomic_thread_fence(__ATOMIC_RELEASE);
    p->magic = CLOCK_PAGE_MAGIC;
    p->version = CLOCK_PAGE_VERSION;
    p->counter_base = counter_base;
    p->ns_base = ns_base;
    p->mult = mult;
    p->shift = shift;
    p->counter_hz = hz;
    p->flags = flags | CLOCK_FLAG_VALID;
    __atomic_thread_fence(__ATOMIC_RELEASE);
    p->seq = (seq | 1u) + 1u;
    return OS_OK;
}

enum os_status clock_read(const volatile struct clock_page *p, uint64_t (*counter)(void), os_instant_t *now)
{
    uint64_t seq, c, base, ns;
    uint32_t magic, version, mult, shift, flags;

    for (;;) {
        seq = p->seq;
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        magic = p->magic;
        version = p->version;
        base = p->counter_base;
        ns = p->ns_base;
        mult = p->mult;
        shift = p->shift;
        flags = p->flags;
        c = counter();
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        /* Odd: time is writing. Every round reads the counter, so the loop
         * needs no other progress point (the host tests rely on it). */
        if (!(seq & 1u) && p->seq == seq)
            break;
    }
    if (!(flags & CLOCK_FLAG_VALID) || magic != CLOCK_PAGE_MAGIC || version != CLOCK_PAGE_VERSION)
        return OS_NOT_SUPPORTED;
    *now = os_instant(clock_scale(c, base, ns, mult, shift));
    return OS_OK;
}

enum os_status clock_now(os_instant_t *now)
{
    return clock_read((const volatile struct clock_page *)OS2SEL4_CLOCK_PAGE, clock_arch_counter, now);
}
