/*
 * Host tests of lib/clock (Spec ST, R1): conversion with mult and shift,
 * the sequence protocol with a simulated writer, and overflow of the
 * product.
 */

#include <string.h>

#include "clock.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

static struct clock_page pagina;
static uint64_t contador;          /* value the fake counter returns */
static unsigned lecturas;          /* calls of the fake counter */
static void (*al_leer)(unsigned);  /* simulated writer, run on every read */

static uint64_t leer(void)
{
    lecturas++;
    if (al_leer != NULL)
        al_leer(lecturas);
    return contador;
}

/* clock_now reads the page at OS2SEL4_CLOCK_PAGE: never called here. */
uint64_t clock_arch_counter(void)
{
    return 0;
}

static void reiniciar(void)
{
    memset(&pagina, 0, sizeof pagina);
    contador = 0;
    lecturas = 0;
    al_leer = NULL;
}

static void mult_shift(void)
{
    uint32_t m = 0, s = 0;

    CHECK_EQ(clock_mult_shift(0, &m, &s), OS_INVALID_ARGUMENT);
    /* 1 GHz: one tick per ns; 2^32 does not fit, so shift 31. */
    CHECK_EQ(clock_mult_shift(1000000000ull, &m, &s), OS_OK);
    CHECK_EQ(s, 31);
    CHECK_EQ(m, 0x80000000u);
    CHECK_EQ(clock_scale(1000, 0, 0, m, s), 1000);
    /* 3 GHz: the largest shift is 32 and mult fits. */
    CHECK_EQ(clock_mult_shift(3000000000ull, &m, &s), OS_OK);
    CHECK_EQ(s, 32);
    CHECK_EQ(m, 1431655765u);
    /* PIT, 1 193 182 Hz: mult would not fit with shift 32. */
    CHECK_EQ(clock_mult_shift(1193182ull, &m, &s), OS_OK);
    CHECK(s < 32);
    CHECK(m > 0x7FFFFFFFu);
    CHECK_EQ(clock_scale(1193182ull, 0, 0, m, s) / 1000, 999999);
    /* 1 Hz: shift 0, mult 10^9. */
    CHECK_EQ(clock_mult_shift(1, &m, &s), OS_OK);
    CHECK_EQ(s, 2);
    CHECK_EQ(clock_scale(1, 0, 0, m, s), 1000000000ull);
}

static void conversion(void)
{
    uint32_t m, s;
    uint64_t hz = 2400000000ull;

    clock_mult_shift(hz, &m, &s);
    /* One second of counter is one second, within 1 ns per second. */
    CHECK(clock_scale(5 + hz, 5, 0, m, s) >= 999999999ull);
    CHECK(clock_scale(5 + hz, 5, 0, m, s) <= 1000000000ull);
    /* ns_base is added; the difference is taken from counter_base. */
    CHECK_EQ(clock_scale(1000, 1000, 77, m, s), 77);
    CHECK_EQ(clock_scale(1000 + 2400, 1000, 77, m, s), 77 + 999);
}

static void desborde(void)
{
    uint32_t m, s;
    uint64_t hz = 3000000000ull, horas = 24ull * 3600ull * 365ull;   /* a year of TSC */
    uint64_t c = hz * horas, ns;

    clock_mult_shift(hz, &m, &s);
    /* c × mult needs more than 64 bits. */
    CHECK((unsigned __int128)c * m > (unsigned __int128)UINT64_MAX);
    ns = clock_scale(c, 0, 0, m, s);
    CHECK(ns <= horas * 1000000000ull);
    CHECK(horas * 1000000000ull - ns < horas);   /* less than 1 ns per second off */
    /* A counter that wraps past 2^64 still gives the unsigned difference. */
    CHECK_EQ(clock_scale(10, UINT64_MAX - 9, 0, 1u << 31, 31), 20);
}

static void sin_publicar(void)
{
    os_instant_t t = os_instant(5);

    reiniciar();
    CHECK_EQ(clock_read(&pagina, leer, &t), OS_NOT_SUPPORTED);
    CHECK_EQ(os_instant_v(t), 5);
    CHECK_EQ(clock_publish(&pagina, 0, 0, 0, 0), OS_INVALID_ARGUMENT);
    CHECK_EQ(pagina.seq, 0);
    CHECK_EQ(pagina.flags, 0);
}

