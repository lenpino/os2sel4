/*
 * 16550 UART (Spec S7; D-63, D-65; Spec SP, R5). Used by the console server
 * and the S3 console echo. The implementation is in arch/<arch>/, chosen by
 * CMake; on x86_64 it uses an I/O port cap.
 *
 * The functions only wrap seL4 invocations and return seL4_Error (precision
 * of D-182), so that the caller keeps the error number in its COM2 messages.
 */

#ifndef OS2SEL4_UART_H
#define OS2SEL4_UART_H

#include <stdint.h>
#include <sel4/sel4.h>

/* COM1 base (D-61): the I/O port on x86_64. */
#define UART_COM1 0x3F8

/*
 * A UART, built by the component with the cap and the base of its
 * configuration. Only arch/ interprets the fields: on x86_64, cap is the I/O
 * port cap (GEN_SLOT_IOPORT) and base the first I/O port of the UART.
 */
struct uart_dev {
    seL4_CPtr cap;
    uint64_t base;
};

/*
 * Programs the UART (D-65): interrupts disabled, 115200 baud (divisor 1),
 * 8N1, FIFO enabled and cleared, DTR and RTS. Returns seL4_NoError or the
 * error of the first write that fails.
 */
seL4_Error uart_init(const struct uart_dev *dev);

/*
 * Waits for LSR.THRE by polling and writes c (D-63). Returns seL4_NoError or
 * the error of the LSR read or of the write, without retrying.
 */
seL4_Error uart_putc(const struct uart_dev *dev, uint8_t c);

#endif
