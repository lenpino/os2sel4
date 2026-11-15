/*
 * Receive path of the 16550 UART (Spec H6, R6; D-271, 6). See uart_rx.h.
 */

#include "uart_rx.h"

int uart_rx_drenar(uart_rx_leer leer, void *arg, uart_rx_entregar entregar, void *arg_entregar,
                   struct uart_rx_cont *c, uint8_t *lsr)
{
    uint8_t b[UART_RX_MAX_DRENAJE], v = 0;
    uint32_t n = 0;
    int fallo = 0;

    *lsr = 0;
    if (leer(arg, UART_RX_REG_LSR, &v) != 0) {
        c->fallas++;
        return -1;
    }
    for (;;) {
        /* Reading LSR clears its error bits: each read is counted once. */
        if (v & UART_RX_LSR_OE)
            c->desbordes++;
        if (v & UART_RX_LSR_ERR)
            c->errores++;
        *lsr = v;
        if ((v & UART_RX_LSR_DR) == 0 || n == UART_RX_MAX_DRENAJE)
            break;
        if (leer(arg, UART_RX_REG_RBR, &b[n]) != 0) {
            fallo = 1;
            break;
        }
        n++;
        if (leer(arg, UART_RX_REG_LSR, &v) != 0) {
            fallo = 1;
            break;
        }
    }
    if (fallo)
        c->fallas++;
    if (n == 0 && !fallo)
        c->vacias++;
    if (n > 0) {
        c->bytes += n;
        entregar(arg_entregar, b, n);
    }
    return fallo ? -1 : (int)n;
}
