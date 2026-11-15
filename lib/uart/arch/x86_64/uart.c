/*
 * 16550 UART with an I/O port cap on x86_64 (Spec S7; D-63, D-65; Spec SP,
 * R5). See uart.h. Registers, bits and divisor are the 16550 ones, not OS/2
 * compatibility data.
 */

#include "uart.h"

/* Register offsets from the base. */
#define REG_THR 0   /* transmit (DLAB = 0) */
#define REG_DLL 0   /* divisor, low byte (DLAB = 1) */
#define REG_IER 1   /* interrupt enable (DLAB = 0) */
#define REG_DLM 1   /* divisor, high byte (DLAB = 1) */
#define REG_FCR 2   /* FIFO control */
#define REG_LCR 3   /* line control */
#define REG_MCR 4   /* modem control */
#define REG_LSR 5   /* line status */

#define LCR_8N1 0x03        /* 8 bits, no parity, 1 stop bit */
#define LCR_DLAB 0x80       /* divisor access */
#define FCR_FIFO 0x07       /* FIFO enabled, receive and transmit cleared */
#define MCR_DTR_RTS 0x03
#define MCR_OUT2 0x08       /* gates the interrupt line on the PC */
#define IER_RDA 0x01        /* received data available */
#define LSR_THRE 0x20       /* transmit holding register empty */
#define DIVISOR_115200 1

seL4_Error uart_init(const struct uart_dev *dev)
{
    static const struct { uint8_t reg, val; } pasos[] = {
        { REG_IER, 0 },
        { REG_LCR, LCR_DLAB },
        { REG_DLL, DIVISOR_115200 & 0xFF },
        { REG_DLM, DIVISOR_115200 >> 8 },
        { REG_LCR, LCR_8N1 },
        { REG_FCR, FCR_FIFO },
        { REG_MCR, MCR_DTR_RTS },
    };

    for (unsigned i = 0; i < sizeof pasos / sizeof pasos[0]; i++) {
        seL4_Error err = seL4_X86_IOPort_Out8(dev->cap, dev->base + pasos[i].reg, pasos[i].val);

        if (err != seL4_NoError)
            return err;
    }
    return seL4_NoError;
}

seL4_Error uart_leer(const struct uart_dev *dev, uint32_t reg, uint8_t *v)
{
    seL4_X86_IOPort_In8_t r = seL4_X86_IOPort_In8(dev->cap, dev->base + reg);

    *v = (uint8_t)r.result;
    return r.error;
}

seL4_Error uart_escribir_thr(const struct uart_dev *dev, uint8_t c)
{
    return seL4_X86_IOPort_Out8(dev->cap, dev->base + REG_THR, c);
}

seL4_Error uart_rx_activar(const struct uart_dev *dev)
{
    seL4_Error err = seL4_X86_IOPort_Out8(dev->cap, dev->base + REG_MCR, MCR_DTR_RTS | MCR_OUT2);

    return err != seL4_NoError ? err : seL4_X86_IOPort_Out8(dev->cap, dev->base + REG_IER, IER_RDA);
}

seL4_Error uart_putc(const struct uart_dev *dev, uint8_t c)
{
    seL4_X86_IOPort_In8_t lsr;

    do {
        lsr = seL4_X86_IOPort_In8(dev->cap, dev->base + REG_LSR);
        if (lsr.error != seL4_NoError)
            return lsr.error;
    } while ((lsr.result & LSR_THRE) == 0);
    return seL4_X86_IOPort_Out8(dev->cap, dev->base + REG_THR, c);
}
