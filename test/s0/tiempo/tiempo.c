/*
 * TIEMPO.EXE (Spec S0, group F; Spec ST, R0; D-191). Dual.
 * Observes the millisecond counter around DosSleep: QSV_MS_COUNT (index 14)
 * before and after DosSleep(0), (1), (10) and (100), and their difference;
 * the step of QSV_MS_COUNT between 21 readings separated by DosSleep(1), and
 * its median; and QSV_TIMER_INTERVAL (index 22). Every sleep case starts with «pedido», the
 * requested milliseconds (rule «minimo» of reglas.txt).
 *
 * With TIEMPO_S6B it is TIEMPOS.EXE, the guest of test-s6b (Spec ST, R5): only
 * DosSleep(0), DosSleep(50) and QSV_TIMER_INTERVAL, for the startup list of the
 * image s6b (no arguments, D-169), like SYSINFQ; S0.CMD does not run it.
 */

#include "s0.h"

#define QSV_MS_COUNT 14u
#define QSV_TIMER_INTERVAL 22u
/* Samples of the step of QSV_MS_COUNT (case «paso»). */
#define MUESTRAS 20u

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
/* Step of QSV_MS_COUNT: MUESTRAS + 1 readings separated by DosSleep(1), every
 * step («p01» to «p20») and their median. The first version polled the
 * counter in a busy wait, which on ArcaOS ran out of readings: the counter
 * barely moves while the thread spins (README). */
static void paso(void)
{
    ULONG v[MUESTRAS + 1], p[MUESTRAS], i, j, x;
    char campo[4];

    v[0] = leer(QSV_MS_COUNT);
    for (i = 1; i <= MUESTRAS; i++) {
        DosSleep(1);
        v[i] = leer(QSV_MS_COUNT);
        p[i - 1] = v[i] - v[i - 1];
    }
    campo[0] = 'p';
    campo[3] = 0;
    for (i = 0; i < MUESTRAS; i++) {
        campo[1] = (char)('0' + (i + 1) / 10);
        campo[2] = (char)('0' + (i + 1) % 10);
        s0_dec("paso", campo, p[i]);
    }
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
    dormir("sleep1", 1);
    dormir("sleep10", 10);
    dormir("sleep100", 100);
    paso();
#endif
    v[0] = 0xEEEEEEEEu;
    rc = DosQuerySysInfo(QSV_TIMER_INTERVAL, QSV_TIMER_INTERVAL, v, sizeof v);
    s0_dec("intervalo", "apiret", rc);
    s0_dec("intervalo", "valor", v[0]);
    return 0;
}
