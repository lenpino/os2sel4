/*
 * Arenas del espacio lineal del invitado (Spec S5; D-80; Spec S8, D-131). Ver arena.h.
 */

#include "arena.h"
#include "gen_errors.h"

uint32_t arena_redondear_grano(uint32_t size)
{
    return size > 0xFFFFFFFFu - (ARENA_GRANO - 1) ? 0 : (size + ARENA_GRANO - 1) & ~(ARENA_GRANO - 1);
}

uint32_t arena_redondear_pagina(uint32_t size)
{
    return size > 0xFFFFFFFFu - (ARENA_PAGINA - 1) ? 0 : (size + ARENA_PAGINA - 1) & ~(ARENA_PAGINA - 1);
}

void arena_init(struct arena *a)
{
    a->n = 0;
}

/* Inserta en orden de base; la tabla tiene espacio y no hay solape. */
static void insertar(struct arena *a, uint32_t base, uint32_t size, uint32_t committed, uint32_t flags,
                     uint32_t origen)
{
    uint32_t i = a->n;

    while (i > 0 && a->r[i - 1].base > base) {
        a->r[i] = a->r[i - 1];
        i--;
    }
    a->r[i].base = base;
    a->r[i].size = size;
    a->r[i].committed = committed;
    a->r[i].flags = flags;
    a->r[i].origen = origen;
    a->n++;
}

/* Valida size y committed; deja los redondeos. Devuelve 0 o un APIRET. */
static uint32_t tamanos(uint32_t size, uint32_t committed, uint32_t *res, uint32_t *com)
{
    if (size == 0)
        return ERROR_INVALID_PARAMETER;
    *res = arena_redondear_grano(size);
    *com = arena_redondear_pagina(committed);
    if (*com > *res || (committed != 0 && *com == 0))
        return ERROR_INVALID_PARAMETER;
    /* Una reserva que no cabe en la región tiled nunca encuentra hueco. */
    if (*res == 0 || *res > ARENA_TOPE - ARENA_BASE)
        return ERROR_NOT_ENOUGH_MEMORY;
    return 0;
}

uint32_t arena_reservar(struct arena *a, enum arena_lado lado, uint32_t size, uint32_t committed, uint32_t flags,
                        uint32_t origen, uint32_t *base)
{
    uint32_t res, com, st, i;

    if ((st = tamanos(size, committed, &res, &com)) != 0)
        return st;
    if (a->n == ARENA_MAX_RESERVAS)
        return ERROR_NOT_ENOUGH_MEMORY;
    if (lado == ARENA_PRIVADA) {
        /* Huecos de abajo hacia arriba: [fin de la anterior, base de la siguiente). */
        uint32_t ini = ARENA_BASE;

        for (i = 0; i <= a->n; i++) {
            uint32_t fin = i < a->n ? a->r[i].base : ARENA_TOPE;

            if (fin >= ini && fin - ini >= res) {
                insertar(a, ini, res, com, flags, origen);
                *base = ini;
                return 0;
            }
            if (i < a->n && a->r[i].base + a->r[i].size > ini)
                ini = a->r[i].base + a->r[i].size;
        }
    } else {
        /* Huecos de arriba hacia abajo: [fin de la anterior, base de la siguiente). */
        uint32_t fin = ARENA_TOPE;

        for (i = a->n + 1; i-- > 0;) {
            uint32_t ini = i > 0 ? a->r[i - 1].base + a->r[i - 1].size : ARENA_BASE;

            if (fin >= ini && fin - ini >= res) {
                insertar(a, fin - res, res, com, flags, origen);
                *base = fin - res;
                return 0;
            }
            if (i > 0 && a->r[i - 1].base < fin)
                fin = a->r[i - 1].base;
        }
    }
    return ERROR_NOT_ENOUGH_MEMORY;
}

uint32_t arena_reservar_en(struct arena *a, uint32_t base, uint32_t size, uint32_t committed, uint32_t flags,
                           uint32_t origen)
{
    uint32_t res, com, st, i;

    if (base % ARENA_GRANO != 0 || base < ARENA_BASE || base >= ARENA_TOPE)
        return ERROR_INVALID_PARAMETER;
    st = tamanos(size, committed, &res, &com);
    if (st == ERROR_NOT_ENOUGH_MEMORY || (st == 0 && res > ARENA_TOPE - base))
        return ERROR_INVALID_PARAMETER;  /* fuera de las arenas */
    if (st != 0)
        return st;
    for (i = 0; i < a->n; i++) {
        if (base < a->r[i].base + a->r[i].size && a->r[i].base < base + res)
            return ERROR_INVALID_PARAMETER;
    }
    if (a->n == ARENA_MAX_RESERVAS)
        return ERROR_NOT_ENOUGH_MEMORY;
    insertar(a, base, res, com, flags, origen);
    return 0;
}

int arena_buscar(const struct arena *a, uint32_t base)
{
    uint32_t i;

    for (i = 0; i < a->n; i++) {
        if (a->r[i].base == base)
            return (int)i;
    }
    return -1;
}

int arena_comprometido(const struct arena *a, uint32_t addr, uint32_t size)
{
    uint32_t i;

    if (size == 0)
        return -1;
    for (i = 0; i < a->n; i++) {
        const struct arena_reserva *r = &a->r[i];

        if (addr >= r->base && addr - r->base < r->committed && size <= r->committed - (addr - r->base))
            return (int)i;
    }
    return -1;
}

void arena_quitar(struct arena *a, int i)
{
    uint32_t k;

    if (i < 0 || (uint32_t)i >= a->n)
        return;
    for (k = (uint32_t)i; k + 1 < a->n; k++)
        a->r[k] = a->r[k + 1];
    a->n--;
}
