/*
 * TIEMPO.EXE (Spec S0, group F; Spec ST, R0 and E1-R0; D-191, D-215). Dual.
 * Observes the millisecond counter around DosSleep: QSV_MS_COUNT (index 14)
 * before and after DosSleep(0), DosSleep(n) for n from 1 to 40 and
 * DosSleep(100), and their difference; the step of QSV_MS_COUNT between 321
 * readings separated by DosSleep(1): the first 20 steps, the sum of the 320,
 * their mean (in hundredths of ms) and their median; and QSV_TIMER_INTERVAL
 * (index 22). Every sleep case starts with «pedido», the requested
 * milliseconds (rule «minimo» of reglas.txt).
 *
 * With TIEMPO_S6B it is TIEMPOS.EXE, the guest of test-s6b (Spec ST, R5): only
 * DosSleep(0), DosSleep(50) and QSV_TIMER_INTERVAL, for the startup list of the
 * image s6b (no arguments, D-169), like SYSINFQ; S0.CMD does not run it.
 */

#include "s0.h"

#define QSV_MS_COUNT 14u
#define QSV_TIMER_INTERVAL 22u
/* Steps of QSV_MS_COUNT (case «paso»), and how many of them are written one
 * by one. */
#define MUESTRAS 320u
#define ESCRITOS 20u
/* DosSleep(n) for n from 1 to SLEEP_MAX (Spec ST, E1). */
#define SLEEP_MAX 40u

static ULONG leer(ULONG indice)
{
    ULONG v[1];

    v[0] = 0;
    DosQuerySysInfo(indice, indice, v, sizeof v);
    return v[0];
}

static void dormir(const char *caso, ULONG msec)
{
    ULONG antes, despues;
    APIRET rc;

    antes = leer(QSV_MS_COUNT);
    rc = DosSleep(msec);
    despues = leer(QSV_MS_COUNT);
    s0_dec(caso, "pedido", msec);
    s0_dec(caso, "apiret", rc);
    s0_dec(caso, "antes", antes);
    s0_dec(caso, "despues", despues);
    s0_dec(caso, "dif", despues - antes);
}

#ifndef TIEMPO_S6B
/* DosSleep(n) for n from 1 to SLEEP_MAX, cases «sleep1» to «sleep40». */
static void dormir_n(void)
{
    char caso[8];
    ULONG n;

    caso[0] = 's';
    caso[1] = 'l';
    caso[2] = 'e';
    caso[3] = 'e';
    caso[4] = 'p';
    for (n = 1; n <= SLEEP_MAX; n++) {
        if (n < 10) {
            caso[5] = (char)('0' + n);
            caso[6] = 0;
        } else {
            caso[5] = (char)('0' + n / 10);
            caso[6] = (char)('0' + n % 10);
            caso[7] = 0;
        }
        dormir(caso, n);
    }
}

/* Step of QSV_MS_COUNT: MUESTRAS + 1 readings separated by DosSleep(1), the
 * first ESCRITOS steps («p01» to «p20»), the sum of all of them («suma»),
 * their mean in hundredths of ms («media_c», truncated) and their median.
 * The first version polled the counter in a busy wait, which on ArcaOS ran
 * out of its 20 000 000 readings with 8 changes (README). */
static void paso(void)
{
    static ULONG p[MUESTRAS];
    ULONG antes, ahora, suma, i, j, x;
    char campo[4];

    antes = leer(QSV_MS_COUNT);
    suma = 0;
    for (i = 0; i < MUESTRAS; i++) {
        DosSleep(1);
        ahora = leer(QSV_MS_COUNT);
        p[i] = ahora - antes;
        suma += p[i];
        antes = ahora;
    }
    campo[0] = 'p';
    campo[3] = 0;
    for (i = 0; i < ESCRITOS; i++) {
        campo[1] = (char)('0' + (i + 1) / 10);
        campo[2] = (char)('0' + (i + 1) % 10);
        s0_dec("paso", campo, p[i]);
    }
    s0_dec("paso", "suma", suma);
    s0_dec("paso", "media_c", suma * 100u / MUESTRAS);
    for (i = 1; i < MUESTRAS; i++) {
        for (j = i; j > 0 && p[j - 1] > p[j]; j--) {
            x = p[j];
            p[j] = p[j - 1];
            p[j - 1] = x;
        }
    }
    s0_dec("paso", "mediana", (p[MUESTRAS / 2 - 1] + p[MUESTRAS / 2]) / 2);
}
#endif

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG v[1];
    APIRET rc;

    (void)e;
    s0_ini("TIEMPO");
    dormir("sleep0", 0);
#ifdef TIEMPO_S6B
    dormir("sleep50", 50);
#else
    dormir_n();
    dormir("sleep100", 100);
    paso();
#endif
    v[0] = 0xEEEEEEEEu;
    rc = DosQuerySysInfo(QSV_TIMER_INTERVAL, QSV_TIMER_INTERVAL, v, sizeof v);
    s0_dec("intervalo", "apiret", rc);
    s0_dec("intervalo", "valor", v[0]);
    return 0;
}
