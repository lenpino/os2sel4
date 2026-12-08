/*
 * VGA text backend of the console (Spec H8, R3; D-308): the output contract
 * of lib/consola over the device memory of servers.toml (device_memory, at
 * KAL42_DEVMEM_BASE) and the cursor registers of the CRT controller. The
 * cells go through the shadow of lib/consola/celdas.c; only the cells that
 * changed are written, with the attribute as it is.
 *
 * The implementation is in arch/<arch>/vga.c (D-181).
 */

#pragma once

#include <stdint.h>

#include "consola.h"

/* directo does nothing and reports the bytes as accepted: the device shows
 * the session, not a stream of bytes; dibujar writes the cells that changed
 * and the cursor if it moved. enviados is 2 bytes per cell written. */
extern const struct consola_salida vga_salida;

/* Cells written by the last dibujar (the measurements of R3). */
extern uint32_t vga_celdas;

/* The shadow starts not valid: the first drawing writes every cell. */
void vga_init(void);
