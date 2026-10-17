/*
 * Tablas de handles por proceso del servidor objects (Spec S8, R6; D-111,
 * D-113, D-122, D-124). Handle = índice (bits 0-31) y generación (bits
 * 32-63); la generación de una entrada crece al liberarla, de modo que un
 * handle viejo no vale aunque se reutilice el índice. C autónomo, sin seL4:
 * se prueba en el host (test/objects/). El almacenamiento lo aporta quien
 * llama.
 *
 * Una entrada pasa por tres estados: libre, reservada (mientras objects
 * espera la respuesta de objref.add del dueño) y ocupada (publicada). Solo
 * una ocupada es visible para query y close (D-119: se publica después de que
 * el dueño acepta).
 */

#pragma once

#include <stdint.h>

#include "os_tipos.h"

#define TABLA_MENOR_LIBRE 0xFFFFFFFFu   /* install: el menor índice libre */

enum tabla_estado {
    TABLA_LIBRE = 0,
    TABLA_RESERVADA,
    TABLA_OCUPADA,
};

struct tabla_ent {
    uint32_t gen;
    uint32_t estado;        /* enum tabla_estado */
    uint32_t owner;         /* id del servidor dueño */
    uint32_t rights;
    os_objid_t obj;
};

struct tabla_proc {
    int viva;
    os_procid_t proc;
    uint32_t n;             /* entradas reservadas u ocupadas */
    struct tabla_ent *e;    /* max_handles entradas */
};

struct tabla {
    uint32_t max_procs, max_handles;
    struct tabla_proc *p;   /* max_procs */
    struct tabla_ent *ents; /* max_procs × max_handles */
    uint32_t usados;        /* entradas ocupadas en total */
    uint32_t procs;         /* tablas vivas */
};

void tabla_init(struct tabla *t, struct tabla_proc *p, struct tabla_ent *ents, uint32_t max_procs,
                uint32_t max_handles);

/*
 * install, primera parte: reserva el índice (exacto, o el menor libre con
 * TABLA_MENOR_LIBRE) en la tabla de proc, que se crea si no existe. Deja el
 * handle en *h. Devuelve OS_OK, OS_INVALID_ARGUMENT (índice del PID o del
 * handle fuera de rango), OS_ALREADY_EXISTS (índice exacto ocupado),
 * OS_QUOTA_EXCEEDED (tabla llena) u OS_NOT_FOUND (hay una tabla de otra
 * generación de ese índice de PID).
 */
enum os_status tabla_reservar(struct tabla *t, os_procid_t proc, uint32_t index, os_handle_t *h);

/* install, segunda parte: el dueño aceptó; la entrada reservada se publica. */
void tabla_publicar(struct tabla *t, os_procid_t proc, os_handle_t h, uint32_t owner, os_objid_t obj,
                    uint32_t rights);

/* install, segunda parte: el dueño rechazó; la entrada reservada vuelve a libre. */
void tabla_cancelar(struct tabla *t, os_procid_t proc, os_handle_t h);

/*
 * query: entrada ocupada del índice en la tabla del índice de PID pid (badge).
 * Devuelve OS_OK con *e, OS_NOT_FOUND (sin tabla), OS_INVALID_ARGUMENT (índice
 * fuera de rango) u OS_INVALID_HANDLE (entrada no ocupada).
 */
enum os_status tabla_consultar(const struct tabla *t, uint32_t pid, uint32_t index, const struct tabla_ent **e,
                               os_handle_t *h);

/*
 * close, primera parte: entrada ocupada de h (índice y generación) en la
 * tabla de pid. Devuelve OS_OK con *e, OS_NOT_FOUND (sin tabla) u
 * OS_INVALID_HANDLE (índice fuera de rango, entrada no ocupada u otra
 * generación).
 */
enum os_status tabla_validar(const struct tabla *t, uint32_t pid, os_handle_t h, const struct tabla_ent **e);

/* close, segunda parte: libera la entrada de h; su generación crece. */
void tabla_liberar(struct tabla *t, uint32_t pid, os_handle_t h);

/* Tabla viva de proc (mismo índice y generación), o NULL. */
struct tabla_proc *tabla_de(struct tabla *t, os_procid_t proc);

/*
 * proc_exit: dueños distintos con entradas ocupadas en la tabla tp, en
 * owners (hasta max); devuelve cuántos.
 */
uint32_t tabla_duenos(const struct tabla_proc *tp, uint32_t max_handles, uint32_t *owners, uint32_t max);

/* proc_exit, final: borra la tabla de proc. Las generaciones se conservan. */
void tabla_borrar(struct tabla *t, struct tabla_proc *tp);
