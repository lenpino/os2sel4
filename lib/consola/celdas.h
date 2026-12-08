/*
 * Output to a device of character cells (Spec H8, R3; D-308): the pure part
 * of the VGA text backend, with its own shadow.
 *
 * The device shows TEXTSES_FILAS × TEXTSES_COLUMNAS cells, two bytes each
 * (character, then attribute), row after row, the same format as the cells
 * of lib/textses. The backend keeps a shadow of what the device shows and
 * writes only the cells that differ from it; the attribute goes as it is.
 * The cursor position is row × columns + column, written only when it
 * changes.
 *
 * Neutral C: no seL4, no ports, no addresses. The device memory and the
 * cursor registers are written by the backend in arch/ (D-181).
 */

#pragma once

#include <stdint.h>

#include "textses.h"

/* Unknown cursor position: the next call writes it. */
#define CONSOLA_CELDAS_CURSOR_DESCONOCIDO 0xFFFFFFFFu

struct consola_celdas {
    struct textses_celda sombra[TEXTSES_CELDAS];
    int sombra_valida;      /* 0 until the first update: the device content is unknown */
    uint32_t cursor;        /* position last written, or CONSOLA_CELDAS_CURSOR_DESCONOCIDO */
};

/* Shadow not valid and cursor unknown: the first update writes every cell
 * and the cursor. */
void consola_celdas_init(struct consola_celdas *c);

/* Writes to dev the cells of s that differ from the shadow (every cell if
 * the shadow is not valid) and updates the shadow. Returns the cells
 * written. */
uint32_t consola_celdas_actualizar(struct consola_celdas *c, const struct textses *s, volatile uint8_t *dev);

/* 1 and the new position in *pos if the cursor of s moved since the last
 * call (or is unknown); 0 if it did not. */
int consola_celdas_cursor(struct consola_celdas *c, const struct textses *s, uint32_t *pos);
