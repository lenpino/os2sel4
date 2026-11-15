/*
 * Constants shared by h6stest and its native process (Spec H6, R5).
 */

#pragma once

#define H6S_HANDLE_CONSOLA 1u     /* installed by h6stest: the console object */
#define H6S_DIR_FALLO 0x1000u     /* unmapped: the fault that ends the process */

/* Load test of R6 (D-271, 7): letters 'a' + i % 26 and CR that
 * scripts/h6s_puente.py sends after «H6S carga humano listo» (one every
 * 100 ms) and «H6S carga linea listo» (at once). Same values there. */
#define H6S_CARGA_HUMANO 60u
#define H6S_CARGA_LINEA 2000u
