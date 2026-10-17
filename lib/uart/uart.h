/*
 * 16550 UART with an I/O port cap (Spec S7; D-63, D-65). Used by the console
 * server and the S3 console echo.
 */

#ifndef OS2SEL4_UART_H
#define OS2SEL4_UART_H

#include <stdint.h>
#include <sel4/sel4.h>

/* COM1 base port (D-61). */
#define UART_COM1 0x3F8

/*
 * Programs the UART at base (D-65): interrupts disabled, 115200 baud
 * (divisor 1), 8N1, FIFO enabled and cleared, DTR and RTS. Returns
 * seL4_NoError or the error of the first write that fails.
 */
seL4_Error uart_init(seL4_X86_IOPort cap, uint16_t base);

/*
 * Waits for LSR.THRE by polling and writes c (D-63). Returns seL4_NoError or
 * the error of the LSR read or of the write, without retrying.
 */
seL4_Error uart_putc(seL4_X86_IOPort cap, uint16_t base, uint8_t c);

#endif
