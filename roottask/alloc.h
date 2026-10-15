/*
 * Asignador de la root task (Spec S3, R4; D-12, D-54): Untyped propio,
 * pool de memoria, Untyped por tarea reutilizable y ranuras de su CSpace.
 */

#pragma once

#include <sel4/sel4.h>
#include <stdint.h>

/* Profundidad de una CPtr de la root task (CNode de un nivel). */
#define ROOT_DEPTH seL4_WordBits

/*
 * Inicializa el asignador con el bootinfo. Antes de asignar nada aparta el
 * pool: de mayor a menor tamaño (a igual tamaño, en orden del bootinfo) toma
 * cada Untyped no de dispositivo que no haga superar percent % de los bytes
 * no de dispositivo. percent = 0: sin pool.
 */
void alloc_init(seL4_BootInfo *bi, uint32_t percent);

/* Pool apartado: caps en orden, cantidad, bytes y objetivo. */
unsigned alloc_pool_count(void);
seL4_CPtr alloc_pool_cap(unsigned i);
uint64_t alloc_pool_bytes(void);
uint64_t alloc_pool_target(void);

/* Ranuras libres del CSpace de la root task. 0 si no quedan. */
seL4_CPtr slot_alloc(void);
void slot_free(seL4_CPtr slot);

/*
 * Crea un objeto en el Untyped de la root task y deja la cap en dest. bits es
 * el tamaño del objeto (log2 de bytes); size_bits, el argumento de Retype.
 * Devuelve seL4_NoError o el error de seL4.
 */
seL4_Error ut_retype(seL4_Word type, seL4_Word size_bits, unsigned bits, seL4_CPtr dest);

/* Bytes libres en el Untyped de la root task (task.stats). */
uint64_t ut_free_bytes(void);

/*
 * Untyped propio de una tarea, de 2^bits bytes. Con bits =
 * GEN_TASK_UNTYPED_BITS reutiliza uno liberado o crea otro; con otro tamaño
 * (servidores, enmienda S5) siempre crea uno. Devuelve la ranura o 0 si no
 * hay memoria.
 */
seL4_CPtr task_ut_get(unsigned bits);
/* Devuelve un Untyped de tarea ya revocado; solo se reutilizan los de GEN_TASK_UNTYPED_BITS. */
void task_ut_put(seL4_CPtr ut, unsigned bits);
