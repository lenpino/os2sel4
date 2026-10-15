/*
 * UART 16550 con una cap de puertos E/S (Spec S7; D-63, D-65). Registros,
 * bits y divisor son del 16550, no datos de compatibilidad OS/2.
 */

#include "uart.h"

/* Desplazamientos de los registros respecto de la base. */
#define REG_THR 0   /* transmisión (DLAB = 0) */
#define REG_DLL 0   /* divisor, byte bajo (DLAB = 1) */
#define REG_IER 1   /* habilitación de interrupciones (DLAB = 0) */
#define REG_DLM 1   /* divisor, byte alto (DLAB = 1) */
#define REG_FCR 2   /* control de la FIFO */
#define REG_LCR 3   /* control de línea */
#define REG_MCR 4   /* control del módem */
#define REG_LSR 5   /* estado de línea */

#define LCR_8N1 0x03        /* 8 bits, sin paridad, 1 bit de parada */
#define LCR_DLAB 0x80       /* acceso al divisor */
#define FCR_FIFO 0x07       /* FIFO activada, recepción y transmisión vaciadas */
#define MCR_DTR_RTS 0x03
#define LSR_THRE 0x20       /* registro de transmisión vacío */
#define DIVISOR_115200 1

seL4_Error uart_init(seL4_X86_IOPort cap, uint16_t base)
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
        seL4_Error err = seL4_X86_IOPort_Out8(cap, base + pasos[i].reg, pasos[i].val);

        if (err != seL4_NoError)
            return err;
    }
    return seL4_NoError;
}

seL4_Error uart_putc(seL4_X86_IOPort cap, uint16_t base, uint8_t c)
{
    seL4_X86_IOPort_In8_t lsr;

    do {
        lsr = seL4_X86_IOPort_In8(cap, base + REG_LSR);
        if (lsr.error != seL4_NoError)
            return lsr.error;
    } while ((lsr.result & LSR_THRE) == 0);
    return seL4_X86_IOPort_Out8(cap, base + REG_THR, c);
}
