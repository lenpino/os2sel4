/*
 * CODEPAGE.EXE (Spec S0, group B; D-46, D-153). Dual: imports DosWrite,
 * DosQuerySysInfo, DosExit, DosQueryCp and DosQueryDBCSEnv. Cases:
 *   cp_N          DosQueryCp with a buffer of N bytes (0, 2, 4, 8, 12, 64):
 *                 APIRET, length returned and the first 20 bytes
 *   dbcs_P_N      DosQueryDBCSEnv with code page P (0, 437, 850, 932, 1208,
 *                 9999), country 0 and a buffer of N bytes (2, 16)
 *   pais_C        DosQueryDBCSEnv with country C (0, 1, 999), code page 0
 *                 and a buffer of 16 bytes
 * Buffers are filled with 0xEE before every call, so that the bytes written
 * are visible.
 */

#include "s0.h"

#define RELLENO 0xEEu

static UCHAR buf[64];

static const char *nombre(const char *pre, ULONG a, ULONG b, int con_b)
{
    static char t[32];
    ULONG i = 0, v[2], k, j;
    char d[10];

    while (*pre)
        t[i++] = *pre++;
    v[0] = a;
    v[1] = b;
    for (k = 0; k < (con_b ? 2u : 1u); k++) {
        t[i++] = '_';
        j = 0;
        do {
            d[j++] = (char)('0' + v[k] % 10);
            v[k] /= 10;
        } while (v[k]);
        while (j)
            t[i++] = d[--j];
    }
    t[i] = 0;
    return t;
}

static void cp(ULONG cb)
{
    const char *c = nombre("cp", cb, 0, 0);
    ULONG n = 0xEEEEEEEEu;
    APIRET rc;

    s0_llenar(buf, RELLENO, sizeof buf);
    rc = DosQueryCp(cb, (ULONG *)buf, &n);
    s0_dec(c, "apiret", rc);
    s0_hex(c, "largo", n);
    s0_bytes(c, "bytes", buf, 20);
}

static void dbcs(const char *c, ULONG pais, ULONG pagina, ULONG cb)
{
    COUNTRYCODE cc;
    APIRET rc;

    cc.country = pais;
    cc.codepage = pagina;
    s0_llenar(buf, RELLENO, sizeof buf);
    rc = DosQueryDBCSEnv(cb, &cc, (char *)buf);
    s0_dec(c, "apiret", rc);
    s0_bytes(c, "bytes", buf, 20);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    static const ULONG cbs[] = { 0, 2, 4, 8, 12, 64 };
    static const ULONG paginas[] = { 0, 437, 850, 932, 1208, 9999 };
    static const ULONG paises[] = { 0, 1, 999 };
    ULONG i;

    (void)e;
    s0_ini("CODEPAGE");
    for (i = 0; i < 6; i++)
        cp(cbs[i]);
    for (i = 0; i < 6; i++) {
        dbcs(nombre("dbcs", paginas[i], 2, 1), 0, paginas[i], 2);
        dbcs(nombre("dbcs", paginas[i], 16, 1), 0, paginas[i], 16);
    }
    for (i = 0; i < 3; i++)
        dbcs(nombre("pais", paises[i], 0, 0), paises[i], 0, 16);
    return 0;
}
