/*
 * Receive path of the 16550 UART (Spec H6, R6; D-271, 6): the single drain
 * function, used by the interrupt (IRQ 4) and by the wait of the transmitter,
 * with the same counters, in the single thread of the server. Neutral C: no
 * seL4 and no OS/2 header; the registers are read through a callback, so the
 * host tests give a simulated UART. Registers and bits are the 16550 ones,
 * not OS/2 compatibility data.
 */

#pragma once

#include <stdint.h>

/* Register offsets and line status bits used by the drain. */
#define UART_RX_REG_RBR 0u
#define UART_RX_REG_LSR 5u
#define UART_RX_LSR_DR 0x01u      /* data ready */
#define UART_RX_LSR_OE 0x02u      /* overrun error */
#define UART_RX_LSR_ERR 0x1Cu     /* parity, framing and break */
#define UART_RX_LSR_THRE 0x20u    /* transmit holding register empty */

/* Bytes read in one drain at most: a stuck data-ready bit cannot hold the
 * server (not observed: a choice of os2sel4, four times the FIFO of 16). */
#define UART_RX_MAX_DRENAJE 64u

/* Reads register reg into *v; 0 on success, another value on failure. */
typedef int (*uart_rx_leer)(void *arg, uint32_t reg, uint8_t *v);
/* Receives the bytes of one drain. */
typedef void (*uart_rx_entregar)(void *arg, const uint8_t *p, uint32_t n);

/* Counters of the receive path (D-271, 6, C: no loss goes unnoticed). */
struct uart_rx_cont {
    uint32_t bytes;        /* bytes received */
    uint32_t desbordes;    /* LSR.OE seen: bytes lost in the UART */
    uint32_t errores;      /* parity, framing or break */
    uint32_t vacias;       /* drains that found the FIFO empty (an IRQ with nothing) */
    uint32_t fallas;       /* failed register reads */
};

/*
 * Empties the receive FIFO: reads LSR, counts its errors, and while data is
 * ready reads RBR, up to UART_RX_MAX_DRENAJE bytes, which go to entregar in
 * one call. *lsr gets the last LSR read (for the wait of the transmitter).
 * Returns the bytes delivered, or -1 if a read failed (counted). An empty
 * FIFO returns 0 and counts it, without error.
 */
int uart_rx_drenar(uart_rx_leer leer, void *arg, uart_rx_entregar entregar, void *arg_entregar,
                   struct uart_rx_cont *c, uint8_t *lsr);

/* Reads the clock: 0 and *ns (nanoseconds) on success, another value on failure. */
typedef int (*uart_tx_reloj)(void *arg, uint64_t *ns);

/* End of the wait of the transmitter. */
enum uart_tx_fin {
    UART_TX_LISTO = 0,       /* LSR.THRE is set: the next byte can be written */
    UART_TX_AGOTADA,         /* the limit passed with THRE clear */
    UART_TX_FALLA_UART,      /* a register read failed (counted by the drain) */
    UART_TX_FALLA_RELOJ,     /* the clock failed: the wait ends, without waiting more */
};

/*
 * Waits for LSR.THRE (Spec H6, R6; D-271, 6), draining the receive FIFO
 * meanwhile with uart_rx_drenar, at most limite_ns from the first reading of
 * the clock. The wait is bounded whatever the clock does (BUG-009): a failed
 * reading ends it with UART_TX_FALLA_RELOJ, and an instant of 0 is a valid
 * start.
 */
enum uart_tx_fin uart_tx_esperar(uart_rx_leer leer, void *arg, uart_rx_entregar entregar, void *arg_entregar,
                                 struct uart_rx_cont *c, uart_tx_reloj reloj, void *arg_reloj, uint64_t limite_ns);
