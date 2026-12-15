/*
 * PS/2 keyboard backend of the console through the 8042 controller (Spec H8,
 * R4; D-309): the input contract of lib/consola. The IRQ 1 of the keyboard
 * arrives in the loop of console (the notification of servers.toml, as the
 * IRQ 4 of COM1); the bytes go to the set 1 translator
 * (lib/consola/arch/<arch>/set1.c) and its events to the queue of the
 * active session with consola_entrada_tecla.
 *
 * It sends no command to the controller nor to the keyboard: the
 * translation to set 1 and the interrupt of the keyboard are active at boot
 * in A and B (spec, «Lo que fija R1 para R3 y R4»). The implementation is in
 * arch/<arch>/i8042.c (D-181).
 */

#pragma once

#include <stdint.h>

#include "consola.h"

/* Counters of the backend; text.key_stats gives bytes, vacias and descartadas
 * in rx_bytes, irq_empty and seq_dropped, and console writes all of them on
 * COM2 («consola ps2 …»). */
struct i8042_cont {
    uint32_t bytes;         /* bytes of the keyboard */
    uint32_t aux;           /* bytes of the auxiliary device, dropped */
    uint32_t descartadas;   /* key presses outside the closed list */
    uint32_t vacias;        /* interrupts that found the output buffer empty */
    uint32_t fallas;        /* failed port reads */
};

/* The router that receives the events. */
void i8042_init(const struct consola *c);

/*
 * Reads the controller while its output buffer is full (at most 32 bytes per
 * call). irq is 1 for the first read after an interrupt: if the buffer is
 * empty then, the interrupt is counted in vacias.
 */
void i8042_drenar(int irq);

void i8042_contadores(struct i8042_cont *c);

/* The current state of the set 1 translator (KBDSTF_* bits, as fsState):
 * Shift, Ctrl and the toggles Caps Lock and Insert. text.key_status returns
 * it (BUG-016, maintenance after H9). */
uint16_t i8042_estado(void);
