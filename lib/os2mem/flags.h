/*
 * Flags PAG_* de DosAllocMem y de los objetos de la fachada (Spec S5; D-80,
 * D-81; trasladado desde servers/memory/ por la Spec S8, D-131). C autónomo,
 * sin seL4: se prueba en el host. Valores: *Control Program API*, pp.
 * 163–164 (DosAllocMem), y Garfinkle para OBJ_ANY (docs/fuentes.md).
 */

#pragma once

#include <stdint.h>

#define PAG_READ 0x01u
#define PAG_WRITE 0x02u
#define PAG_EXECUTE 0x04u
#define PAG_GUARD 0x08u
#define PAG_COMMIT 0x10u
#define OBJ_TILE 0x40u    /* toda memoria es tiled: se acepta y no cambia nada */
#define OBJ_ANY 0x400u    /* memoria alta posterior al MVP: se acepta y se ignora (D-80) */

/* Efecto de unas flags válidas. */
struct flags_mem {
    int escritura;    /* el invitado puede escribir (PAG_WRITE) */
    int compromiso;   /* se crean frames al reservar */
};

/*
 * DosAllocMem: al menos uno de PAG_READ, PAG_WRITE o PAG_EXECUTE; PAG_GUARD
 * y todo bit desconocido se rechazan (D-81). Devuelve 0 o
 * ERROR_INVALID_PARAMETER.
 */
uint32_t flags_alloc(uint32_t flags, struct flags_mem *f);

/* Objetos de la fachada: las mismas reglas, con PAG_COMMIT implícito. */
uint32_t flags_map(uint32_t flags, struct flags_mem *f);
