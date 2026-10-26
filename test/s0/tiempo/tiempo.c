/*
 * TIEMPO.EXE (Spec S0, group F; Spec ST, R0; D-191). Dual.
 * Observes the millisecond counter around DosSleep: QSV_MS_COUNT (index 14)
 * before and after DosSleep(0), (1), (10) and (100), and their difference;
 * the smallest step of QSV_MS_COUNT seen while polling it for 200 ms; and
 * QSV_TIMER_INTERVAL (index 22). Every sleep case starts with «pedido», the
 * requested milliseconds (rule «minimo» of reglas.txt).
 *
 * With TIEMPO_S6B it is TIEMPOS.EXE, the guest of test-s6b (Spec ST, R5): only
 * DosSleep(0), DosSleep(50) and QSV_TIMER_INTERVAL, for the startup list of the
 * image s6b (no arguments, D-169), like SYSINFQ; S0.CMD does not run it.
 */

#include "s0.h"

#define QSV_MS_COUNT 14u
#define QSV_TIMER_INTERVAL 22u
/* Bound of the busy wait, so that a counter that never moves cannot hang
 * the probe. */
#define MAX_LECTURAS 20000000u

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
/* Polls QSV_MS_COUNT until 200 ms have passed and keeps the smallest
 * non-zero step between two consecutive different readings. */
static void paso(void)
{
    ULONG inicio, previo, v, menor = 0xFFFFFFFFu, cambios = 0, n;

    inicio = previo = leer(QSV_MS_COUNT);
    for (n = 0; n < MAX_LECTURAS; n++) {
        v = leer(QSV_MS_COUNT);
        if (v != previo) {
            if (v - previo < menor)
                menor = v - previo;
            previo = v;
            cambios++;
        }
        if (v - inicio >= 200u)
            break;
    }
    s0_dec("paso", "menor", cambios != 0 ? menor : 0);
    s0_dec("paso", "cambios", cambios);
    s0_dec("paso", "agotado", n >= MAX_LECTURAS);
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
