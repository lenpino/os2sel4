/*
 * Host tests of lib/os2tick (ST amendment E1, R1; D-215): the period comes
 * from os2_timer_interval (310, T = 31 ms); tick_floor, tick_deadline
 * (strictly after now + ms, also when it falls exactly on a tick; ms widened
 * before scaling; saturation) and tick_ms_count (modulo 2^32).
 */

#include "os2tick.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

#define T 31000000ull
#define MS 1000000ull

static uint64_t piso(uint64_t v)
{
    return os_instant_v(tick_floor(os_instant(v)));
}

static uint64_t plazo(uint64_t v, uint32_t ms)
{
    return os_instant_v(tick_deadline(os_instant(v), ms));
}

static uint32_t cuenta(uint64_t v)
{
    return tick_ms_count(os_instant(v));
}

static void periodo(void)
{
    CHECK_EQ(GEN_OS2_TIMER_INTERVAL, 310);
    CHECK_EQ(OS2TICK_PERIOD_NS, T);
}

static void piso_de_la_cuadricula(void)
{
    CHECK_EQ(piso(0), 0);
    CHECK_EQ(piso(T - 1), 0);
    CHECK_EQ(piso(T), T);
    CHECK_EQ(piso(2 * T + 5), 2 * T);
    CHECK_EQ(piso(UINT64_MAX), UINT64_MAX - UINT64_MAX % T);
}

static void plazo_estrictamente_posterior(void)
{
    /* From the start of the boot: DosSleep(1) wakes at the first tick. */
    CHECK_EQ(plazo(0, 1), T);
    /* Right after waking on a tick: 1 to 30 ms give one tick. */
    CHECK_EQ(plazo(T, 1), 2 * T);
    CHECK_EQ(plazo(T, 30), 2 * T);
    /* now + ms exactly on a tick: the next one (31 ms after a tick, two ticks). */
    CHECK_EQ(plazo(T, 31), 3 * T);
    CHECK_EQ(plazo(0, 31), 2 * T);
    CHECK_EQ(plazo(T, 62), 4 * T);
    /* Just past a tick, as after a real wakeup: 31 ms also gives two ticks. */
    CHECK_EQ(plazo(T + 1000, 31), 3 * T);
    CHECK_EQ(plazo(T + 1000, 30), 2 * T);
    /* Just before a tick. */
    CHECK_EQ(plazo(2 * T - 1, 1), 3 * T);
    CHECK_EQ(plazo(2 * T - 1 * MS - 1, 1), 2 * T);
    /* Always a point of the grid, strictly after now + ms. */
    for (uint64_t v = 0; v < 3 * T; v += 777777) {
        for (uint32_t ms = 1; ms <= 70; ms++) {
            uint64_t p = plazo(v, ms);
            CHECK(p % T == 0 && p > v + ms * MS && p <= v + ms * MS + T);
        }
    }
}

static void plazo_sin_desborde_de_32_bits(void)
{
    uint64_t d = 0xFFFFFFFFull * MS;

    /* ms * 10^6 in 32 bits would wrap; the deadline is beyond 2^32 ms. */
    CHECK_EQ(plazo(0, 0xFFFFFFFFu), (d / T + 1) * T);
    CHECK(plazo(0, 0xFFFFFFFFu) > (1ull << 32) * MS);
    CHECK_EQ(plazo(5 * T, 0x80000000u), (5 * T + 0x80000000ull * MS) / T * T + T);
}

static void plazo_saturado(void)
{
    CHECK_EQ(plazo(UINT64_MAX - 5, 1), UINT64_MAX);
    CHECK_EQ(plazo(UINT64_MAX - MS, 1), UINT64_MAX);
    CHECK_EQ(plazo(UINT64_MAX - 0xFFFFFFFFull * MS + 1, 0xFFFFFFFFu), UINT64_MAX);
    /* The last point that fits is still reached. */
    uint64_t ultimo = UINT64_MAX - UINT64_MAX % T;
    CHECK_EQ(plazo(ultimo - 2 * MS, 1), ultimo);
}

static void cuenta_de_milisegundos(void)
{
    /* k * 31 ms passes 2^32 ms for the first time at k = 138547333. */
    uint64_t k = 138547333ull;

    CHECK_EQ(cuenta(0), 0);
    CHECK_EQ(cuenta(T - 1), 0);
    CHECK_EQ(cuenta(T), 31);
    CHECK_EQ(cuenta(2 * T + T / 2), 62);
    CHECK_EQ(cuenta((k - 1) * T + 5), 4294967292u);
    CHECK_EQ(cuenta(k * T + 5), 27);
    /* Across the wrap the step is still 31 (modulo 2^32). */
    CHECK_EQ((uint32_t)(cuenta(k * T) - cuenta((k - 1) * T)), 31);
}

int main(void)
{
    PRUEBA(periodo);
    PRUEBA(piso_de_la_cuadricula);
    PRUEBA(plazo_estrictamente_posterior);
    PRUEBA(plazo_sin_desborde_de_32_bits);
    PRUEBA(plazo_saturado);
    PRUEBA(cuenta_de_milisegundos);
    return PRUEBA_FIN();
}