static void publicar_y_leer(void)
{
    os_instant_t t;

    reiniciar();
    CHECK_EQ(clock_publish(&pagina, 100, 0, 1000000000ull, CLOCK_FLAG_INVARIANT), OS_OK);
    CHECK_EQ(pagina.magic, CLOCK_PAGE_MAGIC);
    CHECK_EQ(pagina.version, CLOCK_PAGE_VERSION);
    CHECK_EQ(pagina.seq, 2);
    CHECK_EQ(pagina.flags, CLOCK_FLAG_VALID | CLOCK_FLAG_INVARIANT);
    CHECK_EQ(pagina.counter_hz, 1000000000ull);
    contador = 1100;
    CHECK_EQ(clock_read(&pagina, leer, &t), OS_OK);
    CHECK_EQ(os_instant_v(t), 1000);
    CHECK_EQ(lecturas, 1);
    /* A second publication keeps the sequence even and growing. */
    CHECK_EQ(clock_publish(&pagina, 100, 0, 1000000000ull, 0), OS_OK);
    CHECK_EQ(pagina.seq, 4);
    /* Wrong version or magic: not supported. */
    pagina.version = 2;
    CHECK_EQ(clock_read(&pagina, leer, &t), OS_NOT_SUPPORTED);
    pagina.version = CLOCK_PAGE_VERSION;
    pagina.magic = 0;
    CHECK_EQ(clock_read(&pagina, leer, &t), OS_NOT_SUPPORTED);
}

/* Writer that changes the page in the middle of the first read. */
static void escritor_durante(unsigned n)
{
    if (n == 1)
        clock_publish(&pagina, 0, 5000, 1000000000ull, 0);
}

/* Writer that leaves the sequence odd for two reads, then ends. */
static void escritor_impar(unsigned n)
{
    if (n == 1)
        pagina.seq |= 1u;
    if (n == 3) {
        pagina.ns_base = 9000;
        pagina.seq++;
    }
}

static void secuencia(void)
{
    os_instant_t t;

    reiniciar();
    clock_publish(&pagina, 0, 0, 1000000000ull, 0);
    contador = 10;
    al_leer = escritor_durante;
    CHECK_EQ(clock_read(&pagina, leer, &t), OS_OK);
    /* The first read saw ns_base 0 and is retried with 5000. */
    CHECK_EQ(lecturas, 2);
    CHECK_EQ(os_instant_v(t), 5010);

    reiniciar();
    clock_publish(&pagina, 0, 0, 1000000000ull, 0);
    contador = 10;
    al_leer = escritor_impar;
    CHECK_EQ(clock_read(&pagina, leer, &t), OS_OK);
    CHECK_EQ(os_instant_v(t), 9010);
    /* Rounds 1 to 3 see the change or an odd sequence; round 4 is clean. */
    CHECK_EQ(lecturas, 4);
}

static void conversiones(void)
{
    CHECK_EQ(os_duration_v(clock_duration_ms(0)), 0);
    CHECK_EQ(os_duration_v(clock_duration_ms(50)), 50000000ull);
    CHECK_EQ(os_duration_v(clock_duration_ms(0xFFFFFFFFu)), 0xFFFFFFFFull * 1000000ull);
    CHECK_EQ(clock_ms_count(os_instant(1999999)), 1);
    /* Modulo 2^32 milliseconds (about 49.7 days). */
    CHECK_EQ(clock_ms_count(os_instant((0x100000000ull + 7) * 1000000ull)), 7);
    CHECK_EQ(os_instant_v(clock_add(os_instant(10), os_duration(5))), 15);
}

int main(void)
{
    PRUEBA(mult_shift);
    PRUEBA(conversion);
    PRUEBA(desborde);
    PRUEBA(sin_publicar);
    PRUEBA(publicar_y_leer);
    PRUEBA(secuencia);
    PRUEBA(conversiones);
    return PRUEBA_FIN();
}
