/*
 * Host tests of lib/guestmem (Spec S4, R2; D-86): ranges at the page edge,
 * 32-bit overflow, n = 0 and pages without the write bit. The window is a
 * 256 KB buffer (addresses 0 to 0x3FFFF): ASan detects any access outside
 * it, so an invalid range that touched the window would make the test fail.
 */

#include <stdlib.h>
#include <string.h>

#include "guestmem.h"
#include "os2sel4_boot.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

#define VENTANA 0x40000u

static uint8_t *ventana;
static uint8_t mapa[OS2SEL4_PAGE_MAP_SIZE];

#define RO OS2SEL4_PAGE_COMMITTED
#define RW (OS2SEL4_PAGE_COMMITTED | OS2SEL4_PAGE_WRITABLE)

static void marcar(uint32_t pag, uint32_t bits)
{
    mapa[pag / 4] = (uint8_t)((mapa[pag / 4] & ~(3u << (pag % 4 * 2))) | bits << (pag % 4 * 2));
}

/* Pages 0x10 (RW), 0x11 (RO), 0x12 not committed, 0x13 (RW) and the last one of the space (RO). */
static void preparar(void)
{
    memset(mapa, 0, sizeof mapa);
    memset(ventana, 0xAA, VENTANA);
    marcar(0x10, RW);
    marcar(0x11, RO);
    marcar(0x13, RW);
    marcar(0xFFFFF, RO);
    guestmem_bases(ventana, mapa);
}

static void formato_del_mapa(void)
{
    preparar();
    CHECK_EQ(OS2SEL4_PAGE_BITS(mapa, 0x10), RW);
    CHECK_EQ(OS2SEL4_PAGE_BITS(mapa, 0x11), RO);
    CHECK_EQ(OS2SEL4_PAGE_BITS(mapa, 0x12), 0);
    CHECK_EQ(mapa[4], 0xC7);           /* pages 0x10 to 0x13 from bit 0: 11, 01, 00, 11 */
    CHECK_EQ(mapa[4] >> 6, 3);
    CHECK_EQ(OS2SEL4_PAGE_BITS(mapa, 0xFFFFF), RO);
    CHECK_EQ(mapa[sizeof mapa - 1], 0x40);
}

static void tamano_cero(void)
{
    preparar();
    CHECK_EQ(gen_guest_check(0, 0, 0), 0);
    CHECK_EQ(gen_guest_check(0x12000, 0, 1), 0);
    CHECK_EQ(gen_guest_check(0xFFFFFFFFu, 0, 1), 0);
    CHECK_EQ(gen_guest_read(0xFFFFFFFFu, NULL, 0), 0);
    CHECK_EQ(gen_guest_write(0x12000, NULL, 0), 0);
}

static void borde_de_pagina(void)
{
    preparar();
    /* Inside a page and right up to its end. */
    CHECK_EQ(gen_guest_check(0x10000, 0x1000, 1), 0);
    CHECK_EQ(gen_guest_check(0x10FFC, 4, 1), 0);
    /* Crosses into a read-only page: read yes, write no. */
    CHECK_EQ(gen_guest_check(0x10FFC, 8, 0), 0);
    CHECK_EQ(gen_guest_check(0x10FFC, 8, 1), 1);
    CHECK_EQ(gen_guest_check(0x11000, 1, 1), 1);
    /* Last byte of 0x11 and first of 0x12, not committed. */
    CHECK_EQ(gen_guest_check(0x11FFF, 1, 0), 0);
    CHECK_EQ(gen_guest_check(0x11FFF, 2, 0), 1);
    CHECK_EQ(gen_guest_check(0x12000, 1, 0), 1);
    /* A hole in the middle invalidates the whole range. */
    CHECK_EQ(gen_guest_check(0x10000, 0x4000, 0), 1);
    CHECK_EQ(gen_guest_check(0x13000, 0x1000, 1), 0);
    CHECK_EQ(gen_guest_check(0x13000, 0x1001, 1), 1);
    /* Page 0 and below 0x10000: not committed. */
    CHECK_EQ(gen_guest_check(0, 4, 0), 1);
}

static void desborde_de_32_bits(void)
{
    preparar();
    CHECK_EQ(gen_guest_check(0xFFFFF000u, 0x1000, 0), 0);
    CHECK_EQ(gen_guest_check(0xFFFFFFFFu, 1, 0), 0);
    CHECK_EQ(gen_guest_check(0xFFFFFFFFu, 2, 0), 1);
    CHECK_EQ(gen_guest_check(0xFFFFF000u, 0x1001, 0), 1);
    CHECK_EQ(gen_guest_check(0x10000, 0xFFFFFFFFu, 0), 1);
    CHECK_EQ(gen_guest_check(1, 0xFFFFFFFFu, 0), 1);
    CHECK_EQ(gen_guest_check(0xFFFFF000u, 0x1000, 1), 1);   /* read-only */
}

static void lectura_y_escritura(void)
{
    uint8_t buf[8] = { 1, 2, 3, 4, 5, 6, 7, 8 }, otro[8];
    unsigned i;

    preparar();
    CHECK_EQ(gen_guest_write(0x10FFC, buf, 4), 0);
    CHECK_EQ(memcmp(ventana + 0x10FFC, buf, 4), 0);
    CHECK_EQ(ventana[0x11000], 0xAA);
    memset(otro, 0, sizeof otro);
    CHECK_EQ(gen_guest_read(0x10FFC, otro, 8), 0);
    CHECK_EQ(memcmp(otro, buf, 4), 0);
    CHECK_EQ(otro[4], 0xAA);
    /* An invalid write touches nothing, not even the valid part of the range. */
    CHECK_EQ(gen_guest_write(0x10FFC, buf, 8), 1);
    CHECK_EQ(ventana[0x11000], 0xAA);
    CHECK_EQ(gen_guest_write(0x11FFC, buf, 8), 1);
    for (i = 0; i < 4; i++)
        CHECK_EQ(ventana[0x11FFC + i], 0xAA);
    /* An invalid read does not write the destination buffer. */
    memset(otro, 0x55, sizeof otro);
    CHECK_EQ(gen_guest_read(0x11FFC, otro, 8), 1);
    CHECK_EQ(otro[0], 0x55);
}

/* Invalid ranges outside the buffer: if the window were touched, ASan detects it. */
static void sin_tocar_fuera_de_rango(void)
{
    uint8_t buf[16] = { 0 };

    preparar();
    CHECK_EQ(gen_guest_read(0x80000000u, buf, sizeof buf), 1);
    CHECK_EQ(gen_guest_write(0x80000000u, buf, sizeof buf), 1);
    CHECK_EQ(gen_guest_read(0xFFFFFFF8u, buf, sizeof buf), 1);
    CHECK_EQ(gen_guest_write(0xFFFFF000u, buf, sizeof buf), 1);
}

int main(void)
{
    ventana = malloc(VENTANA);
    if (ventana == NULL)
        return 2;
    PRUEBA(formato_del_mapa);
    PRUEBA(tamano_cero);
    PRUEBA(borde_de_pagina);
    PRUEBA(desborde_de_32_bits);
    PRUEBA(lectura_y_escritura);
    PRUEBA(sin_tocar_fuera_de_rango);
    free(ventana);
    return PRUEBA_FIN();
}
