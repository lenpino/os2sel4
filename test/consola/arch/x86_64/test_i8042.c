/*
 * Host test of BUG-016 (maintenance after H9; Spec H8, R4): the state that
 * text.key_status returns in an image with PS/2 is the current state of the
 * set 1 translator of servers/console/arch/x86_64/i8042.c, as KbdGetStatus
 * reads it in KBDINFO.fsState, not 0. The scenario of the card: Shift held,
 * Caps Lock and Insert toggled, read between key presses.
 *
 * The backend is the real i8042.c, with a fake port read (fake/sel4/sel4.h;
 * this directory is an arch zone of D-143, like the code it tests):
 * port 0x64 answers «output buffer full» while bytes are queued, and port
 * 0x60 gives the next byte.
 */

#include <stdio.h>
#include <string.h>

#include "i8042.h"
#include "prueba.h"
#include "sel4/sel4.h"

int prueba_fallas;
int prueba_checks;

/* fsState bits (docs/fuentes.md, «KBDINFO»; lib/consola/arch/x86_64/set1.c). */
#define LEFTSHIFT 0x0002u
#define CAPSLOCK_ON 0x0040u
#define INSERT_ON 0x0080u

static uint8_t queue[16];
static unsigned queued, taken, events;

seL4_X86_IOPort_In8_t seL4_X86_IOPort_In8(seL4_CPtr cap, uint16_t port)
{
    seL4_X86_IOPort_In8_t r = { seL4_NoError, 0 };

    (void)cap;
    if (port == 0x64u)
        r.result = taken < queued ? 0x01u : 0x00u;   /* bit 0: output buffer full; bit 5 clear */
    else if (taken < queued)
        r.result = queue[taken++];
    return r;
}

void consola_entrada_tecla(const struct consola *c, const struct textses_tecla *t)
{
    (void)c;
    (void)t;
    events++;
}

/* Gives the backend the bytes of one interrupt. */
static void keyboard(const uint8_t *bytes, unsigned n)
{
    memcpy(queue, bytes, n);
    queued = n;
    taken = 0;
    i8042_drenar(1);
    CHECK_EQ(taken, n);
}

static void state_between_key_presses(void)
{
    static const uint8_t shift_down[] = { 0x2A };
    static const uint8_t caps_lock[] = { 0x3A, 0xBA };
    static const uint8_t insert[] = { 0xE0, 0x52, 0xE0, 0xD2 };
    static const uint8_t shift_up[] = { 0xAA };

    i8042_init(0);
    CHECK_EQ(i8042_estado(), 0);
    keyboard(insert, sizeof insert);   /* before Shift: a shifted Insert is outside the list */
    CHECK_EQ(i8042_estado(), INSERT_ON);
    keyboard(caps_lock, sizeof caps_lock);
    CHECK_EQ(i8042_estado(), CAPSLOCK_ON | INSERT_ON);
    keyboard(shift_down, sizeof shift_down);
    CHECK_EQ(i8042_estado(), LEFTSHIFT | CAPSLOCK_ON | INSERT_ON);
    keyboard(shift_up, sizeof shift_up);
    CHECK_EQ(i8042_estado(), CAPSLOCK_ON | INSERT_ON);
    /* Only the Insert press is a key event (D-309); the state changes are not. */
    CHECK_EQ(events, 1);
}

int main(void)
{
    state_between_key_presses();
    printf("%d comprobaciones, %d fallas\n", prueba_checks, prueba_fallas);
    return prueba_fallas != 0;
}
