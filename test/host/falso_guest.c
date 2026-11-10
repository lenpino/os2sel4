/* Fake guest memory for the host tests (Spec S2, R7). */

#include <stdlib.h>
#include <string.h>

#include "falso_guest.h"
#include "gen_guest.h"

#define MAX_REGIONES 8

struct region {
    uint32_t base, tam;
    int escribible;
    uint8_t *datos;
};

static struct region regiones[MAX_REGIONES];
static int n_regiones;

void (*fg_al_comprobar)(uint32_t addr, uint32_t n, int write);

void fg_reiniciar(void)
{
    int i;

    for (i = 0; i < n_regiones; i++)
        free(regiones[i].datos);
    n_regiones = 0;
    fg_al_comprobar = NULL;
}

uint8_t *fg_mapear(uint32_t base, uint32_t tam, int escribible)
{
    struct region *r = &regiones[n_regiones++];

    r->base = base;
    r->tam = tam;
    r->escribible = escribible;
    r->datos = calloc(1, tam);
    return r->datos;
}

void fg_escribible(uint32_t base, int escribible)
{
    int i;

    for (i = 0; i < n_regiones; i++)
        if (regiones[i].base == base)
            regiones[i].escribible = escribible;
}

static struct region *buscar(uint64_t dir)
{
    int i;

    for (i = 0; i < n_regiones; i++)
        if (dir >= regiones[i].base && dir < (uint64_t)regiones[i].base + regiones[i].tam)
            return &regiones[i];
    return NULL;
}

uint8_t *fg_ptr(uint32_t dir)
{
    struct region *r = buscar(dir);

    return r ? r->datos + (dir - r->base) : NULL;
}

uint32_t fg_leer32(uint32_t dir)
{
    uint32_t v;

    memcpy(&v, fg_ptr(dir), 4);
    return v;
}

void fg_escribir32(uint32_t dir, uint32_t valor)
{
    memcpy(fg_ptr(dir), &valor, 4);
}

/*
 * Walks [dir, dir + n) by regions. With a host copy, reads (escribir = 0) or
 * writes. Returns 0 if the whole range is mapped with the requested permission.
 */
static int recorrer(uint32_t dir, uint8_t *buf, uint32_t n, int escribir, int copiar)
{
    uint64_t d = dir, fin = (uint64_t)dir + n;

    while (d < fin) {
        struct region *r = buscar(d);
        uint64_t trozo;

        if (!r || (escribir && !r->escribible))
            return -1;
        trozo = (uint64_t)r->base + r->tam - d;
        if (trozo > fin - d)
            trozo = fin - d;
        if (copiar) {
            if (escribir)
                memcpy(r->datos + (d - r->base), buf, trozo);
            else
                memcpy(buf, r->datos + (d - r->base), trozo);
            buf += trozo;
        }
        d += trozo;
    }
    return 0;
}

int gen_guest_read(uint32_t addr, void *buf, uint32_t n)
{
    return recorrer(addr, buf, n, 0, 1);
}

int gen_guest_write(uint32_t addr, const void *buf, uint32_t n)
{
    /* The whole range is checked first: a failed write leaves nothing. */
    if (recorrer(addr, NULL, n, 1, 0) != 0)
        return -1;
    return recorrer(addr, (uint8_t *)buf, n, 1, 1);
}

int gen_guest_check(uint32_t addr, uint32_t n, int write)
{
    if (fg_al_comprobar)
        fg_al_comprobar(addr, n, write);
    return recorrer(addr, NULL, n, write, 0);
}
