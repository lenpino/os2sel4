/*
 * Arenas of the guest linear space (Spec S5; D-80; Spec S8, D-131). See arena.h.
 */

#include "arena.h"
#include "flags.h"
#include "gen_errors.h"

uint32_t arena_redondear_grano(uint32_t size)
{
    return size > 0xFFFFFFFFu - (ARENA_GRANO - 1) ? 0 : (size + ARENA_GRANO - 1) & ~(ARENA_GRANO - 1);
}

uint32_t arena_redondear_pagina(uint32_t size)
{
    return size > 0xFFFFFFFFu - (ARENA_PAGINA - 1) ? 0 : (size + ARENA_PAGINA - 1) & ~(ARENA_PAGINA - 1);
}

static void insertar(struct arena *a, uint32_t base, uint32_t size, uint32_t committed, uint32_t flags,
                     uint32_t origen);

void arena_init(struct arena *a)
{
    a->n = 0;
    a->global = 0;
}

void arena_init_global(struct arena *a, const struct arena_global *g)
{
    a->n = 0;
    a->global = g;
    if (g->tlm != 0 && g->piso >= g->tlm + ARENA_GRANO)
        insertar(a, g->tlm, ARENA_GRANO, 0, 0, ARENA_ORIGEN_TLM);
}

uint32_t arena_limite(const struct arena *a)
{
    return a->global ? a->global->piso : ARENA_TOPE;
}

uint32_t arena_techo(const struct arena *a)
{
    uint32_t i, techo = ARENA_BASE;

    for (i = 0; i < a->n; i++) {
        if (a->r[i].origen != ARENA_ORIGEN_TLM && a->r[i].base + a->r[i].size > techo)
            techo = a->r[i].base + a->r[i].size;
    }
    return techo;
}

uint32_t arena_mayor_hueco(const struct arena *a)
{
    uint32_t i, ini = ARENA_BASE, lim = arena_limite(a), mayor = 0;

    for (i = 0; i <= a->n; i++) {
        uint32_t fin = i < a->n && a->r[i].base < lim ? a->r[i].base : lim;

        if (fin > ini && fin - ini > mayor)
            mayor = fin - ini;
        if (i < a->n && a->r[i].base + a->r[i].size > ini)
            ini = a->r[i].base + a->r[i].size;
    }
    return mayor;
}

void arena_global_init(struct arena_global *g)
{
    g->piso = ARENA_TOPE;
    g->tlm = ARENA_TLM;
}

uint32_t arena_global_asignar(struct arena_global *g, uint32_t size, uint32_t techo, uint32_t *base)
{
    uint32_t res, nuevo;

    if (size == 0)
        return ERROR_INVALID_PARAMETER;
    res = arena_redondear_grano(size);
    if (res == 0 || res > g->piso - ARENA_BASE)
        return ERROR_NOT_ENOUGH_MEMORY;
    nuevo = g->piso - res;
    /* Right below the thread-local memory block if it would overlap it (D-206). */
    if (g->tlm != 0 && nuevo < g->tlm + ARENA_GRANO && g->piso > g->tlm) {
        if (res > g->tlm - ARENA_BASE)
            return ERROR_NOT_ENOUGH_MEMORY;
        nuevo = g->tlm - res;
    }
    if (nuevo < techo)
        return ERROR_NOT_ENOUGH_MEMORY;
    g->piso = nuevo;
    *base = nuevo;
    return 0;
}

/* Inserts in base order; the table has room and there is no overlap. */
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
    a->r[i].bytes = origen == ARENA_ORIGEN_TLM ? ARENA_TLM_BYTES : committed;
    a->r[i].atrib = origen == ARENA_ORIGEN_TLM ? PAG_READ | PAG_WRITE : flags & (PAG_READ | PAG_WRITE | PAG_EXECUTE | PAG_GUARD);
    a->n++;
}

/* Validates size and committed; leaves the rounded values. Returns 0 or an APIRET. */
static uint32_t tamanos(uint32_t size, uint32_t committed, uint32_t lim, uint32_t *res, uint32_t *com)
{
    if (size == 0)
        return ERROR_INVALID_PARAMETER;
    *res = arena_redondear_grano(size);
    *com = arena_redondear_pagina(committed);
    if (*com > *res || (committed != 0 && *com == 0))
        return ERROR_INVALID_PARAMETER;
    /* A reservation that does not fit below the limit never finds a hole. */
    if (*res == 0 || lim < ARENA_BASE || *res > lim - ARENA_BASE)
        return ERROR_NOT_ENOUGH_MEMORY;
    return 0;
}

uint32_t arena_reservar(struct arena *a, enum arena_lado lado, uint32_t size, uint32_t committed, uint32_t flags,
                        uint32_t origen, uint32_t *base)
{
    uint32_t res, com, st, i, lim = arena_limite(a);

    if ((st = tamanos(size, committed, lim, &res, &com)) != 0)
        return st;
    if (a->n == ARENA_MAX_RESERVAS)
        return ERROR_NOT_ENOUGH_MEMORY;
    if (lado == ARENA_PRIVADA) {
        /* Holes from bottom to top: [end of the previous, base of the next). */
        uint32_t ini = ARENA_BASE;

        for (i = 0; i <= a->n; i++) {
            /* The thread-local memory block may be above a floor that went below it. */
            uint32_t fin = i < a->n && a->r[i].base < lim ? a->r[i].base : lim;

            if (fin >= ini && fin - ini >= res) {
                insertar(a, ini, res, com, flags, origen);
                *base = ini;
                return 0;
            }
            if (i < a->n && a->r[i].base + a->r[i].size > ini)
                ini = a->r[i].base + a->r[i].size;
        }
    } else {
        /* Holes from top to bottom: [end of the previous, base of the next). */
        uint32_t fin = lim;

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
    uint32_t res, com, st, i, lim = arena_limite(a);

    if (base % ARENA_GRANO != 0 || base < ARENA_BASE || base >= ARENA_TOPE)
        return ERROR_INVALID_PARAMETER;
    st = tamanos(size, committed, ARENA_TOPE, &res, &com);
    if (st == ERROR_NOT_ENOUGH_MEMORY || (st == 0 && res > ARENA_TOPE - base))
        return ERROR_INVALID_PARAMETER;  /* outside the arenas */
    if (st != 0)
        return st;
    if (base >= lim || res > lim - base)
        return ERROR_NOT_ENOUGH_MEMORY;  /* above the global floor (D-157) */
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

int arena_contiene(const struct arena *a, uint32_t addr)
{
    uint32_t i;

    for (i = 0; i < a->n; i++) {
        if (addr >= a->r[i].base && addr - a->r[i].base < a->r[i].size)
            return (int)i;
    }
    return -1;
}

void arena_describir(struct arena *a, int i, uint32_t bytes, uint32_t atrib)
{
    a->r[i].bytes = bytes;
    a->r[i].atrib = atrib & (PAG_READ | PAG_WRITE | PAG_EXECUTE | PAG_GUARD);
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
