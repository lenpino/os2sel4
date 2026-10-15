/*
 * Caché de rutas falsa para las pruebas en el host (enmienda S8, R1; D-123).
 * Implementa objclient_route y objclient_forget de gen_route.h: fo_objects
 * es lo que respondería objects.query y fo_cache lo que guarda el cliente.
 * La caché real es lib/objclient/ (R7).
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
extern int fo_consultas;   /* objects.query hechas por objclient_route */
extern int fo_olvidos;     /* llamadas a objclient_forget */
extern uint32_t fo_ultimo_olvido;

void fo_reiniciar(void);

/* Instala el índice en la tabla de objects (y no en la caché). */
void fo_instalar(uint32_t index, uint32_t server, uint32_t gen);

#endif /* FALSO_OBJCLIENT_H */
