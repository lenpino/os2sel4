/*
 * Tareas e hilos de la root task (Spec S3, R4 a R7; D-11, D-12, D-25, D-53 a
 * D-58): creación desde un ELF del CPIO, hilos, suspensión y destrucción.
 */

#pragma once

#include <sel4/sel4.h>
#include <stddef.h>
#include <stdint.h>

#include "gen_boot_table.h"
#include "gen_cspace.h"

struct hilo {
    int creado;
    seL4_CPtr tcb;       /* ranura de la root task */
};

struct tarea {
    int viva;
    uint32_t kind;       /* GEN_KIND_* */
    uint32_t pid;        /* 0 en servidores */
    const struct gen_boot_server *srv;  /* solo servidores */
    int duena_root;      /* procesos de arranque: la root task es la dueña */
    int quieta;          /* pasó por quiesce */
    int con_fallo;       /* ya se registró su primer fallo */
    seL4_CPtr ut, cnode, vspace, scratch, ept;
    unsigned cnode_bits;     /* radix del CNode (enmienda S5: por servidor) */
    unsigned ut_bits;        /* tamaño del Untyped propio */
    seL4_Word scratch_next;
    uint64_t entry;          /* punto de entrada del ELF */
    uint64_t thread_entry;   /* os2sel4_thread_entry, o 0 */
    uint64_t phoff;          /* tabla de programa, para AT_PHDR */
    uint32_t phnum;
    /* Campos de la página de arranque que fija quien crea la tarea. */
    uint64_t pool_first_slot, pool_count, pool_bytes, bootfs_size;
    const uint8_t *elf;
    uint64_t elf_len;
    const char *nombre;
    uint32_t nombre_len;
    struct hilo hilos[GEN_MAX_THREADS];
};

/* Recursos de cada servidor creados en el arranque (D-53). */
struct servidor {
    struct tarea t;
    seL4_CPtr ep;        /* endpoint original, sin badge */
    seL4_CPtr ntfn;      /* notificación original */
};

extern struct servidor servidores[GEN_BOOT_NSERVERS];
extern seL4_CPtr root_ep;
extern const uint8_t *cpio_base;
extern uint64_t cpio_len;

/* Valores de retorno: estados neutros de task (D-128). */

/* Prepara la ventana de la root task para escribir en frames. */
int tareas_init(void);

/* Proceso con pid (1 .. GEN_MAX_TASKS - 1) o NULL. */
struct tarea *tarea_de_pid(uint32_t pid);

/* PID libre siguiente en orden circular, o 0. */
uint32_t pid_alloc(void);

/*
 * Crea la tarea t (kind, pid, srv ya fijados) con el ELF image del CPIO:
 * Untyped propio, CNode, VSpace, página de arranque y segmentos. Sin hilos.
 * Un servidor usa el radix de CNode y el Untyped de su entrada en la tabla de
 * arranque (enmienda S5); un proceso, GEN_CNODE_BITS y GEN_TASK_UNTYPED_BITS.
 */
enum os_status tarea_crear(struct tarea *t, const char *image, uint32_t image_len);

/*
 * Crea un proceso (kind GEN_KIND_OS2 o GEN_KIND_NATIVE) con un PID nuevo y lo
 * deja en *pid. Copia su VSpace (y su EPT, si es OS/2) al CSpace del servidor
 * de memoria (D-56). duena_root: la root task es la dueña (procesos de
 * arranque).
 */
enum os_status proceso_crear(uint32_t kind, int duena_root, const char *image, uint32_t image_len, uint32_t *pid);

/* Mapea en la tarea, en solo lectura, una copia del frame de la root task. */
enum os_status tarea_mapear_copia(struct tarea *t, seL4_CPtr frame, uint64_t vaddr);

/* Crea el hilo tid con prioridad prio (sin arrancarlo). */
enum os_status hilo_crear(struct tarea *t, uint32_t tid, uint32_t prio);

/* Reanuda el TCB del hilo tid. */
enum os_status hilo_arrancar(struct tarea *t, uint32_t tid);

/* Suspende todos los TCB de la tarea. */
void tarea_suspender(struct tarea *t);

/* Suspende y cancela los envíos pendientes con los badges de la tarea. */
void tarea_quiesce(struct tarea *t);

/* Revoca el Untyped propio, libera la tarea e incrementa su generación (exige quiesce). */
void tarea_destruir(struct tarea *t);

/*
 * Generación del índice de PID (D-132): crece cada vez que se destruye la
 * tarea de ese índice. procid = os_procid_make(pid, generación).
 */
uint32_t tarea_generacion(uint32_t pid);

/* Número de procesos vivos. */
uint32_t tareas_vivas(void);

/* Servidor dueño de la personalidad, del pool y del bootfs (o NULL). */
struct servidor *servidor_personalidad(void);
struct servidor *servidor_pool(void);
struct servidor *servidor_por_id(uint32_t id);

/*
 * Copia el VSpace de la personalidad en la ranura 6 del servidor de memoria
 * (enmienda S5, D-82) si ambos ya existen. Devuelve seL4_NoError si no hay
 * nada que copiar.
 */
seL4_Error copiar_vspace_personalidad(void);
