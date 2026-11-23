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

enum uart_tx_fin uart_tx_esperar(uart_rx_leer leer, void *arg, uart_rx_entregar entregar, void *arg_entregar,
                                 struct uart_rx_cont *c, uart_tx_reloj reloj, void *arg_reloj, uint64_t limite_ns)
{
    uint64_t t0 = 0, t = 0;
    uint8_t lsr = 0;
    int iniciada = 0;   /* «not started» is not the instant 0 (BUG-009) */

    for (;;) {
        if (uart_rx_drenar(leer, arg, entregar, arg_entregar, c, &lsr) < 0)
            return UART_TX_FALLA_UART;
        if (lsr & UART_RX_LSR_THRE)
            return UART_TX_LISTO;
        /* A failed reading, or one before the start, ends the wait: without
         * a clock the limit cannot be known. */
        if (reloj(arg_reloj, &t) != 0 || (iniciada && t < t0))
            return UART_TX_FALLA_RELOJ;
        if (!iniciada) {
            t0 = t;
            iniciada = 1;
        } else if (t - t0 > limite_ns) {
            return UART_TX_AGOTADA;
        }
    }
}
