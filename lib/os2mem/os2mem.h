/*
 * DosAllocMem y DosFreeMem en la fachada OS/2 (Spec S8, R4; D-80, D-81,
 * D-131). Calcula la dirección en las arenas (arena.h), valida PAG_*
 * (flags.h) y lleva la tabla de reservas OS/2 del proceso; la memoria la
 * reserva y la compromete el servidor de memoria por vmctl, con operaciones
 * que aporta quien llama. Los nombres llevan «dos» para no chocar con
 * os2mem_alloc y os2mem_free, que la fachada implementa para el demultiplexor
 * generado. C autónomo, sin seL4: se prueba en el host. Lo
 * usan la personalidad de prueba de S5, la de S4 y, en S6b, el servidor OS/2.
 */

#pragma once

#include <stdint.h>

#include "arena.h"
#include "os_tipos.h"

/* Derechos neutros de vmctl (Spec S8, «Memoria»). */
#define OS2MEM_PROT_R 0x1u
#define OS2MEM_PROT_W 0x2u
#define OS2MEM_PROT_X 0x4u

/*
 * Valor de retorno que no es un APIRET: vmctl respondió un estado que la
 * fachada no traduce. Como no es uno de los errors declarados de os2mem, el
 * despacho del monitor lo trata como error interno (D-128).
 */
#define OS2MEM_INTERNO 0xFFFFFFFFu

/* Operaciones de vmctl sobre el espacio del proceso OS/2. */
struct os2mem_vm {
    void *ctx;
    /* vmctl.reserve con EXACT, alineación de 64 KB y sin compromiso. */
    enum os_status (*reserve)(void *ctx, uint64_t addr, uint64_t size, uint32_t prot);
    enum os_status (*commit)(void *ctx, uint64_t addr, uint64_t size, uint32_t prot);
    enum os_status (*release)(void *ctx, uint64_t addr);
};

/*
 * DosAllocMem(size, flags): primer hueco de la arena privada; con
 * PAG_COMMIT compromete size redondeado a 4 KB. Devuelve un APIRET (0, 8 u
 * 87) u OS2MEM_INTERNO; si falla, no deja nada reservado.
 */
uint32_t os2mem_dos_alloc(struct arena *a, const struct os2mem_vm *vm, uint32_t size, uint32_t flags, uint32_t *addr);

/* DosFreeMem(addr): solo la base de una reserva de os2mem_dos_alloc. 0, 487 u OS2MEM_INTERNO. */
uint32_t os2mem_dos_free(struct arena *a, const struct os2mem_vm *vm, uint32_t addr);

/*
 * Objeto de la fachada en una dirección dada (imagen, pila, TIB): reserva
 * [addr, addr + size redondeado a 64 KB) y compromete size redondeado a 4 KB
 * con los derechos de flags (PAG_COMMIT implícito). DosFreeMem no lo libera.
 * Devuelve 0, 8, 87 u OS2MEM_INTERNO.
 */
uint32_t os2mem_objeto(struct arena *a, const struct os2mem_vm *vm, uint32_t addr, uint32_t size, uint32_t flags);

/* Derechos neutros de unas flags ya validadas: R y X siempre (D-81) y W con PAG_WRITE. */
uint32_t os2mem_prot(uint32_t flags);
