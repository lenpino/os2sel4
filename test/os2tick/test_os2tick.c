/*
 * Host tests of lib/os2tick (ST amendment E1, R1; D-215): the period comes
 * from os2_timer_interval (310, T = 31 ms); tick_floor, tick_deadline
 * (strictly after now + ms, also when it falls exactly on a tick; ms widened
 * before scaling; overflow detected, R2), tick_sleep_deadline with a
 * simulated clock (one read per request; clock failure, R2) and
 * tick_ms_count (modulo 2^32). Spec SM R4 (D-247): sem_deadline is exactly
 * now + ms, with no rounding to the tick.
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

/* Deadline, or 0 (never a valid one: it is strictly after now + ms) on overflow. */
static uint64_t plazo(uint64_t v, uint32_t ms)
{
    os_instant_t d = os_instant(0);

    return tick_deadline(os_instant(v), ms, &d) ? os_instant_v(d) : 0;
}

/* Simulated clock: instant, status and number of reads. */
static uint64_t reloj_v;
static enum os_status reloj_estado;
static unsigned reloj_lecturas;

static enum os_status reloj(os_instant_t *now)
{
    reloj_lecturas++;
    if (reloj_estado == OS_OK)
        *now = os_instant(reloj_v);
    return reloj_estado;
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

static void plazo_desbordado(void)
{
    os_instant_t d = os_instant(7);

    CHECK(!tick_deadline(os_instant(UINT64_MAX - 5), 1, &d));
    CHECK_EQ(os_instant_v(d), 7);   /* unchanged */
    CHECK_EQ(plazo(UINT64_MAX - MS, 1), 0);
    CHECK_EQ(plazo(UINT64_MAX - 0xFFFFFFFFull * MS + 1, 0xFFFFFFFFu), 0);
    /* now + ms fits but the next tick does not. */
    CHECK_EQ(plazo(UINT64_MAX - MS - 1, 1), 0);
    /* The last point that fits is still reached. */
    uint64_t ultimo = UINT64_MAX - UINT64_MAX % T;
    CHECK_EQ(plazo(ultimo - 2 * MS, 1), ultimo);
}

static void plazo_con_reloj_simulado(void)
{
    os_instant_t d = os_instant(7);

    /* One read of the clock per request, on the grid of D-215. */
    reloj_v = T + 1000;
    reloj_estado = OS_OK;
    reloj_lecturas = 0;
    CHECK(tick_sleep_deadline(reloj, 31, &d));
    CHECK_EQ(os_instant_v(d), 3 * T);
    CHECK_EQ(reloj_lecturas, 1);
    CHECK(tick_sleep_deadline(reloj, 30, &d));
    CHECK_EQ(os_instant_v(d), 2 * T);
    CHECK_EQ(reloj_lecturas, 2);
    /* Clock failure: false and the deadline unchanged, never now = 0. */
    reloj_estado = OS_NOT_SUPPORTED;
    d = os_instant(7);
    CHECK(!tick_sleep_deadline(reloj, 1, &d));
    CHECK_EQ(os_instant_v(d), 7);
    CHECK_EQ(reloj_lecturas, 3);
    /* Overflow from the clock value. */
    reloj_estado = OS_OK;
    reloj_v = UINT64_MAX - 5;
    CHECK(!tick_sleep_deadline(reloj, 1, &d));
    CHECK_EQ(os_instant_v(d), 7);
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

/* Deadline of a mutex wait, or 0 on overflow (a real one is always after now). */
static uint64_t plazo_sem(uint64_t v, uint32_t ms)
{
    os_instant_t d = os_instant(0);

    return sem_deadline(os_instant(v), ms, &d) ? os_instant_v(d) : 0;
}

static void sem_plazo_exacto(void)
{
    uint64_t v;

    /* now + ms in nanoseconds, whatever the grid: the values SEMMTX measured (D-247). */
    CHECK_EQ(plazo_sem(5 * MS, 1), 6 * MS);
    CHECK_EQ(plazo_sem(5 * MS, 10), 15 * MS);
    CHECK_EQ(plazo_sem(5 * MS + 123, 31), 36 * MS + 123);
    CHECK_EQ(plazo_sem(1, 100), 100 * MS + 1);
    /* Never earlier than now + ms, and not later either: the first representable. */
    for (v = 1; v < 5000000ull; v += 99991ull) {
        uint32_t ms;

        for (ms = 1; ms < 200; ms += 17) {
            CHECK_EQ(plazo_sem(v, ms), v + (uint64_t)ms * MS);
        }
    }
    /* ms is widened before scaling: 2^32 - 2 ms is 4.29e15 ns, not a wrapped value. */
    CHECK_EQ(plazo_sem(0, 0xFFFFFFFEu), 0xFFFFFFFEull * MS);
}

static void sem_plazo_desbordado(void)
{
    os_instant_t d = os_instant(7);

    CHECK_EQ(plazo_sem(UINT64_MAX - 5, 1), 0);
    CHECK_EQ(plazo_sem(UINT64_MAX - MS + 1, 1), 0);   /* the sum does not fit */
    CHECK_EQ(plazo_sem(UINT64_MAX - MS, 1), 0);       /* lands on UINT64_MAX: that is "indefinite" */
    CHECK(!sem_deadline(os_instant(UINT64_MAX), 1, &d));
    CHECK_EQ(os_instant_v(d), 7);
    /* One nanosecond less than that does fit. */
    CHECK_EQ(plazo_sem(UINT64_MAX - MS - 1, 1), UINT64_MAX - 1);
}

static void sem_plazo_con_reloj_simulado(void)
{
    os_instant_t d = os_instant(7);

    reloj_v = 40 * MS + 5;
    reloj_estado = OS_OK;
    reloj_lecturas = 0;
    CHECK(sem_wait_deadline(reloj, 1, &d));
    CHECK_EQ(os_instant_v(d), 41 * MS + 5);
    CHECK_EQ(reloj_lecturas, 1);   /* one read per request */
    reloj_estado = OS_NOT_SUPPORTED;
    d = os_instant(7);
    CHECK(!sem_wait_deadline(reloj, 1, &d));
    CHECK_EQ(os_instant_v(d), 7);
    reloj_estado = OS_OK;
    reloj_v = UINT64_MAX - 5;
    CHECK(!sem_wait_deadline(reloj, 1, &d));
    CHECK_EQ(os_instant_v(d), 7);
}

int main(void)
{
    PRUEBA(periodo);
    PRUEBA(piso_de_la_cuadricula);
    PRUEBA(plazo_estrictamente_posterior);
    PRUEBA(plazo_sin_desborde_de_32_bits);
    PRUEBA(plazo_desbordado);
    PRUEBA(plazo_con_reloj_simulado);
    PRUEBA(cuenta_de_milisegundos);
    PRUEBA(sem_plazo_exacto);
    PRUEBA(sem_plazo_desbordado);
    PRUEBA(sem_plazo_con_reloj_simulado);
    return PRUEBA_FIN();
}
