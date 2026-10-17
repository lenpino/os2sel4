/*
 * Caché de rutas del cliente (Spec S8, R7; D-123): índice de handle →
 * (servidor dueño, handle completo), llenada con objects.query ante un fallo.
 * Es una pista, nunca autoridad: el dueño valida cada operación (D-122) y,
 * ante INVALID_HANDLE, gen_call_route (código generado) borra la entrada,
 * consulta de nuevo y reintenta una sola vez. Implementa objclient_route y
 * objclient_forget de gen_route.h. C autónomo, sin seL4: se prueba en el host
 * (test/objclient/). La usan el monitor y los procesos nativos.
 */

#pragma once

#include <stdint.h>

#include "os_tipos.h"

/* objects.query, que aporta quien llama (gen_objects_query en las tareas). */
typedef enum os_status (*objclient_query_fn)(uint32_t index, os_handle_t *h, uint32_t *owner, uint32_t *rights);

struct objclient_ent {
    int valida;
    uint32_t owner;
    os_handle_t h;
};

/*
 * Prepara la caché con n entradas de almacenamiento de quien llama (una por
 * índice, max_handles). La comparten los hilos del proceso, con un cerrojo
 * de giro; la consulta a objects se hace fuera del cerrojo.
 */
void objclient_init(struct objclient_ent *e, uint32_t n, objclient_query_fn query);

/*
 * Dueño e handle completo del índice, de la caché o de objects.query.
 * Devuelve OS_OK, OS_INVALID_HANDLE (índice fuera de la caché o que objects
 * no conoce: INVALID_HANDLE, INVALID_ARGUMENT o NOT_FOUND de query) o el
 * estado de query que impide enrutar (OS_INTERNAL).
 */
enum os_status objclient_route(uint32_t index, uint32_t *server, os_handle_t *h);

/* Borra la entrada del índice (tras close o ante INVALID_HANDLE). */
void objclient_forget(uint32_t index);

/* Consultas a objects hechas desde objclient_init (para las pruebas). */
uint32_t objclient_queries(void);
