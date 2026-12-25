/*
 * i8espera (bounded diagnosis of I-8, step 2; test/i8/README.md): for 120 s
 * of clock it repeats time.wait_for(10 ms) and measures with lib/clock how
 * late each one ends. It keeps every wait over 20 ms late (its age at the
 * start and how late it ended), up to 32, and how many did not fit. It prints
 * the line of the start, and at the end its results; in the mode «reposo» it
 * prints the last line of the test too.
 */

#include "gen_time_client.h"
#include "i8.h"

#define ESPERA_NS (10ull * I8_MS)

static struct i8_huecos huecos;

int main(void)
{
    uint64_t inicio = i8_reloj("espera"), t0, t1, fin, tarde, suma = 0, n = 0, tempranas = 0;
    uint32_t st;

    kal42_puts("I8 inicio modo=" I8_MODO " edad_ms=");
    kal42_put_dec(inicio / I8_MS);
    kal42_puts("\n");
    for (t0 = inicio; t0 - inicio < I8_DURACION_NS; t0 = i8_reloj("espera")) {
        st = gen_time_wait_for(os_duration(ESPERA_NS));
        if (st != OS_OK)
            i8_falla("espera", "time.wait_for", st);
        t1 = i8_reloj("espera");
        fin = t0 + ESPERA_NS;
        if (t1 < fin) {
            tempranas++;
            continue;
        }
        tarde = t1 - fin;
        suma += tarde;
        n++;
        i8_anotar(&huecos, t0, tarde);
    }
    kal42_puts("I8 espera fin esperas=");
    kal42_put_dec(n);
    kal42_puts(" tempranas=");
    kal42_put_dec(tempranas);
    kal42_puts(" media_us=");
    kal42_put_dec(n ? suma / n / 1000u : 0);
    kal42_puts(" max_us=");
    kal42_put_dec(huecos.max_ns / 1000u);
    kal42_puts(" huecos=");
    kal42_put_dec(huecos.n);
    kal42_puts(" perdidos=");
    kal42_put_dec(huecos.perdidos);
    kal42_puts("\n");
    i8_imprimir_huecos("espera", &huecos);
#ifdef I8_REPOSO
    i8_fin("espera");
#else
    gen_proc_exit(0);
    kal42_halt();
#endif
}
