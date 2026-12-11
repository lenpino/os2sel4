/*
 * Host test of test/h9b/h9bsha.c (Spec H9, «H9b», R1): the SHA-256 that
 * H9BOS2.EXE prints in the manifest.
 * - The examples of FIPS PUB 180-4 published by NIST: "abc", the 448-bit
 *   two-block message, one million 'a' and the empty message.
 * - The three known files of test/fixtures/h9/conocidos/, fed in pieces of
 *   the sizes that H9BOS2 reads (1, 63, 64, 65, 512, 2047, 2048, 2049, 4097
 *   and 65536 bytes): the digest must not depend on the piece size, and must
 *   equal the SHA-256 of the file computed with shasum.
 * Usage: test_h9bsha <directory of the known files>
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "h9bsha.h"

static int fallos;

static void hex(const unsigned char r[32], char out[65])
{
    static const char d[] = "0123456789abcdef";
    int i;

    for (i = 0; i < 32; i++) {
        out[2 * i] = d[r[i] >> 4];
        out[2 * i + 1] = d[r[i] & 0xF];
    }
    out[64] = 0;
}

static void comprobar(const char *caso, const unsigned char *datos, size_t n, size_t trozo,
                      const char *esperado)
{
    h9b_sha256 s;
    unsigned char r[32];
    char h[65];
    size_t i = 0;

    h9b_sha256_ini(&s);
    while (i < n) {
        size_t k = n - i < trozo ? n - i : trozo;
        h9b_sha256_agregar(&s, datos + i, (h9b_u32)k);
        i += k;
    }
    h9b_sha256_fin(&s, r);
    hex(r, h);
    if (strcmp(h, esperado) != 0) {
        printf("h9bsha: FALLA %s (trozo %zu): %s, esperado %s\n", caso, trozo, h, esperado);
        fallos++;
    }
}

static unsigned char *leer(const char *dir, const char *nombre, size_t *n)
{
    char ruta[1024];
    FILE *f;
    unsigned char *p;
    long t;

    snprintf(ruta, sizeof ruta, "%s/%s", dir, nombre);
    f = fopen(ruta, "rb");
    if (!f) {
        printf("h9bsha: FALLA no se pudo abrir %s\n", ruta);
        exit(1);
    }
    fseek(f, 0, SEEK_END);
    t = ftell(f);
    fseek(f, 0, SEEK_SET);
    p = malloc((size_t)t + 1);
    if (!p || fread(p, 1, (size_t)t, f) != (size_t)t) {
        printf("h9bsha: FALLA no se pudo leer %s\n", ruta);
        exit(1);
    }
    fclose(f);
    *n = (size_t)t;
    return p;
}

int main(int argc, char **argv)
{
    static const size_t trozos[] = { 1, 63, 64, 65, 512, 2047, 2048, 2049, 4097, 65536 };
    static const struct {
        const char *nombre, *sha;
    } conocidos[] = {
        { "H9A.TXT", "3642b2a9905cc9b5959f35d73f774b0f4d8fa0cc98e3feeebb9bfec990e52c95" },
        { "VARIOS.TXT", "71f275d611ecbfedeccb54e35bde42a132237852a5d40931535bbe9e2e57f521" },
        { "NOMBRE-LARGO-H9A.TXT", "d3745c2916f5dd83f28fbd037f858d69a7186484443e0ed22d782d5396d6a9af" },
    };
    const char *dos = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    unsigned char *millon;
    size_t i, j, n;

    if (argc != 2) {
        printf("uso: test_h9bsha <directorio de los archivos conocidos>\n");
        return 2;
    }

    /* FIPS PUB 180-4 examples (NIST, «SHA256.pdf», «SHA2_Additional.pdf»). */
    comprobar("abc", (const unsigned char *)"abc", 3, 64,
              "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    for (j = 0; j < sizeof trozos / sizeof trozos[0]; j++)
        comprobar("448 bits", (const unsigned char *)dos, strlen(dos), trozos[j],
                  "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    comprobar("vacio", (const unsigned char *)"", 0, 64,
              "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    millon = malloc(1000000);
    if (!millon)
        return 1;
    memset(millon, 'a', 1000000);
    comprobar("millon de a", millon, 1000000, 4097,
              "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    free(millon);

    for (i = 0; i < sizeof conocidos / sizeof conocidos[0]; i++) {
        unsigned char *p = leer(argv[1], conocidos[i].nombre, &n);
        for (j = 0; j < sizeof trozos / sizeof trozos[0]; j++)
            comprobar(conocidos[i].nombre, p, n, trozos[j], conocidos[i].sha);
        free(p);
    }

    if (fallos) {
        printf("h9bsha: %d fallos\n", fallos);
        return 1;
    }
    printf("h9bsha: ok, vectores de FIPS 180-4 y los 3 archivos conocidos en %zu tamaños de trozo\n",
           sizeof trozos / sizeof trozos[0]);
    return 0;
}
