/*
 * task service and loop of the root task (Spec S3, R5 to R7; D-56, D-58).
 */

#pragma once

#include <stdint.h>

/*
 * Prepares the fault notice to every server (the owner of a process, Spec S9)
 * and the boot notice to proc. 0 if all goes well.
 */
int servicio_init(void);

/* Tells proc that every server is ready, so that it launches the boot_task entries (Spec S9). */
void servicio_arranque_terminado(void);

/*
 * Serves task and faults on the root task endpoint. With esperar != 0, it
 * returns when the server with id esperar calls task.ready; with 0, it never
 * returns.
 */
void servir(uint32_t esperar);
