/*
 * Contracts and minimal router of the console (Spec H8, R2; D-306, D-307).
 * See consola.h.
 */

#include "consola.h"

void consola_init(struct consola *c, struct textses *sesiones, uint32_t n_sesiones,
                  const struct consola_salida *const *salidas, uint32_t n_salidas)
{
    c->sesiones = sesiones;
    c->n_sesiones = n_sesiones;
    c->activa = 0;
    c->salidas = salidas;
    c->n_salidas = n_salidas;
}

struct textses *consola_activa(const struct consola *c)
{
    return &c->sesiones[c->activa];
}

/* Joins the result of one more backend: the smallest count and any failure. */
static void sumar(struct consola_res *total, struct consola_res r, uint32_t i)
{
    if (i == 0 || r.enviados < total->enviados)
        total->enviados = r.enviados;
    if (r.falla)
        total->falla = 1;
}

struct consola_res consola_directo(const struct consola *c, const uint8_t *p, uint32_t n, const char *donde)
{
    struct consola_res total = { 0, 0 };
    uint32_t i;

    for (i = 0; i < c->n_salidas; i++) {
        const struct consola_salida *o = c->salidas[i];

        sumar(&total, o->directo(o->ctx, consola_activa(c), p, n, donde), i);
    }
    return total;
}

struct consola_res consola_dibujar(const struct consola *c, const char *donde)
{
    struct consola_res total = { 0, 0 };
    uint32_t i;

    for (i = 0; i < c->n_salidas; i++) {
        const struct consola_salida *o = c->salidas[i];

        sumar(&total, o->dibujar(o->ctx, consola_activa(c), donde), i);
    }
    return total;
}

void consola_entrada_terminal(const struct consola *c, const uint8_t *p, uint32_t n, uint64_t ms)
{
    textses_entrada(consola_activa(c), p, n, ms);
}

void consola_entrada_tecla(const struct consola *c, const struct textses_tecla *t)
{
    textses_tecla_poner(consola_activa(c), t);
}
