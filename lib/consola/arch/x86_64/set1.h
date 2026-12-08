/*
 * Translator of PS/2 scan codes, set 1, US layout (Spec H8, R4; D-309, D-316,
 * D-317): pure C, no device. The i8042 backend of console gives it every
 * byte of the keyboard; it keeps the shift keys and the toggles and returns
 * the neutral events of the closed list of D-309 (2), which console puts in
 * the queue of the session with textses_tecla_poner.
 *
 * Sources (docs/fuentes.md):
 *  - Bytes: «Scancodes del set 1» (IBM PS/2 Hardware Interface Technical
 *    Reference, 1988): make code, break = make | 0x80, prefix 0xE0, the
 *    fake shifts E0 2A / E0 AA / E0 36 / E0 B6, and Pause as E1 1D 45 E1 9D
 *    C5. Only to decode the physical key.
 *  - Values of the event: chChar, chScan and the extended mark (fbStatus
 *    0x42) from ArcaOS (R1 of H8, section 8; D-309, 5), Ctrl+c by D-316, and
 *    the printable characters with the scan codes of «Scan codes de ASCII
 *    imprimible en ArcaOS» (the same ones the terminal translator of
 *    lib/textses uses). fsState is computed from the current state of the
 *    shift keys and the toggles (D-316), with the KBDSTF_* bits of
 *    «Constantes de estado de KBD».
 *
 * PC-specific data (set 1 of the 8042 with translation): it lives in arch/
 * (D-143, D-181).
 */

#pragma once

#include <stdint.h>

#include "textses.h"

struct set1 {
    uint8_t e0;                 /* the previous byte was 0xE0 */
    uint8_t e1;                 /* bytes of the Pause sequence still to drop */
    uint8_t shift_izq, shift_der, ctrl_izq, ctrl_der, alt_izq, alt_der;
    uint8_t bloq_abajo, insert_abajo;   /* held: a typematic repeat does not toggle again */
    uint8_t bloq_mayus, insert;         /* toggles: KBDSTF_CAPSLOCK_ON and KBDSTF_INSERT_ON */
    uint32_t descartadas;       /* key presses outside the closed list */
    uint32_t bytes;             /* bytes of the keyboard given to the translator */
    uint32_t aux;               /* bytes of the auxiliary device, dropped */
};

void set1_init(struct set1 *t);

/*
 * One byte of the keyboard at time ms. 1 and the event in *ev if the byte
 * completes the press of a key of the closed list; 0 otherwise (a prefix, a
 * release, a shift key or a toggle, or a key outside the list, which is
 * counted in descartadas).
 */
int set1_byte(struct set1 *t, uint8_t b, uint64_t ms, struct textses_tecla *ev);

/*
 * One read of the 8042 controller: the status register (port 0x64) and the
 * byte of the output buffer (port 0x60), read while bit 0 of the status was
 * 1. With bit 5 of the status set the byte comes from the auxiliary device
 * (docs/fuentes.md, «Controlador de teclado i8042»): it is dropped and
 * counted in aux, without commands to that device (spec, «Lo que fija R1
 * para R3 y R4»). Otherwise it goes to set1_byte.
 */
int set1_leido(struct set1 *t, uint8_t estado, uint8_t dato, uint64_t ms, struct textses_tecla *ev);

/* fsState of the current state (KBDSTF_* bits). */
uint16_t set1_estado(const struct set1 *t);
