/*
 * Translator of PS/2 scan codes, set 1, US layout (Spec H8, R4). See set1.h.
 */

#include "set1.h"

/* KBDSTF_* of bsesub.h (docs/fuentes.md, «Constantes de estado de KBD»). */
#define KBDSTF_RIGHTSHIFT 0x0001u
#define KBDSTF_LEFTSHIFT 0x0002u
#define KBDSTF_CONTROL 0x0004u
#define KBDSTF_CAPSLOCK_ON 0x0040u
#define KBDSTF_INSERT_ON 0x0080u
#define KBDSTF_LEFTCONTROL 0x0100u
#define KBDSTF_RIGHTCONTROL 0x0400u

/* Set 1 (docs/fuentes.md, «Scancodes del set 1»). */
#define PREFIJO_E0 0xE0u
#define PREFIJO_E1 0xE1u
#define PAUSA_RESTO 5u          /* E1 1D 45 E1 9D C5: five bytes after the first E1 */
#define LIBERACION 0x80u
#define SC_ESC 0x01u
#define SC_RETROCESO 0x0Eu
#define SC_TAB 0x0Fu
#define SC_INTRO 0x1Cu
#define SC_CTRL 0x1Du
#define SC_SHIFT_IZQ 0x2Au
#define SC_SHIFT_DER 0x36u
#define SC_ALT 0x38u
#define SC_BLOQ_MAYUS 0x3Au
#define SC_F1 0x3Bu
#define SC_F10 0x44u
#define SC_F11 0x57u
#define SC_F12 0x58u
#define SC_INSERT 0x52u

/* chScan of F11 and F12 in ArcaOS (R1 of H8, section 8): not the physical code. */
#define CHSCAN_F11 0x85u
#define CHSCAN_F12 0x86u

/*
 * US layout by make code: the character without and with Shift. The keys and
 * their codes are those of the figures «101-Key Keyboard», «U.S. English
 * Keyboard» and «Keyboard Scan Codes, Set 1»; the chScan of each character is
 * the make code, as ArcaOS gives it («Scan codes de ASCII imprimible en
 * ArcaOS»). The host test checks this table against the terminal translator
 * of lib/textses, character by character.
 */
static const struct {
    uint8_t normal, mayus;
} us[0x3A] = {
    [0x02] = { '1', '!' }, [0x03] = { '2', '@' }, [0x04] = { '3', '#' }, [0x05] = { '4', '$' },
    [0x06] = { '5', '%' }, [0x07] = { '6', '^' }, [0x08] = { '7', '&' }, [0x09] = { '8', '*' },
    [0x0A] = { '9', '(' }, [0x0B] = { '0', ')' }, [0x0C] = { '-', '_' }, [0x0D] = { '=', '+' },
    [0x10] = { 'q', 'Q' }, [0x11] = { 'w', 'W' }, [0x12] = { 'e', 'E' }, [0x13] = { 'r', 'R' },
    [0x14] = { 't', 'T' }, [0x15] = { 'y', 'Y' }, [0x16] = { 'u', 'U' }, [0x17] = { 'i', 'I' },
    [0x18] = { 'o', 'O' }, [0x19] = { 'p', 'P' }, [0x1A] = { '[', '{' }, [0x1B] = { ']', '}' },
    [0x1E] = { 'a', 'A' }, [0x1F] = { 's', 'S' }, [0x20] = { 'd', 'D' }, [0x21] = { 'f', 'F' },
    [0x22] = { 'g', 'G' }, [0x23] = { 'h', 'H' }, [0x24] = { 'j', 'J' }, [0x25] = { 'k', 'K' },
    [0x26] = { 'l', 'L' }, [0x27] = { ';', ':' }, [0x28] = { '\'', '"' }, [0x29] = { '`', '~' },
    [0x2B] = { '\\', '|' }, [0x2C] = { 'z', 'Z' }, [0x2D] = { 'x', 'X' }, [0x2E] = { 'c', 'C' },
    [0x2F] = { 'v', 'V' }, [0x30] = { 'b', 'B' }, [0x31] = { 'n', 'N' }, [0x32] = { 'm', 'M' },
    [0x33] = { ',', '<' }, [0x34] = { '.', '>' }, [0x35] = { '/', '?' }, [0x39] = { ' ', ' ' },
};

/* The editing keys and the arrows with prefix E0: chChar 0xE0 and the make
 * code as chScan (R1 of H8, section 8; decision 7 of H6). */
static int edicion(uint8_t sc)
{
    switch (sc) {
    case 0x47: case 0x4F: case 0x49: case 0x51: case SC_INSERT: case 0x53:   /* Home, End, PgUp, PgDn, Ins, Del */
    case 0x48: case 0x50: case 0x4B: case 0x4D:                              /* arrows */
        return 1;
    default:
        return 0;
    }
}

void set1_init(struct set1 *t)
{
    *t = (struct set1){ 0 };
}

uint16_t set1_estado(const struct set1 *t)
{
    uint16_t e = 0;

    if (t->shift_der)
        e |= KBDSTF_RIGHTSHIFT;
    if (t->shift_izq)
        e |= KBDSTF_LEFTSHIFT;
    if (t->ctrl_izq || t->ctrl_der)
        e |= KBDSTF_CONTROL;
    if (t->bloq_mayus)
        e |= KBDSTF_CAPSLOCK_ON;
    if (t->insert)
        e |= KBDSTF_INSERT_ON;
    if (t->ctrl_izq)
        e |= KBDSTF_LEFTCONTROL;
    if (t->ctrl_der)
        e |= KBDSTF_RIGHTCONTROL;
    return e;
}

