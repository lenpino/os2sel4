/*
 * Serial backend of the console on COM1 (Spec H8, R2; D-61, D-65, D-271, 6):
 * the output and the input of the terminal behind the contracts of
 * lib/consola. The code is the one of Specs S7, S8 and H6, moved from
 * console.c without changing its behaviour.
 */

#pragma once

#include <sel4/sel4.h>

#include "consola.h"
#include "uart_rx.h"

/* Output contract of the serial backend: directo sends the bytes as they are
 * and makes the next drawing a full redraw (textses_desalinear, which does
 * nothing in stream mode); dibujar draws the session with textses_dibujar. */
extern const struct consola_salida serie_salida;

/* Counters of text.key_stats: the receive path and the exhausted waits of
 * the transmitter. */
extern struct uart_rx_cont serie_rx;
extern uint32_t serie_tx_agotadas;

/* Programs the UART (D-65) and keeps the router that receives the bytes of
 * the terminal. A failure is logged on COM2. */
void serie_init(const struct consola *c);
/* Enables the receive interrupt (IER and OUT2; D-64, D-266). */
void serie_rx_activar(void);
/* The single drain of the receive FIFO (D-271, 6, A), used by the IRQ 4 and
 * by the wait of the transmitter. *lsr gets the last LSR. */
seL4_Error serie_drenar(uint8_t *lsr);
/* «consola: error de seL4 <err> en <donde>» on COM2. */
void serie_registrar_error(const char *donde, seL4_Error err);
