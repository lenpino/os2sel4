/*
 * UART 16550 con una cap de puertos E/S (Spec S7; D-63, D-65). Lo usan el
 * servidor de consola y el eco de consola de S3.
 */

#ifndef OS2SEL4_UART_H
#define OS2SEL4_UART_H

#include <stdint.h>
#include <sel4/sel4.h>

/* Puerto base de COM1 (D-61). */
#define UART_COM1 0x3F8

/*
 * Programa el UART en base (D-65): interrupciones desactivadas, 115200
 * baudios (divisor 1), 8N1, FIFO activada y vaciada, DTR y RTS. Devuelve
 * seL4_NoError o el error de la primera escritura que falle.
 */
seL4_Error uart_init(seL4_X86_IOPort cap, uint16_t base);

/*
 * Espera LSR.THRE por sondeo y escribe c (D-63). Devuelve seL4_NoError o el
 * error de la lectura de LSR o de la escritura, sin reintentar.
 */
seL4_Error uart_putc(seL4_X86_IOPort cap, uint16_t base, uint8_t c);

#endif
