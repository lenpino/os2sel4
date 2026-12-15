/* Fake clock.h for test_i8042.c (BUG-016): the time of a key does not matter here. */

#pragma once

#include <stdint.h>

typedef struct {
    uint64_t v;
} os_instant_t;

static inline os_instant_t os_instant(uint64_t v)
{
    os_instant_t t = { v };

    return t;
}

static inline int clock_now(os_instant_t *now)
{
    now->v = 0;
    return 0;
}

static inline uint32_t clock_ms_count(os_instant_t t)
{
    return (uint32_t)t.v;
}
