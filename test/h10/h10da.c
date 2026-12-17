/*
 * H10DA.DLL (Spec H10, R1, item 3g): the module of H10DLL.EXE, built twice
 * with H10DA_ID 1 (G1) and 2 (G2). Ordinal 1 returns H10DA_ID. No entry
 * routine.
 */

typedef unsigned long ULONG;

ULONG __syscall H10DaId(void)
{
    return H10DA_ID;
}
