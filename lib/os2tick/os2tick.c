/*
 * Tick grid of the OS/2 personality (ST amendment E1; D-215). See os2tick.h.
 */

#include "os2tick.h"

os_instant_t tick_floor(os_instant_t now)
{
    uint64_t v = os_instant_v(now);

    return os_instant(v - v % OS2TICK_PERIOD_NS);
}

os_instant_t tick_deadline(os_instant_t now, uint32_t ms)
{
    uint64_t d = (uint64_t)ms * OS2TICK_NS_PER_MS;
    uint64_t v = os_instant_v(now);
    uint64_t base;

    if (v > UINT64_MAX - d)
        return os_instant(UINT64_MAX);
    base = os_instant_v(tick_floor(os_instant(v + d)));
    if (base > UINT64_MAX - OS2TICK_PERIOD_NS)
        return os_instant(UINT64_MAX);
    return os_instant(base + OS2TICK_PERIOD_NS);
}

uint32_t tick_ms_count(os_instant_t now)
{
    return (uint32_t)(os_instant_v(tick_floor(now)) / OS2TICK_NS_PER_MS);
}
