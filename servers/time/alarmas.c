/*
 * Alarm slots of the time server (Spec SM, R1). See alarmas.h.
 */

#include "alarmas.h"

void alarmas_init(struct alarmas *a)
{
    uint32_t i;

    for (i = 0; i < ALARMAS_MAX; i++)
        a->vence[i] = 0;
}

int alarmas_armar(struct alarmas *a, uint32_t server, uint64_t instant, uint64_t ahora)
{
    if (server >= ALARMAS_MAX)
        return -1;
    a->vence[server] = 0;
    if (instant == 0)
        return 0;
    if (instant <= ahora)
        return 1;
    a->vence[server] = instant;
    return 0;
}

/* Index of the slot with the earliest alarm, or ALARMAS_MAX if there is none. */
static uint32_t primera(const struct alarmas *a)
{
    uint32_t i, mejor = ALARMAS_MAX;

    for (i = 0; i < ALARMAS_MAX; i++) {
        if (a->vence[i] != 0 && (mejor == ALARMAS_MAX || a->vence[i] < a->vence[mejor]))
            mejor = i;
    }
    return mejor;
}

int alarmas_proxima(const struct alarmas *a, uint64_t *vence)
{
    uint32_t i = primera(a);

    if (i == ALARMAS_MAX)
        return 0;
    *vence = a->vence[i];
    return 1;
}

int alarmas_sacar_vencida(struct alarmas *a, uint64_t ahora, uint32_t *server)
{
    uint32_t i = primera(a);

    if (i == ALARMAS_MAX || a->vence[i] > ahora)
        return 0;
    a->vence[i] = 0;
    *server = i;
    return 1;
}
