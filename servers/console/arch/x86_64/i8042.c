/*
 * PS/2 keyboard backend on x86_64 (Spec H8, R4; D-309). See i8042.h.
 *
 * Ports and bits from docs/fuentes.md, row «Controlador de teclado i8042»
 * (IBM PS/2 Hardware Interface Technical Reference, 1988): the status
 * register at 0x64 (bit 0, output buffer full; bit 5, the byte is of the
 * auxiliary device) and the data at 0x60, read only with bit 0 set. Reading
 * 0x60 clears bit 0. servers.toml gives console 0x60 and 0x64 as its third
 * and fourth ranges of ioports (GEN_SLOT_IOPORT_RANGE(2) and (3)) and the
 * IRQ 1 (pin 1 of the IOAPIC, without an override in the MADT of A and B).
 */

#include <sel4/sel4.h>

#include "clock.h"
#include "gen_cspace.h"
#include "i8042.h"
#include "set1.h"

#define PUERTO_DATOS 0x60u
#define PUERTO_ESTADO 0x64u
/* The ranges of ioports of 0x60 and 0x64: the third and fourth ones, after
 * COM1 and the CRT controller, unless the image says otherwise
 * (CONSOLA_RANGO_8042 is the one of 0x60; 0x64 follows it). */
#ifndef CONSOLA_RANGO_8042
#define CONSOLA_RANGO_8042 2
#endif
#define CAP_DATOS GEN_SLOT_IOPORT_RANGE(CONSOLA_RANGO_8042)
#define CAP_ESTADO GEN_SLOT_IOPORT_RANGE(CONSOLA_RANGO_8042 + 1)
#define ESTADO_LLENO 0x01u
#define MAX_POR_LLAMADA 32u

static const struct consola *consola;
static struct set1 traductor;
static uint32_t vacias, fallas;

static int leer(seL4_CPtr cap, uint16_t puerto, uint8_t *v)
{
    seL4_X86_IOPort_In8_t r = seL4_X86_IOPort_In8(cap, puerto);

    if (r.error != seL4_NoError) {
        fallas++;
        return 1;
    }
    *v = (uint8_t)r.result;
    return 0;
}

void i8042_init(const struct consola *c)
{
    consola = c;
    set1_init(&traductor);
}

void i8042_drenar(int irq)
{
    uint32_t n;

    for (n = 0; n < MAX_POR_LLAMADA; n++) {
        struct textses_tecla ev;
        os_instant_t t = os_instant(0);
        uint8_t estado, dato;

        if (leer(CAP_ESTADO, PUERTO_ESTADO, &estado) || !(estado & ESTADO_LLENO))
            break;
        if (leer(CAP_DATOS, PUERTO_DATOS, &dato))
            break;
        clock_now(&t);
        if (set1_leido(&traductor, estado, dato, clock_ms_count(t), &ev))
            consola_entrada_tecla(consola, &ev);
    }
    if (irq && n == 0)
        vacias++;   /* seen in A and B in R1: tolerated and counted */
}

void i8042_contadores(struct i8042_cont *c)
{
    c->bytes = traductor.bytes;
    c->aux = traductor.aux;
    c->descartadas = traductor.descartadas;
    c->vacias = vacias;
    c->fallas = fallas;
}
