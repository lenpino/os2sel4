/*
 * H10MF.DLL (Spec H10, ArcaOS session before H10c, item 2e): a DLL that
 * exists and imports H10MZ.1, which no directory has. Ordinal 1 calls it.
 */

typedef unsigned long ULONG;

ULONG __syscall H10MZId(void);

ULONG __syscall H10MFId(void)
{
    return H10MZId();
}
