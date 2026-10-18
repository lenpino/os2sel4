/*
 * Template of an S0 probe written in C (Spec S0, R1). Copy this directory
 * to test/s0/<probe>/, rename the file, add the probe to scripts/s0-build.sh
 * and to S0.CMD, and declare its imports in its README (S0, R8).
 *
 * Rules (D-158, D-162): write only with the s0_* functions (DosWrite to
 * handle 1, or 2 where the spec says so); never read or dump code or data
 * memory of OS/2; import only APIs with a row in docs/fuentes.md, and in a
 * dual probe only what it observes.
 */

#include "s0.h"

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG v[1];
    APIRET rc;

    s0_ini("PLANTILLA");
    rc = DosQuerySysInfo(10, 10, v, sizeof v);
    s0_dec("pagina", "apiret", rc);
    s0_dec("pagina", "valor", v[0]);
    s0_texto("args", "texto", s0_args(e->linea), 64);
    return 0;
}
