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
    c->brk = 0;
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

#define BREAK_KEY 0x03u   /* Ctrl+C: a signal with os2 subscribed (D-348), else the key */

/* Counts one break key for the subscriber and notifies it. */
static void break_key(const struct consola *c)
{
    c->brk->count++;
    c->brk->notify(c->brk->ctx, c->brk->subscriber - 1);
}

static int subscribed(const struct consola *c)
{
    return c->brk != 0 && c->brk->subscriber != 0;
}

void consola_entrada_terminal(const struct consola *c, const uint8_t *p, uint32_t n, uint64_t ms)
{
    uint32_t i, from = 0;

    if (!subscribed(c)) {
        textses_entrada(consola_activa(c), p, n, ms);
        return;
    }
    /* The bytes around every 0x03 go to the translator; each 0x03 is counted. */
    for (i = 0; i < n; i++) {
        if (p[i] != BREAK_KEY)
            continue;
        textses_entrada(consola_activa(c), p + from, i - from, ms);
        break_key(c);
        from = i + 1;
    }
    textses_entrada(consola_activa(c), p + from, n - from, ms);
}

void consola_entrada_tecla(const struct consola *c, const struct textses_tecla *t)
{
    if (subscribed(c) && t->caracter == BREAK_KEY && !t->no_caracter) {
        break_key(c);
        return;
    }
    textses_tecla_poner(consola_activa(c), t);
}

void consola_break_init(struct consola *c, struct consola_break *b, void (*notify)(void *ctx, uint32_t server),
                        void *ctx)
{
    b->subscriber = 0;
    b->count = 0;
    b->notify = notify;
    b->ctx = ctx;
    c->brk = b;
}

void consola_break_subscribe(struct consola *c, uint32_t server, int on)
{
    if (c->brk == 0)
        return;
    if (on) {
        if (c->brk->subscriber != server + 1)
            c->brk->count = 0;
        c->brk->subscriber = server + 1;
    } else if (c->brk->subscriber == server + 1) {
        c->brk->subscriber = 0;
        c->brk->count = 0;
    }
}

int consola_break_take(struct consola *c, uint32_t server, uint32_t *count, uint32_t *session)
{
    *count = 0;
    *session = 0;
    if (c->brk == 0 || c->brk->subscriber != server + 1)
        return -1;
    *count = c->brk->count;
    c->brk->count = 0;
    *session = c->activa;
    return 0;
}
