/*
 * XCTERMD.DLL (Spec H7b, R3): its TERMINSTANCE routine writes what thread 1
 * has when it is restarted for the exit routines (D-250): the TID and whether
 * fs:[0] is END_OF_CHAIN. OBS for a routine of DosExitList (EXCEPCIONES LISTA);
 * INF for TERMINSTANCE. XCTERM.EXE ends in three ways with a handler
 * registered in thread 1. The entry is that of DLLTERM
 * (test/s0/dllterm/dtent.asm).
 */

#include "s0.h"

ULONG __syscall DtEntrada(const ULONG *b)
{
    if (b[11] == 1) {   /* [ESP+8]: termination */
        s0_nombre("XCTERM");
        s0_dec("term", "tid", *(ULONG *)s0_fs(0x0C));
        s0_dec("term", "fs0_fin", s0_fs(0) == 0xFFFFFFFFu);
    }
    return 1;
}

ULONG __syscall XctermFun(void)
{
    return 1;
}
