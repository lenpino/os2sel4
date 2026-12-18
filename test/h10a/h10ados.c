/*
 * H10ADOS.EXE (Spec H10, H10a): a second LX program of E:, different from
 * H10AUNO (no DLL of its own). It writes its module name and its arguments.
 */

#include "s0.h"

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    char nombre[64];

    s0_nombre("H10A");
    s0_llenar(nombre, 0, sizeof nombre);
    s0_dec("dos", "modulo_rc", DosQueryModuleName(e->hmod, sizeof nombre, nombre));
    s0_texto("dos", "modulo", nombre, sizeof nombre - 1);
    s0_texto("dos", "args", s0_args(e->linea), 60);
    return 0;
}
