/*
 * Common part of i8espera and i8gira (bounded diagnosis of I-8, step 2;
 * test/i8/README.md): the clock, the gaps kept in memory and the lines
 * printed at the end. Ages are the clock of lib/clock, in ns from the
 * calibration of the TSC by time, as edad_ms of the line of time.
 */

#pragma once

#include <stdint.h>

#include "clock.h"
#include "gen_proc_client.h"
#include "kal42_boot.h"

#define I8_MS 1000000ull
#define I8_DURACION_NS (120000ull * I8_MS)   /* 120 s of clock */
#define I8_UMBRAL_NS (20ull * I8_MS)         /* a gap over 20 ms is kept */
#define I8_MAX_HUECOS 32u

#ifdef I8_REPOSO
#define I8_MODO "reposo"
#else
#define I8_MODO "carga"
#endif

struct i8_hueco {
    uint64_t edad_ns;    /* age at the start of the gap */
    uint64_t largo_ns;   /* its length */
};

struct i8_huecos {
    struct i8_hueco h[I8_MAX_HUECOS];
    uint32_t n;          /* kept */
    uint32_t perdidos;   /* over I8_UMBRAL_NS that did not fit */
    uint64_t max_ns;     /* the largest of all, kept or not */
};

static inline void i8_falla(const char *quien, const char *paso, uint64_t valor) __attribute__((noreturn));
static inline void i8_falla(const char *quien, const char *paso, uint64_t valor)
{
    kal42_puts("I8 FALLA ");
    kal42_puts(quien);
    kal42_puts(" ");
    kal42_puts(paso);
    kal42_puts(" ");
    kal42_put_hex(valor);
    kal42_puts("\n");
    kal42_halt();
}

static inline uint64_t i8_reloj(const char *quien)
{
    os_instant_t t = os_instant(0);
    uint32_t st = clock_now(&t);

    if (st != OS_OK)
        i8_falla(quien, "clock_now", st);
    return os_instant_v(t);
}

/* Keeps a gap of largo_ns from edad_ns if it is over I8_UMBRAL_NS. */
static inline void i8_anotar(struct i8_huecos *hs, uint64_t edad_ns, uint64_t largo_ns)
{
    if (largo_ns <= I8_UMBRAL_NS)
        return;
    if (largo_ns > hs->max_ns)
        hs->max_ns = largo_ns;
    if (hs->n < I8_MAX_HUECOS) {
        hs->h[hs->n].edad_ns = edad_ns;
        hs->h[hs->n].largo_ns = largo_ns;
        hs->n++;
    } else {
        hs->perdidos++;
    }
}

/* «I8 <quien> hueco edad_ms=<a> largo_us=<l>» for every gap kept. */
static inline void i8_imprimir_huecos(const char *quien, const struct i8_huecos *hs)
{
    uint32_t i;

    for (i = 0; i < hs->n; i++) {
        kal42_puts("I8 ");
        kal42_puts(quien);
        kal42_puts(" hueco edad_ms=");
        kal42_put_dec(hs->h[i].edad_ns / I8_MS);
        kal42_puts(" largo_us=");
        kal42_put_dec(hs->h[i].largo_ns / 1000u);
        kal42_puts("\n");
    }
}

/* The last line of the test: «I8 FIN <mode> edad_ms=<a>». */
static inline void i8_fin(const char *quien) __attribute__((noreturn));
static inline void i8_fin(const char *quien)
{
    uint64_t t = i8_reloj(quien);

    kal42_puts("I8 FIN " I8_MODO " edad_ms=");
    kal42_put_dec(t / I8_MS);
    kal42_puts("\n");
    gen_proc_exit(0);
    kal42_halt();
}
