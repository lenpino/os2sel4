/*
 * Pruebas en el host de lib/guestmem (Spec S4, R2; D-86): rangos en el borde
 * de página, desborde de 32 bits, n = 0 y páginas sin el bit de escritura. La
 * ventana es un búfer de 256 KB (direcciones 0 a 0x3FFFF): ASan detecta
 * cualquier acceso fuera de él, de modo que un rango inválido que tocara la
 * ventana haría fallar la prueba.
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

/* Páginas 0x10 (RW), 0x11 (RO), 0x12 sin comprometer, 0x13 (RW) y la última del espacio (RO). */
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
    CHECK_EQ(mapa[4], 0xC7);           /* páginas 0x10 a 0x13 desde el bit 0: 11, 01, 00, 11 */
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
    /* Dentro de una página y justo hasta su final. */
    CHECK_EQ(gen_guest_check(0x10000, 0x1000, 1), 0);
    CHECK_EQ(gen_guest_check(0x10FFC, 4, 1), 0);
    /* Cruza a una página de solo lectura: lectura sí, escritura no. */
    CHECK_EQ(gen_guest_check(0x10FFC, 8, 0), 0);
    CHECK_EQ(gen_guest_check(0x10FFC, 8, 1), 1);
    CHECK_EQ(gen_guest_check(0x11000, 1, 1), 1);
    /* Último byte de la 0x11 y primero de la 0x12, sin comprometer. */
    CHECK_EQ(gen_guest_check(0x11FFF, 1, 0), 0);
    CHECK_EQ(gen_guest_check(0x11FFF, 2, 0), 1);
    CHECK_EQ(gen_guest_check(0x12000, 1, 0), 1);
    /* Un hueco en medio invalida todo el rango. */
    CHECK_EQ(gen_guest_check(0x10000, 0x4000, 0), 1);
    CHECK_EQ(gen_guest_check(0x13000, 0x1000, 1), 0);
    CHECK_EQ(gen_guest_check(0x13000, 0x1001, 1), 1);
    /* Página 0 y bajo 0x10000: sin comprometer. */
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
    CHECK_EQ(gen_guest_check(0xFFFFF000u, 0x1000, 1), 1);   /* solo lectura */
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
    /* Una escritura inválida no toca nada, ni la parte válida del rango. */
    CHECK_EQ(gen_guest_write(0x10FFC, buf, 8), 1);
    CHECK_EQ(ventana[0x11000], 0xAA);
    CHECK_EQ(gen_guest_write(0x11FFC, buf, 8), 1);
    for (i = 0; i < 4; i++)
        CHECK_EQ(ventana[0x11FFC + i], 0xAA);
    /* Una lectura inválida no escribe el búfer de destino. */
    memset(otro, 0x55, sizeof otro);
    CHECK_EQ(gen_guest_read(0x11FFC, otro, 8), 1);
    CHECK_EQ(otro[0], 0x55);
}

/* Rangos inválidos fuera del búfer: si se tocara la ventana, ASan lo detecta. */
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
