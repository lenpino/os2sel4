/*
 * Fake route cache for the host tests (amendment S8, R1; D-123). Implements
 * objclient_route and objclient_forget of gen_route.h: fo_objects is what
 * objects.query would answer and fo_cache what the client keeps. The real
 * cache is lib/objclient/ (R7).
 */

#ifndef FALSO_OBJCLIENT_H
#define FALSO_OBJCLIENT_H

#include "gen_route.h"

#define FO_MAX 32

struct fo_entrada {
    int valida;
    uint32_t server;
    os_handle_t h;
};

extern struct fo_entrada fo_objects[FO_MAX];
extern struct fo_entrada fo_cache[FO_MAX];
extern int fo_consultas;   /* objects.query calls made by objclient_route */
extern int fo_olvidos;     /* calls to objclient_forget */
extern uint32_t fo_ultimo_olvido;

void fo_reiniciar(void);

/* Installs the index in the objects table (and not in the cache). */
void fo_instalar(uint32_t index, uint32_t server, uint32_t gen);

#endif /* FALSO_OBJCLIENT_H */
