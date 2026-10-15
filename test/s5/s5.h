/*
 * Constantes compartidas por s5test y s5probe (Spec S5, "Pruebas").
 */

#pragma once

#include <stdint.h>

/* Objeto que s5test mapea con memctl.map y llena por la ventana de carga. */
#define S5_OBJ_DIR 0x10000u
#define S5_OBJ_SIZE 0x3000u

/* Patrón de la palabra i del objeto. */
#define S5_PATRON(i) (0xC0DE0000u ^ ((uint32_t)(i) * 0x9E3779B9u))
