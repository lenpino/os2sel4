/*
 * Output to a device of character cells (Spec H8, R3; D-308). See celdas.h.
 */

#include "celdas.h"

void consola_celdas_init(struct consola_celdas *c)
{
    c->sombra_valida = 0;
    c->cursor = CONSOLA_CELDAS_CURSOR_DESCONOCIDO;
}

uint32_t consola_celdas_actualizar(struct consola_celdas *c, const struct textses *s, volatile uint8_t *dev)
{
    uint32_t i, n = 0;

    for (i = 0; i < TEXTSES_CELDAS; i++) {
        struct textses_celda v = s->celda[i];

        if (c->sombra_valida && v.c == c->sombra[i].c && v.a == c->sombra[i].a)
            continue;
        dev[i * 2u] = v.c;
        dev[i * 2u + 1u] = v.a;    /* the attribute as it is: bit 7 is blink (D-308) */
        c->sombra[i] = v;
        n++;
    }
    c->sombra_valida = 1;
    return n;
}

int consola_celdas_cursor(struct consola_celdas *c, const struct textses *s, uint32_t *pos)
{
    uint32_t p = s->fila * TEXTSES_COLUMNAS + s->col;

    if (p == c->cursor)
        return 0;
    c->cursor = p;
    *pos = p;
    return 1;
}