static int evento(const struct set1 *t, uint8_t c, uint8_t scan, uint8_t no_caracter, uint64_t ms,
                  struct textses_tecla *ev)
{
    ev->caracter = c;
    ev->scan = scan;
    ev->no_caracter = no_caracter;
    ev->estado = set1_estado(t);
    ev->tiempo = ms;
    return 1;
}

static int fuera(struct set1 *t)
{
    t->descartadas++;
    return 0;
}

/* Status register of the 8042: bit 5, the output buffer holds a byte of the
 * auxiliary device (docs/fuentes.md, «Controlador de teclado i8042»). */
#define ESTADO_AUX 0x20u

int set1_leido(struct set1 *t, uint8_t estado, uint8_t dato, uint64_t ms, struct textses_tecla *ev)
{
    if (estado & ESTADO_AUX) {
        t->aux++;
        return 0;
    }
    t->bytes++;
    return set1_byte(t, dato, ms, ev);
}

int set1_byte(struct set1 *t, uint8_t b, uint64_t ms, struct textses_tecla *ev)
{
    uint8_t e0 = t->e0, sc = b & (uint8_t)~LIBERACION, suelta = (b & LIBERACION) != 0;
    int shift = t->shift_izq || t->shift_der, ctrl = t->ctrl_izq || t->ctrl_der;

    if (t->e1 > 0) {                       /* the rest of Pause */
        t->e1--;
        return 0;
    }
    if (b == PREFIJO_E1) {                 /* Pause: outside the list */
        t->e1 = PAUSA_RESTO;
        t->e0 = 0;
        return fuera(t);
    }
    if (b == PREFIJO_E0) {
        t->e0 = 1;
        return 0;
    }
    t->e0 = 0;

    /* Shift keys and toggles. */
    if (sc == SC_SHIFT_IZQ || sc == SC_SHIFT_DER) {
        if (!e0)                           /* E0 2A, E0 AA, E0 36, E0 B6: fake shifts, dropped */
            *(sc == SC_SHIFT_IZQ ? &t->shift_izq : &t->shift_der) = !suelta;
        return 0;
    }
    if (sc == SC_CTRL) {
        *(e0 ? &t->ctrl_der : &t->ctrl_izq) = !suelta;
        return 0;
    }
    if (sc == SC_ALT) {
        *(e0 ? &t->alt_der : &t->alt_izq) = !suelta;
        return 0;
    }
    if (sc == SC_BLOQ_MAYUS && !e0) {
        if (!suelta && !t->bloq_abajo)
            t->bloq_mayus ^= 1u;
        t->bloq_abajo = !suelta;
        return 0;
    }
    if (suelta) {
        if (e0 && sc == SC_INSERT)
            t->insert_abajo = 0;
        return 0;
    }

    /* A press. Alt, AltGr and their combinations are outside the list. */
    if (t->alt_izq || t->alt_der)
        return fuera(t);
    if (e0) {
        if (!edicion(sc) || shift || ctrl)  /* keypad Enter and /, and shifted edit keys: not observed */
            return fuera(t);
        if (sc == SC_INSERT && !t->insert_abajo) {
            t->insert ^= 1u;               /* KBDSTF_INSERT_ON before its own event (R1, section 8) */
            t->insert_abajo = 1;
        }
        return evento(t, 0xE0, sc, 1, ms, ev);
    }
    if (sc == SC_ESC || sc == SC_INTRO || sc == SC_RETROCESO || sc == SC_TAB) {
        static const uint8_t car[] = { [SC_ESC] = 0x1B, [SC_RETROCESO] = 0x08, [SC_TAB] = 0x09, [SC_INTRO] = 0x0D };

        if (shift || ctrl)                 /* not observed */
            return fuera(t);
        return evento(t, car[sc], sc, 0, ms, ev);
    }
    if ((sc >= SC_F1 && sc <= SC_F10) || sc == SC_F11 || sc == SC_F12) {
        if (shift || ctrl)                 /* Shift+F and Ctrl+F: not observed */
            return fuera(t);
        return evento(t, 0, sc == SC_F11 ? CHSCAN_F11 : sc == SC_F12 ? CHSCAN_F12 : sc, 1, ms, ev);
    }
    if (sc < sizeof us / sizeof us[0] && us[sc].normal != 0) {
        uint8_t c = us[sc].normal;
        int letra = c >= 'a' && c <= 'z';

        if (ctrl)                          /* Ctrl+letter: its position in the alphabet (D-316) */
            return letra ? evento(t, (uint8_t)(c - 'a' + 1), sc, 0, ms, ev) : fuera(t);
        if (shift)
            c = us[sc].mayus;
        if (letra && t->bloq_mayus)        /* Caps Lock inverts the case of a letter only */
            c = (uint8_t)(c >= 'a' ? c - 'a' + 'A' : c - 'A' + 'a');
        return evento(t, c, sc, 0, ms, ev);
    }
    return fuera(t);                       /* keypad, Num Lock, Scroll Lock, unknown codes */
}
