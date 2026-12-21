/*
 * Declarations of the second round of probes before H10c (Spec H10, «ArcaOS
 * session before H10c»; report docs/investigacion/h10/2026-12-20-pre-h10c/,
 * sections 4.2, 5.2, 5.4, 6 and 8). They extend test/h10pc/h10pc.h, which
 * stays unchanged with test/h10pc/h10pc.c, so that no binary of the first
 * round changes. Signatures, ordinals and constants: docs/fuentes.md, row
 * «Pre-H10c session, second round: DosError and DosSetFileSize».
 */
#ifndef H10PC2_H
#define H10PC2_H

#include "h10pc.h"

/* bsedos.h, lines 2524-2587: DosError and its flags; ordinal 212. */
#define FERR_DISABLEHARDERR 0x00000000u
#define FERR_ENABLEHARDERR 0x00000001u
#define FERR_ENABLEEXCEPTION 0x00000000u
#define FERR_DISABLEEXCEPTION 0x00000002u
APIRET __syscall DosError(ULONG error);
/* bsedos.h, lines 1553-1629; ordinal 272. */
APIRET __syscall DosSetFileSize(ULONG hFile, ULONG cbSize);

#endif
