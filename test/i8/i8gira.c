/*
 * i8gira (bounded diagnosis of I-8, step 2; test/i8/README.md): with a
 * priority lower than i8espera, it reads lib/clock without pause and never
 * calls time. It keeps every gap over 20 ms between two readings (the age of
 * the first and the length), up to 32, and how many did not fit. It runs 2 s
 * longer than i8espera, so that it prints after it, and prints the last line
 * of the test. In the mode «reposo» it ends at once, before it reads the
 * clock: the processor is then idle while i8espera waits.
 */

#include "i8.h"

#define MARGEN_NS (2000ull * I8_MS)   /* prints after i8espera */

#ifndef I8_REPOSO
static struct i8_huecos huecos;
#endif

int main(void)
{
#ifdef I8_REPOSO
    gen_proc_exit(0);
    kal42_halt();
#else
    uint64_t inicio = i8_reloj("gira"), antes = inicio, t, lecturas = 0;

    do {
        t = i8_reloj("gira");
        lecturas++;
        i8_anotar(&huecos, antes, t - antes);
        antes = t;
    } while (t - inicio < I8_DURACION_NS + MARGEN_NS);
    kal42_puts("I8 gira fin lecturas=");
    kal42_put_dec(lecturas);
    kal42_puts(" max_us=");
    kal42_put_dec(huecos.max_ns / 1000u);
    kal42_puts(" huecos=");
    kal42_put_dec(huecos.n);
    kal42_puts(" perdidos=");
    kal42_put_dec(huecos.perdidos);
    kal42_puts("\n");
    i8_imprimir_huecos("gira", &huecos);
    i8_fin("gira");
#endif
}
