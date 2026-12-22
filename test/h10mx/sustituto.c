/*
 * The substitutes of DosError and DosLoadModule in H10EXE3M.EXE, the build
 * of test/h10pc2/h10exe3.c for os2sel4 (test/h10mx/README.md). os2sel4 has
 * neither function, and h10exe3.c calls them only in its mode «a» (drive A:
 * without a diskette), which the image h10mx does not run. scripts/s0-build.sh
 * compiles h10exe3.c and this file with -dDosError=MxDosError and
 * -dDosLoadModule=MxDosLoadModule, so the binary loads without their
 * imports. They are never called; if they were, they would return 1
 * and touch nothing.
 */

#include "h10pc2.h"

APIRET __syscall DosError(ULONG error)
{
    (void)error;
    return 1;
}

APIRET __syscall DosLoadModule(char *obj, ULONG cb, const char *name, ULONG *hmod)
{
    (void)obj;
    (void)cb;
    (void)name;
    (void)hmod;
    return 1;
}
