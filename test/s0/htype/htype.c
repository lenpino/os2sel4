/*
 * HTYPE.EXE (Spec S0, group B; D-60, D-126). Dual on the console: imports
 * DosWrite, DosQuerySysInfo, DosExit and DosQueryHType. DosQueryHType on
 * handles 0, 1 and 2: APIRET, type and attribute word (0xEEEEEEEE where the
 * call does not write). The first argument is the handle the probe writes
 * to (1 by default): S0.CMD runs it twice with crossed redirection,
 * «HTYPE 2 2>file» (0 and 1 on the console) and «HTYPE 1 >file» (2 on the
 * console).
 */

#include "s0.h"

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    static char caso[] = "h0";
    const char *a = s0_args(e->linea);
    ULONG h, tipo, attr;
    APIRET rc;

    if (s0_es(a, "2"))
        s0_salida(2);
    s0_ini("HTYPE");
    for (h = 0; h < 3; h++) {
        caso[1] = (char)('0' + h);
        tipo = attr = 0xEEEEEEEEu;
        rc = DosQueryHType(h, &tipo, &attr);
        s0_dec(caso, "apiret", rc);
        s0_hex(caso, "tipo", tipo);
        s0_hex(caso, "attr", attr);
    }
    return 0;
}
