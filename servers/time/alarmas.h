/*
 * Alarm slots of the time server (Spec SM, R1; D-218). Neutral C without
 * seL4, tested on the host (test/time/). One slot per client server, by
 * server id: the instant at which time signals that server, or 0 if it has no
 * alarm. Arming replaces the alarm in force; 0 cancels it; an instant already
 * reached is not stored: the caller signals at once. An alarm that expires is
 * taken out of its slot before the signal, so each arming signals at most
 * once.
 */

#pragma once

#include <stdint.h>

#define ALARMAS_MAX 16u   /* server ids: 0 .. 15 (GEN_SLOT_NOTIFY_ALARM) */

struct alarmas {
    uint64_t vence[ALARMAS_MAX];   /* 0: no alarm */
};

void alarmas_init(struct alarmas *a);

/*
 * Arms the alarm of server at instant, at time ahora. Returns -1 if server
 * has no slot, 1 if the instant is already reached (the slot ends empty and
 * the caller signals now) and 0 otherwise (instant 0 cancels: the slot ends
 * empty).
 */
int alarmas_armar(struct alarmas *a, uint32_t server, uint64_t instant, uint64_t ahora);

/* 1 and the earliest instant in *vence, or 0 if no slot has an alarm. */
int alarmas_proxima(const struct alarmas *a, uint64_t *vence);

/*
 * Takes out the earliest alarm due at ahora (vence <= ahora; the lowest
 * server id among equals): 1 and its server in *server, or 0.
 */
int alarmas_sacar_vencida(struct alarmas *a, uint64_t ahora, uint32_t *server);
