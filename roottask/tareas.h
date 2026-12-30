/*
 * Tasks and threads of the root task (Spec S3, R4 to R7; D-11, D-12, D-25,
 * D-53 to D-58): creation from a CPIO ELF, threads, suspension and destruction.
 */

#pragma once

#include <sel4/sel4.h>
#include <stddef.h>
#include <stdint.h>

#include "gen_boot_table.h"
#include "gen_cspace.h"

struct hilo {
    int creado;
    int detenido;        /* stopped by task.stop_thread: create_thread reuses it (Spec S10, R9) */
    seL4_CPtr tcb;       /* root task slot */
    seL4_Word ipc;       /* slot of its IPC buffer frame in the scratch CNode */
};

struct tarea {
    int viva;
    uint32_t kind;       /* GEN_KIND_* */
    uint32_t pid;        /* 0 in servers */
    const struct gen_boot_server *srv;  /* servers only */
    uint32_t owner;      /* processes: id of the owner server, which gets the fault notices (D-58, D-197) */
    int quieta;          /* went through quiesce */
    int con_fallo;       /* its first fault was already logged */
    seL4_CPtr ut, cnode, vspace, scratch, guest_space;
    unsigned cnode_bits;     /* CNode radix (amendment S5: per server) */
    unsigned ut_bits;        /* size of the own Untyped */
    seL4_Word scratch_next;
    uint64_t entry;          /* ELF entry point */
    uint64_t thread_entry;   /* kal42_thread_entry, or 0 */
    uint64_t phoff;          /* program table, for AT_PHDR */
    uint32_t phnum;
    /* Boot page fields set by whoever creates the task. */
    uint64_t pool_first_slot, pool_count, pool_bytes, bootfs_size;
    const uint8_t *elf;
    uint64_t elf_len;
    const char *nombre;
    uint32_t nombre_len;
    struct hilo hilos[GEN_MAX_THREADS];
};

/* Resources of every server created at boot (D-53). */
struct servidor {
    struct tarea t;
    seL4_CPtr ep;        /* original endpoint, without badge */
    seL4_CPtr ntfn;      /* original notification */
};

extern struct servidor servidores[GEN_BOOT_NSERVERS];
extern seL4_CPtr root_ep;
extern const uint8_t *cpio_base;
extern uint64_t cpio_len;

/* Return values: neutral task statuses (D-128). */

/*
 * Prepares the root task window to write into frames and creates the clock
 * page (Spec ST). counter_mhz goes in the boot page of every task.
 */
int tareas_init(uint32_t counter_mhz);

/* Process with pid (1 .. GEN_MAX_TASKS - 1) or NULL. */
struct tarea *tarea_de_pid(uint32_t pid);

/* Next free PID in circular order, or 0. */
uint32_t pid_alloc(void);

/*
 * Creates task t (kind, pid, srv already set) with ELF image of the CPIO:
 * own Untyped, CNode, VSpace, boot page and segments. No threads. A server
 * uses the CNode radix and the Untyped of its entry in the boot table
 * (amendment S5); a process, GEN_CNODE_BITS and GEN_TASK_UNTYPED_BITS.
 */
enum os_status tarea_crear(struct tarea *t, const char *image, uint32_t image_len);

/*
 * Creates a process (kind GEN_KIND_OS2 or GEN_KIND_NATIVE) with a new PID and
 * leaves it in *pid. Copies its VSpace (and its EPT, if OS/2) to the CSpace
 * of the memory server (D-56). owner: id of the owner server (Spec S9).
 */
enum os_status proceso_crear(uint32_t kind, uint32_t owner, const char *image, uint32_t image_len, uint32_t *pid);

/* Maps in the task, read-only, a copy of the root task frame. */
enum os_status tarea_mapear_copia(struct tarea *t, seL4_CPtr frame, uint64_t vaddr);

/* Spec H8, R3: maps in the task, read-write and uncached, a frame of device
 * memory; the task keeps the cap. */
enum os_status tarea_mapear_dispositivo(struct tarea *t, seL4_CPtr frame, uint64_t vaddr);

/* Creates thread tid with priority prio (without starting it). */
enum os_status hilo_crear(struct tarea *t, uint32_t tid, uint32_t prio);
seL4_Error tarea_pilas_de_peticion(struct tarea *t);   /* request_stacks of the server (Spec SR, R1) */

/* Resumes the TCB of thread tid. */
enum os_status hilo_arrancar(struct tarea *t, uint32_t tid);

/*
 * Stops thread tid for good (Spec S10, R9; D-208): suspends its TCB, cancels
 * the pending sends with its badges and empties its notification. The slot
 * is kept stopped for hilo_crear to reuse.
 */
enum os_status hilo_detener(struct tarea *t, uint32_t tid);

/* Spec H10, H10d (D-348, 4): signals the notification of a live thread of t. */
enum os_status hilo_avisar(struct tarea *t, uint32_t tid);

/* Suspends all the TCBs of the task. */
void tarea_suspender(struct tarea *t);

/* Suspends and cancels the pending sends with the badges of the task. */
void tarea_quiesce(struct tarea *t);

/* Revokes the own Untyped, frees the task and increments its generation (requires quiesce). */
void tarea_destruir(struct tarea *t);

/*
 * Generation of the PID index (D-132): it grows every time the task of that
 * index is destroyed. procid = os_procid_make(pid, generation).
 */
uint32_t tarea_generacion(uint32_t pid);

/* Number of live processes. */
uint32_t tareas_vivas(void);

/* Server owning the personality, the pool and the bootfs (or NULL). */
struct servidor *servidor_personalidad(void);
struct servidor *servidor_pool(void);
struct servidor *servidor_por_id(uint32_t id);

/*
 * Objects of a task, for roottask/arch/ (Spec SP, R3). They return the error
 * of seL4; the neutral code converts it to a status.
 */

/* Creates an object in the task Untyped, in a new root task slot. */
seL4_Error tarea_obj(struct tarea *t, seL4_Word type, seL4_Word size_bits, seL4_CPtr *dest);

/* Moves the cap of slot s to the auxiliary CNode of the task (on failure it is deleted). */
seL4_Error tarea_guardar(struct tarea *t, seL4_CPtr s);

/* Deletes the cap of root task slot s and frees the slot (0: nothing). */
void tarea_soltar(seL4_CPtr s);

/*
 * Copies the VSpace of the personality into slot 6 of the memory server
 * (amendment S5, D-82) if both already exist. Returns seL4_NoError if there
 * is nothing to copy.
 */
seL4_Error copiar_vspace_personalidad(void);
/* Spec S11 (D-222): copies the VSpace of a server with window = true to the CNode of memory. */
seL4_Error copiar_vspace_ventana(const struct servidor *srv);
