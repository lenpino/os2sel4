/*
 * SYSINFO.EXE (Spec S0, group B; D-153). Dual: imports DosWrite,
 * DosQuerySysInfo and DosExit. Cases:
 *   todo          DosQuerySysInfo(1, 26) with a 104-byte buffer
 *   qNN           every index on its own (1 to 26, 13 included)
 *   rango_A_B     invalid ranges: (0, 0), (0, 1), (27, 27), (1, 27), (5, 4)
 *   corto_A_B_N   buffer of N bytes, smaller than the range
 * The buffer is filled with 0xEE before every call, so that the words the
 * call does not write show as 0xEEEEEEEE.
 *
 * Variant Q31 (argument Q31; Spec S0, R7b; D-178): the indexes of level 4.5,
 * QSV_MAX = 31 in the bsedos.h of the Toolkit 4.5. Cases todo (1 to 31 at
 * once, fields q01 to q31 and w31, the word after them), q01 to q31 (every
 * index on its own) and rango_1_32 (one index past QSV_MAX). Without the
 * argument the output is the one of R3.
 */

#include "s0.h"

#define RELLENO 0xEEu

static ULONG buf[40];

static const char *nombre(const char *pre, ULONG a, ULONG b, ULONG n, int con_n)
{
    static char t[32];
    ULONG i = 0, v[3], k, j;
    char d[10];

    while (*pre)
        t[i++] = *pre++;
    v[0] = a;
    v[1] = b;
    v[2] = n;
    for (k = 0; k < (con_n ? 3u : 2u); k++) {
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

static APIRET pedir(ULONG a, ULONG b, ULONG cb)
{
    s0_llenar(buf, RELLENO, sizeof buf);
    return DosQuerySysInfo(a, b, buf, cb);
}

static void invalido(ULONG a, ULONG b)
{
    const char *c = nombre("rango", a, b, 0, 0);

    s0_dec(c, "apiret", pedir(a, b, sizeof buf));
    s0_hex(c, "w0", buf[0]);
}

static void corto(ULONG a, ULONG b, ULONG cb)
{
    const char *c = nombre("corto", a, b, cb, 1);
    ULONG n = b - a + 1;

    s0_dec(c, "apiret", pedir(a, b, cb));
    s0_hex(c, "w0", buf[0]);
    s0_hex(c, "wult", buf[n - 1]);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    static char campo[] = "q00";
    ULONG i;
    APIRET rc;

    s0_ini("SYSINFO");
#ifdef SYSINFO_Q31
    /* SYSINFQ.EXE (Spec S9, R7): always the variant Q31, for a startup list without arguments (D-169). */
    (void)e;
    if (1) {
#else
    if (s0_es(s0_args(e->linea), "Q31")) {
#endif
        rc = pedir(1, 31, 31 * 4);
        s0_dec("todo", "apiret", rc);
        for (i = 1; i <= 31; i++) {
            campo[1] = (char)('0' + i / 10);
            campo[2] = (char)('0' + i % 10);
            s0_dec("todo", campo, buf[i - 1]);
        }
        s0_hex("todo", "w31", buf[31]);
        for (i = 1; i <= 31; i++) {
            campo[1] = (char)('0' + i / 10);
            campo[2] = (char)('0' + i % 10);
            rc = pedir(i, i, 4);
            s0_dec(campo, "apiret", rc);
            s0_dec(campo, "valor", buf[0]);
            s0_hex(campo, "w1", buf[1]);
        }
        invalido(1, 32);
        return 0;
    }

    rc = pedir(1, 26, 26 * 4);
    s0_dec("todo", "apiret", rc);
    for (i = 1; i <= 26; i++) {
        campo[1] = (char)('0' + i / 10);
        campo[2] = (char)('0' + i % 10);
        s0_dec("todo", campo, buf[i - 1]);
    }
    s0_hex("todo", "w26", buf[26]);

    for (i = 1; i <= 26; i++) {
        campo[1] = (char)('0' + i / 10);
        campo[2] = (char)('0' + i % 10);
        rc = pedir(i, i, 4);
        s0_dec(campo, "apiret", rc);
        s0_dec(campo, "valor", buf[0]);
        s0_hex(campo, "w1", buf[1]);
    }

    invalido(0, 0);
    invalido(0, 1);
    invalido(27, 27);
    invalido(1, 27);
    invalido(5, 4);

    corto(1, 26, 100);
    corto(1, 1, 0);
    corto(1, 1, 3);
    corto(1, 2, 4);
    return 0;
}
