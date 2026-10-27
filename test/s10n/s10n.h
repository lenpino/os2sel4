/*
 * Constants shared by s10ntest and its native processes (Spec S10).
 */

#pragma once

/* vm and vmctl (Spec S8, «Memoria»). */
#define S10N_PROT_R 0x1u
#define S10N_PROT_W 0x2u
#define S10N_EXACT 0x1u
#define S10N_COMMIT 0x2u
#define S10N_NATIVO 0x0000005000000000ull
