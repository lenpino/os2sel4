/*
 * Common declarations of the probes of the ArcaOS session before H10c (Spec
 * H10, «ArcaOS session before H10c (consolidated list)»). They extend
 * test/h10/h10.h, which stays unchanged, like test/h10/h10.c, so that no
 * binary of out/s0/h10/ changes (D-293). Signatures, ordinals and constants:
 * docs/fuentes.md, the rows cited by h10.h and s0.h, and the row
 * «Pre-H10c session: DosMove».
 */
#ifndef H10PC_H
#define H10PC_H

#include "h10.h"

/* Row «Pre-H10c session: DosMove»: bsedos.h, lines 1630-1715; ordinal 271. */
APIRET __syscall DosMove(const char *pszOld, const char *pszNew);

#define NEWHANDLE 0xFFFFFFFFu
#define OPEN_RW_DENYNONE (OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE)
#define OPEN_R_DENYNONE (OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY)
#define OPEN_R_DENYWRITE (OPEN_SHARE_DENYWRITE | OPEN_ACCESS_READONLY)
#define OPEN_RW_DENYWRITE (OPEN_SHARE_DENYWRITE | OPEN_ACCESS_READWRITE)

/* --- Helpers (h10pc.c) ------------------------------------------------------ */

/* Builds the argument block «prog\0args\0\0» into out (at most max bytes). */
void __syscall pc_args(char *out, ULONG max, const char *prog, const char *args);
/* Size of the pObjname buffers given to pc_exec. */
#define PC_FAIL 128u
/* DosExecPgm of exe with the arguments args (pc_args, with the program name
 * «exe»). The PC_FAIL bytes of fail are filled with '#' and a final zero
 * before the call, so that what DosExecPgm writes beyond cbfail shows; only
 * cbfail is passed as cbObjname. RESULTCODES are set to NADA first. */
APIRET __syscall pc_exec(ULONG flags, const char *exe, const char *args, RESULTCODES *r, char *fail,
                         ULONG cbfail);
/* «<case> <field>_rc=» of DosOpen(name, mode) with OPEN_IF_EXISTS, the handle
 * closed at once. Returns the APIRET. */
APIRET __syscall pc_open(const char *caso, const char *campo, const char *name, ULONG mode);
/* Writes a line made of a and b on the screen (handle 2). */
void __syscall pc_screen2(const char *a, const char *b);
/* Unsigned decimal of v into a static buffer (one of four in turn). */
const char * __syscall pc_dec(ULONG v);

#endif
