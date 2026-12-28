/* The neutral metadata of files in the formats of OS/2 (Spec SG, R2). See os2stat.h. */

#include "gen_files_const.h"
#include "os2stat.h"

#define NS_PER_UNIT 2000000000u    /* the unit of FTIME: 2 s */
#define UNITS_PER_DAY 43200u
#define DAYS_1970_TO_1980 3652u
#define LAST_YEAR 127u             /* 2107: 7 bits from 1980 */

uint32_t os2stat_attrs(uint32_t a)
{
    return (a & GEN_FILES_ATTR_READ_ONLY ? OS2STAT_READONLY : 0) | (a & GEN_FILES_ATTR_HIDDEN ? OS2STAT_HIDDEN : 0) |
           (a & GEN_FILES_ATTR_SYSTEM ? OS2STAT_SYSTEM : 0) |
           (a & GEN_FILES_ATTR_DIRECTORY ? OS2STAT_DIRECTORY : 0) |
           (a & GEN_FILES_ATTR_ARCHIVE ? OS2STAT_ARCHIVED : 0);
}

/* 1 if 1980 + y is a leap year; y is at most LAST_YEAR, so 2100 is the only exception. */
static uint32_t leap(uint32_t y)
{
    return y % 4u == 0 && y != 120u;
}

static uint32_t month_days(uint32_t m, uint32_t y)
{
    if (m == 2u)
        return 28u + leap(y);
    return m == 4u || m == 6u || m == 9u || m == 11u ? 30u : 31u;
}

uint32_t os2stat_time(uint32_t known, uint32_t hi, uint32_t lo)
{
    uint32_t units = 0, i, days, y, m;

    if (!known || hi >= NS_PER_UNIT)   /* the quotient would not fit in 32 bits; long after 2107 */
        return 0;
    /* units = (hi:lo) / NS_PER_UNIT, one bit at a time; hi is the remainder, always under 2^31. */
    for (i = 0; i < 32u; i++) {
        hi = (hi << 1) | (lo >> 31);
        lo <<= 1;
        units <<= 1;
        if (hi >= NS_PER_UNIT) {
            hi -= NS_PER_UNIT;
            units |= 1u;
        }
    }
    days = units / UNITS_PER_DAY;
    units %= UNITS_PER_DAY;
    if (days < DAYS_1970_TO_1980)
        return 0;
    days -= DAYS_1970_TO_1980;
    for (y = 0; y <= LAST_YEAR && days >= 365u + leap(y); y++)
        days -= 365u + leap(y);
    if (y > LAST_YEAR)
        return 0;
    for (m = 1; days >= month_days(m, y); m++)
        days -= month_days(m, y);
    return ((units / 1800u) << 27) | ((units / 30u % 60u) << 21) | ((units % 30u) << 16) | (y << 9) | (m << 5) |
           (days + 1u);
}

uint32_t os2stat_size(uint32_t hi, uint32_t lo)
{
    return hi != 0 ? 0xFFFFFFFFu : lo;
}
