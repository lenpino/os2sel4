/*
 * Reservations of an address space (Spec S8, R4; D-109, D-131). 64-bit
 * page-aligned ranges inside [ini, fin), without any personality policy: the
 * exact address or the first hole from a lower bound, with an alignment.
 * Standalone C, without seL4: tested in the host (test/memory/).
 */

#pragma once

#include <stdint.h>

#include "os_tipos.h"

#define RESERVAS_MAX 128           /* per space (fixed limit of S5) */
#define RESERVAS_PAGINA 0x1000ull

struct reserva {
    uint64_t base;
    uint64_t size;   /* multiple of RESERVAS_PAGINA */
    uint32_t attr;   /* attributes of the caller, not interpreted here; 0 when reserved */
};

struct reservas {
    uint64_t ini, fin;                 /* valid range of the space */
    uint32_t n;
    struct reserva r[RESERVAS_MAX];    /* sorted by base */
};

void reservas_init(struct reservas *rs, uint64_t ini, uint64_t fin);

/*
 * Reserves size (rounded to a page). With exacta, at addr; otherwise, in the
 * first hole from addr aligned to align (power of 2, at least one page); a
 * bound lower than ini is raised to ini. Leaves the base in *base. Returns
 * OS_OK, OS_INVALID_ARGUMENT (size 0, invalid align or exact addr not aligned
 * to align), OS_INVALID_ADDRESS (exact addr or the range outside [ini, fin),
 * or a bound greater than or equal to fin), OS_ALREADY_EXISTS (exact over an
 * occupied range), OS_NO_MEMORY (no hole) or OS_QUOTA_EXCEEDED (table full).
 */
enum os_status reservas_reservar(struct reservas *rs, uint64_t addr, uint64_t size, uint64_t align, int exacta,
                                 uint64_t *base);

/* Index of the reservation with exactly that base, or -1. */
int reservas_buscar(const struct reservas *rs, uint64_t base);

/* Index of the reservation containing [addr, addr + size), or -1 (size 0: -1). */
int reservas_contiene(const struct reservas *rs, uint64_t addr, uint64_t size);

/* Removes reservation i. */
void reservas_quitar(struct reservas *rs, int i);

/* size rounded to a page, or 0 if it does not fit in 64 bits. */
uint64_t reservas_redondear(uint64_t size);
