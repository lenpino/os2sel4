/*
 * EXEPACK.EXE (Spec S0, group E; D-44, D-48). Dual. The same program runs
 * uncompressed (EXEPACK.EXE, built in the container), with EXEPACK:1
 * (EXEPK1.EXE) and with EXEPACK:2 (EXEPK2.EXE), both made on ArcaOS from
 * EXEPACK.EXE (procedure in README.md); the three must write the same
 * lines. Its initialized data (datos.asm, 16 KB) span four pages that
 * compress differently: zeros, a repeated pattern, a pseudo-random
 * sequence and a mix. Cases:
 *   paginaN   sum of the bytes, XOR of the doublewords and the first 8
 *             bytes of page N (0 to 3)
 *   total     sum of every byte
 */

#include "s0.h"

extern const UCHAR exepack_datos[4 * 4096];

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    static char caso[] = "pagina0";
    ULONG p, i, suma, x, total = 0;
    const UCHAR *d;

    (void)e;
    s0_ini("EXEPACK");
    for (p = 0; p < 4; p++) {
        d = exepack_datos + p * 4096;
        suma = 0;
        x = 0;
        for (i = 0; i < 4096; i++)
            suma += d[i];
        for (i = 0; i < 4096; i += 4)
            x ^= *(const ULONG *)(d + i);
        total += suma;
        caso[6] = (char)('0' + p);
        s0_hex(caso, "suma", suma);
        s0_hex(caso, "xor", x);
        s0_bytes(caso, "inicio", d, 8);
    }
    s0_hex("total", "suma", total);
    return 0;
}
