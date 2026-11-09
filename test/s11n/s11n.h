/*
 * Constants shared by s11ntest and its native processes (Spec S11; D-101,
 * D-222).
 */

#pragma once

#define S11N_HANDLE_SINK 3u       /* installed by s11ntest */
#define S11N_NATIVO 0x0000005000000000ull
#define S11N_DIR_FALLO 0x1000u      /* unmapped: the fault that ends a process */
#define S11N_PROT_RW 0x3u
#define S11N_EXACT 0x1u
#define S11N_COMMIT 0x2u
/* Actions of io.seek of sink (test/s11/README.md). */
#define S11N_CTL_RESET 0
#define S11N_CTL_SUMA 2
#define S11N_CTL_SUMA_SI 3
