/*
 * VGA text backend on x86_64 (Spec H8, R3; D-308). See vga.h.
 *
 * The values come from docs/fuentes.md, row «Registros VGA del modo de
 * texto» (IBM PS/2 Hardware Interface Technical Reference: Video Subsystems,
 * 1992), and from what R1 observed in A and B: text mode of 80 × 25 at
 * B8000, the CRT controller at 0x3D4 (address) and 0x3D5 (data) because bit
 * 0 of Miscellaneous Output is 1, and the cursor location in indexes 0x0E
 * (high byte) and 0x0F (low byte). That the location is row × 80 + column
 * with the start address at 0 is inferred (R1 checked it against the
 * screen). The backend does not change the mode, the cursor shape nor the
 * start address.
 *
 * servers.toml gives console the CRT controller ports as its second range of
 * ioports (GEN_SLOT_IOPORT_RANGE(1)) and the 32 KB at B8000 as
 * device_memory.
 */

#include <sel4/sel4.h>

#include "celdas.h"
#include "gen_cspace.h"
#include "kal42_boot.h"
#include "vga.h"

#define CRTC_INDICE 0x3D4u
#define CRTC_DATOS 0x3D5u
#define CRTC_CURSOR_ALTO 0x0Eu
#define CRTC_CURSOR_BAJO 0x0Fu
/* The range of ioports of the CRT controller: the second one, after COM1,
 * unless the image says otherwise (the interactive image of R5 has no COM1). */
#ifndef CONSOLA_RANGO_CRTC
#define CONSOLA_RANGO_CRTC 1
#endif
#define CAP_CRTC GEN_SLOT_IOPORT_RANGE(CONSOLA_RANGO_CRTC)

_Static_assert(TEXTSES_CELDAS * 2u <= GEN_DEVMEM_BYTES_CONSOLE, "the screen does not fit in device_memory");

static struct consola_celdas celdas;
uint32_t vga_celdas;

static int crtc(uint8_t indice, uint8_t valor)
{
    return seL4_X86_IOPort_Out8(CAP_CRTC, CRTC_INDICE, indice) != seL4_NoError ||
           seL4_X86_IOPort_Out8(CAP_CRTC, CRTC_DATOS, valor) != seL4_NoError;
}

static struct consola_res directo(void *ctx, struct textses *s, const uint8_t *p, uint32_t n, const char *donde)
{
    struct consola_res r = { n, 0 };

    (void)ctx;
    (void)s;
    (void)p;
    (void)donde;
    return r;
}

static struct consola_res dibujar(void *ctx, struct textses *s, const char *donde)
{
    struct consola_res r = { 0, 0 };
    uint32_t pos;

    (void)ctx;
    vga_celdas = consola_celdas_actualizar(&celdas, s, (volatile uint8_t *)KAL42_DEVMEM_BASE);
    r.enviados = vga_celdas * 2u;
    if (consola_celdas_cursor(&celdas, s, &pos) &&
        (crtc(CRTC_CURSOR_ALTO, (uint8_t)(pos >> 8)) || crtc(CRTC_CURSOR_BAJO, (uint8_t)pos))) {
        kal42_puts("consola: vga: puertos del CRTC fallidos en ");
        kal42_puts(donde);
        kal42_puts("\n");
        celdas.cursor = CONSOLA_CELDAS_CURSOR_DESCONOCIDO;   /* written again next time */
        r.falla = 1;
    }
    return r;
}

const struct consola_salida vga_salida = { 0, directo, dibujar };

void vga_init(void)
{
    consola_celdas_init(&celdas);
}
