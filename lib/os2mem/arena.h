/*
 * Arenas del espacio lineal del invitado (Spec S5, "Espacio lineal del
 * invitado"; D-16, D-80; trasladado desde servers/memory/ por la Spec S8,
 * D-131). Política de la fachada OS/2: lleva la tabla de reservas OS/2 de un
 * proceso. C autónomo, sin seL4: se prueba en el host.
 *
 * Cada PID tiene una tabla de reservas ordenada por base, con límite fijo.
 * La arena privada crece desde ARENA_BASE hacia arriba y la compartida desde
 * ARENA_TOPE hacia abajo: cada una ocupa el primer hueco que alcance en su
 * sentido, y cuando no queda hueco (las arenas se encuentran) la reserva
 * falla con ERROR_NOT_ENOUGH_MEMORY. Las reservas son múltiplos de 64 KB
 * alineados a 64 KB (región tiled, D-03); el compromiso es por páginas.
 */

#pragma once

#include <stdint.h>

#define ARENA_BASE 0x00010000u     /* 0x0–0xFFFF sin mapear (D-16) */
#define ARENA_TOPE 0x20000000u     /* fin de la región tiled (D-16, D-80) */
#define ARENA_GRANO 0x00010000u    /* 64 KB */
#define ARENA_PAGINA 0x00001000u
#define ARENA_MAX_RESERVAS 128

enum arena_lado {
    ARENA_PRIVADA = 0,     /* desde abajo */
    ARENA_COMPARTIDA = 1,  /* desde arriba */
};

enum arena_origen {
    ARENA_ORIGEN_ALLOC = 1,  /* DosAllocMem (os2mem.alloc) */
    ARENA_ORIGEN_MAP = 2,    /* objetos que reserva la fachada (loader, pila, TIB) */
};

struct arena_reserva {
    uint32_t base;
    uint32_t size;       /* múltiplo de ARENA_GRANO */
    uint32_t committed;  /* bytes comprometidos desde base, múltiplo de ARENA_PAGINA */
    uint32_t flags;      /* flags de la petición, ya validadas (flags.h) */
    uint32_t origen;     /* enum arena_origen */
};

struct arena {
    uint32_t n;
    struct arena_reserva r[ARENA_MAX_RESERVAS];  /* ordenadas por base */
};

/* Redondeos hacia arriba. Devuelven 0 si el resultado no cabe en 32 bits. */
uint32_t arena_redondear_grano(uint32_t size);
uint32_t arena_redondear_pagina(uint32_t size);

void arena_init(struct arena *a);

/*
 * Reserva size (redondeado a 64 KB) en el primer hueco del lado pedido.
 * committed se redondea a página y no puede superar la reserva. Deja la base
 * en *base. Devuelve 0, ERROR_INVALID_PARAMETER (size = 0 o committed mayor
 * que size) o ERROR_NOT_ENOUGH_MEMORY (sin hueco o tabla llena).
 */
uint32_t arena_reservar(struct arena *a, enum arena_lado lado, uint32_t size, uint32_t committed, uint32_t flags,
                        uint32_t origen, uint32_t *base);

/*
 * Reserva [base, base + size redondeado a 64 KB) en una dirección dada.
 * Devuelve 0, ERROR_INVALID_PARAMETER (base no alineada a 64 KB, size = 0,
 * fuera de [ARENA_BASE, ARENA_TOPE), solapada con otra reserva o committed
 * mayor que size) o ERROR_NOT_ENOUGH_MEMORY (tabla llena).
 */
uint32_t arena_reservar_en(struct arena *a, uint32_t base, uint32_t size, uint32_t committed, uint32_t flags,
                           uint32_t origen);

/* Índice de la reserva con esa base exacta, o -1. */
int arena_buscar(const struct arena *a, uint32_t base);

/*
 * Índice de la reserva cuyo rango comprometido contiene [addr, addr + size),
 * o -1. size = 0 nunca está contenido.
 */
int arena_comprometido(const struct arena *a, uint32_t addr, uint32_t size);

/* Quita la reserva i. */
void arena_quitar(struct arena *a, int i);
