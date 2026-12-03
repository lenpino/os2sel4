/*
 * ESINIT.EXE (Spec H7b, review of ES before R4): imports ESINI.DLL, whose
 * INITINSTANCE routine leaves ES with a selector that cannot be written. If
 * DOS_TRAMPOLINE reaches the entry of the EXE, it writes whether that ES
 * arrived unchanged and ends with 0.
 */

#include "s0.h"

ULONG __syscall EsiniFun(void);
extern ULONG es_entrada;
extern USHORT leer_cs(void);
#pragma aux leer_cs = "mov ax, cs" value [ax] modify exact [ax];

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    (void)e;
    s0_ini("ESINIT");
    s0_dec("arranque", "dll", EsiniFun());
    s0_dec("arranque", "es_es_cs", es_entrada == leer_cs());
    return 0;
}
