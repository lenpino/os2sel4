/*
 * Constants shared by s5test and s5probe (Spec S5, "Pruebas").
 */

#pragma once

#include <stdint.h>

/* Object that s5test maps with memctl.map and fills through the load window. */
#define S5_OBJ_DIR 0x10000u
#define S5_OBJ_SIZE 0x3000u

/* Pattern of word i of the object. */
#define S5_PATRON(i) (0xC0DE0000u ^ ((uint32_t)(i) * 0x9E3779B9u))
