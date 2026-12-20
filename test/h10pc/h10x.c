/*
 * H10MI.EXE, H10XD.EXE, H10XI.EXE, H10XC.EXE, H10XS.EXE and H10XJ.EXE (Spec
 * H10, ArcaOS session before H10c, items 2d and 2e): one source, linked with
 * a different import of H10Imp for each EXE (scripts/s0-build.sh):
 *   H10MI  H10MA.1   a static import of a DLL that exists
 *   H10XD  H10MZ.1   a DLL that no directory has
 *   H10XI  H10MA.99  an ordinal that H10MA does not export
 *   H10XC  H10MF.1   a DLL that exists and imports H10MZ.1
 *   H10XS  H10MS.1   a DLL that H10EXE2 keeps open for writing
 *   H10XJ  H10MJ.1   a DLL whose file is not an LX module
 * When it runs, it writes «S0 H10X.<case> id=» with the value of the import
 * and sleeps the milliseconds of its second argument:
 *   H10MI <case> <ms>
 */

#include "s0.h"

ULONG __syscall H10Imp(void);

static char caso[40];

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    const char *p = s0_args(e->linea);
    ULONG n = 0, ms = 0;
    while (*p && *p != ' ' && n < sizeof caso - 1)
        caso[n++] = *p++;
    caso[n] = 0;
    while (*p == ' ')
        p++;
    while (*p >= '0' && *p <= '9')
        ms = ms * 10 + (ULONG)(*p++ - '0');
    s0_nombre("H10X");
    s0_dec(caso, "id", H10Imp());
    if (ms != 0)
        DosSleep(ms);
    s0_dec(caso, "end", 7);
    return 7;
}
