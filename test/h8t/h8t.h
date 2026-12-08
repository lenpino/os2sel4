/*
 * Constants shared by h8ttest and its native process (Spec H8, R4).
 */

#pragma once

#define H8T_HANDLE_CONSOLA 1u     /* installed by h8ttest: the console object */
#define H8T_DIR_FALLO 0x1000u     /* unmapped: the fault that ends the process */

/* Keys that scripts/h8t_qemu.py sends with QMP send-key (its list TECLAS).
 * Both must change together. */
#define H8T_TECLAS 39u
