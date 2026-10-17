/*
 * Reservas de un espacio de direcciones (Spec S8, R4; D-109, D-131). Rangos
 * de 64 bits alineados a página dentro de [ini, fin), sin política de
 * ninguna personalidad: la dirección exacta o el primer hueco desde una cota,
 * con una alineación. C autónomo, sin seL4: se prueba en el host
 * (test/memory/).
 */

#pragma once

#include <stdint.h>

#include "os_tipos.h"

#define RESERVAS_MAX 128           /* por espacio (límite fijo de S5) */
#define RESERVAS_PAGINA 0x1000ull

struct reserva {
    uint64_t base;
    uint64_t size;   /* múltiplo de RESERVAS_PAGINA */
};

struct reservas {
    uint64_t ini, fin;                 /* rango válido del espacio */
    uint32_t n;
    struct reserva r[RESERVAS_MAX];    /* ordenadas por base */
};

void reservas_init(struct reservas *rs, uint64_t ini, uint64_t fin);

/*
 * Reserva size (redondeado a página). Con exacta, en addr; si no, en el
 * primer hueco desde addr alineado a align (potencia de 2, al menos una
 * página); una cota menor que ini se eleva a ini. Deja la base en *base.
 * Devuelve OS_OK, OS_INVALID_ARGUMENT (size 0, align inválida o addr exacta
 * no alineada a align), OS_INVALID_ADDRESS (addr exacta o el rango fuera de
 * [ini, fin), o cota mayor o igual que fin), OS_ALREADY_EXISTS (exacta sobre un
 * rango ocupado), OS_NO_MEMORY (sin hueco) u OS_QUOTA_EXCEEDED (tabla llena).
 */
enum os_status reservas_reservar(struct reservas *rs, uint64_t addr, uint64_t size, uint64_t align, int exacta,
                                 uint64_t *base);

/* Índice de la reserva con esa base exacta, o -1. */
int reservas_buscar(const struct reservas *rs, uint64_t base);

/* Índice de la reserva que contiene [addr, addr + size), o -1 (size 0: -1). */
int reservas_contiene(const struct reservas *rs, uint64_t addr, uint64_t size);

/* Quita la reserva i. */
void reservas_quitar(struct reservas *rs, int i);

/* size redondeado a página, o 0 si no cabe en 64 bits. */
uint64_t reservas_redondear(uint64_t size);
