/*
 * Acceso validado a la memoria del invitado (Spec S4, "Acceso a la memoria
 * del invitado"; D-18, D-52, D-86, D-94). Implementa gen_guest_check,
 * gen_guest_read y gen_guest_write (gen_guest.h) sobre la ventana host y el
 * mapa de páginas de la tarea. C autónomo, sin seL4: se prueba en el host.
 *
 * Un rango [addr, addr + n) es válido si no pasa de 2^32 y todas sus páginas
 * están comprometidas (y son escribibles, si se escribe). n = 0 es válido.
 * La ventana solo se toca después de validar el rango completo.
 */

#pragma once

#include <stdint.h>

#include "gen_guest.h"

/*
 * Bases de la ventana host (4 GB) y del mapa de páginas (256 KB). Por omisión,
 * OS2SEL4_GUEST_WINDOW y OS2SEL4_PAGE_MAP; las pruebas en el host las
 * cambian por búferes propios.
 */
void guestmem_bases(uint8_t *ventana, const volatile uint8_t *mapa);
