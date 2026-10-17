/*
 * Referencias de un servidor dueño (Spec S8, R5; D-122, D-124, D-125).
 * objects las registra con objref.add y las retira con objref.drop y
 * objref.drop_all; el dueño valida con ellas cada operación de io sin IPC
 * adicional. C autónomo, sin seL4: se prueba en el host (test/objref/).
 *
 * Una referencia se identifica por (índice del PID, índice del handle): el
 * badge solo lleva el índice del PID (D-55, D-132). Para la generación del
 * proceso, la tabla guarda la vigente de cada índice (la del último add) y
 * una referencia de otra generación no vale.
 */

#pragma once

#include <stdint.h>

#include "os_tipos.h"

/* Derechos neutros (Spec S8, «Servicio objects»). */
#define OBJREF_READ 0x1u
#define OBJREF_WRITE 0x2u
#define OBJREF_SEEK 0x4u
#define OBJREF_QUERY 0x8u
#define OBJREF_DERECHOS (OBJREF_READ | OBJREF_WRITE | OBJREF_SEEK | OBJREF_QUERY)

struct objref_ent {
    int usada;
    os_procid_t proc;
    os_handle_t h;
    os_objid_t obj;
    uint32_t rights;
};

/* Tabla con almacenamiento de quien llama: max entradas y max_pids índices. */
struct objref_tabla {
    struct objref_ent *e;
    uint32_t max, n;
    uint32_t *vigente;       /* generación vigente por índice de PID */
    uint32_t max_pids;
};

void objref_init(struct objref_tabla *t, struct objref_ent *e, uint32_t max, uint32_t *vigente, uint32_t max_pids);

/*
 * objref.add: registra la referencia. Una de (índice del PID, índice del
 * handle) que ya existe se reemplaza. Devuelve OS_OK, OS_ACCESS_DENIED
 * (derechos reservados), OS_QUOTA_EXCEEDED (tabla llena) u
 * OS_INVALID_ARGUMENT (índice del PID fuera de rango).
 */
enum os_status objref_alta(struct objref_tabla *t, os_procid_t proc, os_handle_t h, os_objid_t obj, uint32_t rights);

/* objref.drop: retira la referencia con ese procid y ese handle, si existe. */
void objref_baja(struct objref_tabla *t, os_procid_t proc, os_handle_t h);

/* objref.drop_all: retira las del proceso; devuelve cuántas. */
uint32_t objref_baja_total(struct objref_tabla *t, os_procid_t proc);

/*
 * Valida una operación de io del proceso del badge (índice pid) sobre h:
 * referencia de ese índice de PID y de handle, de la generación vigente del
 * proceso y de la generación de h; si no, OS_INVALID_HANDLE. Si falta alguno
 * de los derechos de derecho, OS_ACCESS_DENIED (derecho 0: solo existencia).
 * Deja el objeto en *obj.
 */
enum os_status objref_validar(const struct objref_tabla *t, uint32_t pid, os_handle_t h, uint32_t derecho,
                              os_objid_t *obj);
