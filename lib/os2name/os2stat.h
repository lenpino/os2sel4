/*
 * The conversion of the neutral metadata of files (idl/core/files.toml) to
 * the formats of OS/2 (Spec SG, 4.2; D-352, 11): FDATE, FTIME and the
 * attribute bits of bsedos.h. The only module of the personality that knows
 * them, used by the searches (os2find.c, in os2) and by the queries
 * (guest/doscalls/fileman.c, in the program).
 *
 * Neutral code with no external symbols, also built by Open Watcom without
 * its runtime: a 64-bit value comes as two halves, and every operation has 32
 * bits. Formats, documented (docs/fuentes.md, row «Spec SG, R2: formats of
 * level 1»): FDATE has the day in bits 0 to 4, the month in 5 to 8 and the
 * years from 1980 in 9 to 15; FTIME, units of 2 s in bits 0 to 4, minutes in
 * 5 to 10 and hours in 11 to 15.
 */

#pragma once

#include <stdint.h>

/* FILE_READONLY to FILE_ARCHIVED (bsedos.h). */
#define OS2STAT_READONLY 0x01u
#define OS2STAT_HIDDEN 0x02u
#define OS2STAT_SYSTEM 0x04u
#define OS2STAT_DIRECTORY 0x10u
#define OS2STAT_ARCHIVED 0x20u

/* The neutral attributes (GEN_FILES_ATTR_*) as those of OS/2. */
uint32_t os2stat_attrs(uint32_t neutral);

/*
 * A neutral time, hi and lo of its 64 bits, as FTIME in the high 16 bits and
 * FDATE in the low 16, the order of the structures of OS/2. 0, no date and no
 * time, if known is 0 (the volume does not keep it) or the date is outside
 * 1980 to 2107. The seconds are rounded down to a multiple of 2.
 */
uint32_t os2stat_time(uint32_t known, uint32_t hi, uint32_t lo);

/* The inverse of os2stat_attrs (Spec SG, R3), in *neutral. 0, and nothing written, with a bit that is not one of them. */
int os2stat_neutral_attrs(uint32_t a, uint32_t *neutral);

/*
 * The inverse of os2stat_time (Spec SG, R3): FDATE and FTIME, not both 0, as a
 * neutral time in the two halves *hi and *lo. The month 0 and the day 0 are 1,
 * so a time without a date is of 1 January 1980 [OBS]; and a day that its
 * month does not have goes on into the next month, because the neutral time is a
 * count (a declared difference of Spec SG, 4.8). 0, and nothing written,
 * with a month over 12, an hour over 23, a minute over 59 or a unit of
 * seconds over 29 [OBS 13, 25, 61 and 62 s; INF the values between].
 */
int os2stat_neutral_time(uint32_t date, uint32_t time, uint32_t *hi, uint32_t *lo);

/* A 64-bit size as the 32-bit field of level 1: 0xFFFFFFFF if it does not fit [INF]. */
uint32_t os2stat_size(uint32_t hi, uint32_t lo);
