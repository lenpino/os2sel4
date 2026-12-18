/* H10ANOD.EXE (Spec H10, H10a): imports H10AAUS.DLL, which no volume has. */

#include "s0.h"

ULONG __syscall H10AAusente(void);

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    (void)e;
    return H10AAusente();
}
