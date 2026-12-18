/*
 * H10AUNO.EXE (Spec H10, H10a): a program of E: that imports H10ADLL.DLL,
 * which the loader finds in E: through LIBPATH (D-343, 7): the DLL exists
 * only in E:, so its value proves where it came from. It writes that value
 * and its own module name (DosQueryModuleName). DosQueryModuleHandle is not
 * implemented yet (a provisional entry of N4), so the name of the DLL is not
 * asked.
 */

#include "s0.h"

ULONG __syscall H10ADllId(void);

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    char nombre[64];

    s0_nombre("H10A");
    s0_hex("uno", "dll", H10ADllId());
    s0_llenar(nombre, 0, sizeof nombre);
    s0_dec("uno", "modulo_rc", DosQueryModuleName(e->hmod, sizeof nombre, nombre));
    s0_texto("uno", "modulo", nombre, sizeof nombre - 1);
    return 0;
}
