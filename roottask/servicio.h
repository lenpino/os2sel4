/*
 * Servicio task y bucle de la root task (Spec S3, R5 a R7; D-56, D-58).
 */

#pragma once

#include <stdint.h>

/* Prepara el aviso de fallos a la personalidad. 0 si todo va bien. */
int servicio_init(void);

/*
 * Atiende task y fallos en el endpoint de la root task. Con esperar != 0,
 * vuelve cuando el servidor de id esperar llama a task.ready; con 0, no
 * vuelve.
 */
void servir(uint32_t esperar);
