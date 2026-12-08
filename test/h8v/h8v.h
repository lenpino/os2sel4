/*
 * Constants shared by h8vtest and its native process (Spec H8, R3).
 */

#pragma once

#define H8V_HANDLE_CONSOLA 1u     /* installed by h8vtest: the console object */
#define H8V_DIR_FALLO 0x1000u     /* unmapped: the fault that ends the process */

/* The key that scripts/h8v_qemu.py sends on COM1 after checking a case. */
#define H8V_SIGUE 'g'
