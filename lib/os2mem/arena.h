/*
 * Arenas of the guest linear space (Spec S5, "Espacio lineal del invitado";
 * D-16, D-80; moved from servers/memory/ by Spec S8, D-131). Policy of the
 * OS/2 facade: it keeps the OS/2 reservation table of a process. Standalone
 * C, without seL4: tested in the host.
 *
 * Every PID has a reservation table sorted by base, with a fixed limit. The
 * private arena grows from ARENA_BASE upwards and the shared one from
 * ARENA_TOPE downwards: each takes the first hole that fits in its direction,
 * and when no hole is left (the arenas meet) the reservation fails with
 * ERROR_NOT_ENOUGH_MEMORY. Reservations are multiples of 64 KB aligned to
 * 64 KB (tiled region, D-03); commit is per page.
 */

#pragma once

#include <stdint.h>

#define ARENA_BASE 0x00010000u     /* 0x0–0xFFFF unmapped (D-16) */
#define ARENA_TOPE 0x20000000u     /* end of the tiled region (D-16, D-80) */
#define ARENA_GRANO 0x00010000u    /* 64 KB */
#define ARENA_PAGINA 0x00001000u
#define ARENA_MAX_RESERVAS 128

enum arena_lado {
    ARENA_PRIVADA = 0,     /* from the bottom */
    ARENA_COMPARTIDA = 1,  /* from the top */
};

enum arena_origen {
    ARENA_ORIGEN_ALLOC = 1,  /* DosAllocMem (os2mem.alloc) */
    ARENA_ORIGEN_MAP = 2,    /* objects reserved by the facade (loader, stack, TIB) */
};

struct arena_reserva {
    uint32_t base;
    uint32_t size;       /* multiple of ARENA_GRANO */
    uint32_t committed;  /* bytes committed from base, multiple of ARENA_PAGINA */
    uint32_t flags;      /* flags of the request, already validated (flags.h) */
    uint32_t origen;     /* enum arena_origen */
};

struct arena {
    uint32_t n;
    struct arena_reserva r[ARENA_MAX_RESERVAS];  /* sorted by base */
};

/* Rounding up. They return 0 if the result does not fit in 32 bits. */
uint32_t arena_redondear_grano(uint32_t size);
uint32_t arena_redondear_pagina(uint32_t size);

void arena_init(struct arena *a);

/*
 * Reserves size (rounded to 64 KB) in the first hole of the requested side.
 * committed is rounded to a page and may not exceed the reservation. Leaves
 * the base in *base. Returns 0, ERROR_INVALID_PARAMETER (size = 0 or
 * committed larger than size) or ERROR_NOT_ENOUGH_MEMORY (no hole or table full).
 */
uint32_t arena_reservar(struct arena *a, enum arena_lado lado, uint32_t size, uint32_t committed, uint32_t flags,
                        uint32_t origen, uint32_t *base);

/*
 * Reserves [base, base + size rounded to 64 KB) at a given address. Returns
 * 0, ERROR_INVALID_PARAMETER (base not aligned to 64 KB, size = 0, outside
 * [ARENA_BASE, ARENA_TOPE), overlapping another reservation or committed
 * larger than size) or ERROR_NOT_ENOUGH_MEMORY (table full).
 */
uint32_t arena_reservar_en(struct arena *a, uint32_t base, uint32_t size, uint32_t committed, uint32_t flags,
                           uint32_t origen);

/* Index of the reservation with exactly that base, or -1. */
int arena_buscar(const struct arena *a, uint32_t base);

/*
 * Index of the reservation whose committed range contains [addr, addr +
 * size), or -1. size = 0 is never contained.
 */
int arena_comprometido(const struct arena *a, uint32_t addr, uint32_t size);

/* Removes reservation i. */
void arena_quitar(struct arena *a, int i);
