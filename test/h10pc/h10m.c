/*
 * H10MA.DLL to H10ME.DLL, H10MS.DLL and H10MJ.DLL (Spec H10, ArcaOS session
 * before H10c, items 2d and 2e): the modules of H10MOD.EXE and H10EXE2.EXE.
 * Each module name is used by one group of cases only, so that a module that
 * a case leaves loaded cannot change another case. Built with H10M_ID 1 or 2
 * (two builds of H10MB, H10MC and H10ME, in different directories).
 * Ordinal 1 returns H10M_ID; ordinal 2 counts its calls in the data of the
 * module (no shared objects, D-148: one copy per process) and returns the
 * new count. No entry routine.
 */

typedef unsigned long ULONG;

static ULONG calls;

ULONG __syscall H10MId(void)
{
    return H10M_ID;
}

ULONG __syscall H10MCount(void)
{
    return ++calls;
}
