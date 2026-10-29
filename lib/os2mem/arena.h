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
 *
 * Global limit (Spec S6b, R2; D-157): struct arena_global keeps the floor of
 * the addresses assigned in the shared arena to every process (DLL regions),
 * which only goes down. A process arena tied to it (arena_init_global) never
 * reserves above that floor: its table describes only what is private to the
 * process, and both sides search below the floor. A global assignment that
 * would reach the ceiling of the private arena of a live process fails.
 *
 * Thread-local memory (Spec S10, R6; D-193, D-206): the 64 KB block at
 * ARENA_TLM belongs to the global arena from its start, without commit, at
 * the same address in every process. DLL regions skip it (it does not move
 * them while they fit above it), and the arena of every process tied to the
 * global one holds it as a reservation of origin ARENA_ORIGEN_TLM, so that no
 * reservation of either side overlaps it. arena_techo does not count it.
 */

#pragma once

#include <stdint.h>

#define ARENA_BASE 0x00010000u     /* 0x0–0xFFFF unmapped (D-16) */
#define ARENA_TOPE 0x20000000u     /* end of the tiled region (D-16, D-80) */
#define ARENA_GRANO 0x00010000u    /* 64 KB */
#define ARENA_PAGINA 0x00001000u
#define ARENA_MAX_RESERVAS 128
#define ARENA_TLM 0x1BC00000u      /* thread-local memory block (D-206) */
#define ARENA_TLM_BYTES 0xACu      /* its committed region: 0x30 + 31 DWORDs (D-193, D-237) */

enum arena_lado {
    ARENA_PRIVADA = 0,     /* from the bottom */
    ARENA_COMPARTIDA = 1,  /* from the top */
};

enum arena_origen {
    ARENA_ORIGEN_ALLOC = 1,  /* DosAllocMem (os2mem.alloc) */
    ARENA_ORIGEN_MAP = 2,    /* objects reserved by the facade (loader, stack, TIB) */
    ARENA_ORIGEN_TLM = 3,    /* the thread-local memory block (D-193, D-206) */
};

struct arena_reserva {
    uint32_t base;
    uint32_t size;       /* multiple of ARENA_GRANO */
    uint32_t committed;  /* bytes committed from base, multiple of ARENA_PAGINA */
    uint32_t flags;      /* flags of the request, already validated (flags.h) */
    uint32_t origen;     /* enum arena_origen */
    /*
     * What DosQueryMem reports (Spec S10, R6b; D-237): the size of the object
     * in bytes, which is its committed region when something is committed
     * (an LX object: its vsize; otherwise committed), and the access flags
     * (PAG_READ, PAG_WRITE, PAG_EXECUTE, PAG_GUARD; an LX object: those of
     * its LX flags). The thread-local memory block always has a committed
     * region of ARENA_TLM_BYTES.
     */
    uint32_t bytes;
    uint32_t atrib;
};

/* Shared arena of the boot session (D-157): assigned addresses are never reused. */
struct arena_global {
    uint32_t piso;       /* lowest assigned address; ARENA_TOPE if none */
    uint32_t tlm;        /* base of the thread-local memory block (ARENA_TLM) */
};

struct arena {
    uint32_t n;
    const struct arena_global *global;           /* global limit, or 0 (ARENA_TOPE) */
    struct arena_reserva r[ARENA_MAX_RESERVAS];  /* sorted by base */
};

/* Rounding up. They return 0 if the result does not fit in 32 bits. */
uint32_t arena_redondear_grano(uint32_t size);
uint32_t arena_redondear_pagina(uint32_t size);

void arena_init(struct arena *a);

/*
 * Like arena_init, tied to the global limit g (D-157). If the thread-local
 * memory block of g is below the floor, the table starts with it (origin
 * ARENA_ORIGEN_TLM, nothing committed).
 */
void arena_init_global(struct arena *a, const struct arena_global *g);

/* Upper end of the arena: the global floor, or ARENA_TOPE without global. */
uint32_t arena_limite(const struct arena *a);

/*
 * End of the highest reservation of the table other than the thread-local
 * memory block, or ARENA_BASE if there is none.
 */
uint32_t arena_techo(const struct arena *a);

/* Size of the largest hole of the table between ARENA_BASE and arena_limite. */
uint32_t arena_mayor_hueco(const struct arena *a);

void arena_global_init(struct arena_global *g);

/*
 * Assigns size (rounded to 64 KB) right below the floor of g, which goes down
 * to the new base (D-157: first hole from the top, never reused); a region
 * that would overlap the thread-local memory block goes right below it. techo is
 * the highest arena_techo of the live processes. Returns 0,
 * ERROR_INVALID_PARAMETER (size = 0) or ERROR_NOT_ENOUGH_MEMORY (the new
 * floor would be below techo or below ARENA_BASE); on failure g does not
 * change.
 */
uint32_t arena_global_asignar(struct arena_global *g, uint32_t size, uint32_t techo, uint32_t *base);

/*
 * Reserves size (rounded to 64 KB) in the first hole of the requested side,
 * below arena_limite. committed is rounded to a page and may not exceed the
 * reservation. Leaves the base in *base. Returns 0, ERROR_INVALID_PARAMETER
 * (size = 0 or committed larger than size) or ERROR_NOT_ENOUGH_MEMORY (no
 * hole or table full).
 */
uint32_t arena_reservar(struct arena *a, enum arena_lado lado, uint32_t size, uint32_t committed, uint32_t flags,
                        uint32_t origen, uint32_t *base);

/*
 * Reserves [base, base + size rounded to 64 KB) at a given address. Returns
 * 0, ERROR_INVALID_PARAMETER (base not aligned to 64 KB, size = 0, outside
 * [ARENA_BASE, ARENA_TOPE), overlapping another reservation or committed
 * larger than size) or ERROR_NOT_ENOUGH_MEMORY (table full, or the range
 * goes above the global floor).
 */
uint32_t arena_reservar_en(struct arena *a, uint32_t base, uint32_t size, uint32_t committed, uint32_t flags,
                           uint32_t origen);

/* Index of the reservation with exactly that base, or -1. */
int arena_buscar(const struct arena *a, uint32_t base);

/* Index of the reservation that contains addr, or -1 (Spec S10, R6b). */
int arena_contiene(const struct arena *a, uint32_t addr);

/*
 * What DosQueryMem reports of reservation i (D-237): its size in bytes and its
 * access flags. For the objects of the loader (an LX object: vsize and its
 * LX flags), which the request flags of D-81 do not describe.
 */
void arena_describir(struct arena *a, int i, uint32_t bytes, uint32_t atrib);

/*
 * Index of the reservation whose committed range contains [addr, addr +
 * size), or -1. size = 0 is never contained.
 */
int arena_comprometido(const struct arena *a, uint32_t addr, uint32_t size);

/* Removes reservation i. */
void arena_quitar(struct arena *a, int i);
