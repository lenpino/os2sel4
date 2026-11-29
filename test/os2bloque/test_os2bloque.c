/*
 * Host tests of lib/os2bloque (Spec H7, R2; D-290, D-291; Spec H7, «Bloque
 * de DosExecPgm»): the layout of the block, every rule of the grammar at its
 * edge (the empty list, pArg = 0, a list that starts with an empty string,
 * the flag «pEnv given» and the parent's environment after the child's), the
 * reasons FALLA (no terminator before a page that cannot be read, an address
 * that wraps) and LARGO (the maximum and one byte more), the reads limited to
 * the maximum and page by page, the check of a block in the personality and
 * the search of PATH. The guest memory is simulated: RAM pages readable from
 * BASE to BASE + PAGINAS × 4 KB, nothing else.
 */

#include <stdlib.h>
#include <string.h>

#include "os2bloque.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

#define BASE 0x10000u
#define PAGINAS 8u
#define MAX 16384u   /* GEN_WINDOW_BYTES of the production images (D-253) */

static uint8_t ram[PAGINAS * OS2BLOQUE_PAGINA];
static uint8_t buf[MAX + 64];
static uint32_t largo;
static uint32_t leido_total, lecturas, mayor;
static int cruza_pagina;

/* The simulated gen_guest_read: only inside the RAM, and records what is read. */
static int leer(uint32_t addr, void *b, uint32_t n)
{
    lecturas++;
    leido_total += n;
    if (n > mayor)
        mayor = n;
    if (n != 0 && (addr / OS2BLOQUE_PAGINA) != ((addr + n - 1u) / OS2BLOQUE_PAGINA))
        cruza_pagina = 1;
    if (addr < BASE || addr - BASE > sizeof ram || n > sizeof ram - (addr - BASE))
        return -1;
    memcpy(b, ram + (addr - BASE), n);
    return 0;
}

/* Every address is readable (to test the wrap at 2^32); counts the reads. */
static int leer_todo(uint32_t addr, void *b, uint32_t n)
{
    (void)addr;
    lecturas++;
    memset(b, 'x', n);
    return 0;
}

/* Puts n bytes at addr of the RAM and returns addr. */
static uint32_t poner(uint32_t addr, const void *s, uint32_t n)
{
    memcpy(ram + (addr - BASE), s, n);
    return addr;
}

static enum os2bloque_motivo armar(uint32_t nombre, uint32_t arg, uint32_t env, uint32_t padre, uint32_t cap)
{
    largo = 0xFFFFFFFFu;
    leido_total = lecturas = mayor = 0;
    cruza_pagina = 0;
    memset(buf, 0xEE, sizeof buf);
    return os2bloque_armar(leer, nombre, arg, env, padre, buf, cap, &largo);
}

static int es(const uint8_t *b, uint32_t n, const char *s, uint32_t m)
{
    return n == m && memcmp(b, s, m) == 0;
}

static void formato(void)
{
    struct os2bloque x;
    uint32_t nombre = poner(BASE + 0x10, "HIJOS.EXE", 10);
    uint32_t arg = poner(BASE + 0x40, "HIJOS.EXE\0H X 42\0\0", 19);
    uint32_t env = poner(BASE + 0x80, "A=1\0B=2\0\0", 9);
    uint32_t padre = poner(BASE + 0xC0, "PATH=D:\\\0\0D:\\P.EXE", 19);   /* D-38: the path follows the list */
    static const char sin[] = "\0\0\0\0HIJOS.EXE\0HIJOS.EXE\0H X 42\0\0PATH=D:\\\0\0";
    static const char con[] = "\1\0\0\0HIJOS.EXE\0HIJOS.EXE\0H X 42\0\0A=1\0B=2\0\0PATH=D:\\\0\0";

    /* Without the flag: header, pName, pArg and the parent's environment. */
    CHECK_EQ(armar(nombre, arg, 0, padre, MAX), OS2BLOQUE_OK);
    CHECK(es(buf, largo, sin, sizeof sin - 1u));
    CHECK_EQ(os2bloque_leer(buf, largo, &x), 0);
    CHECK_EQ(x.env_dado, 0);
    CHECK(es(x.nombre, x.nombre_len, "HIJOS.EXE", 9));
    CHECK(es(x.arg, x.arg_len, "HIJOS.EXE\0H X 42\0\0", 18));
    CHECK(es(x.env, x.env_len, "PATH=D:\\\0\0", 10));   /* the child gets the parent's */
    CHECK(x.env == x.env_padre && x.env_len == x.env_padre_len);
    /* With the flag: the child's environment, then the parent's. */
    CHECK_EQ(armar(nombre, arg, env, padre, MAX), OS2BLOQUE_OK);
    CHECK(es(buf, largo, con, sizeof con - 1u));
    CHECK_EQ(os2bloque_leer(buf, largo, &x), 0);
    CHECK_EQ(x.env_dado, 1);
    CHECK(es(x.env, x.env_len, "A=1\0B=2\0\0", 9));
    CHECK(es(x.env_padre, x.env_padre_len, "PATH=D:\\\0\0", 10));
}

static void listas(void)
{
    struct os2bloque x;
    uint32_t nombre = poner(BASE + 0x200, "P.EXE", 6);
    uint32_t vacia = poner(BASE + 0x220, "\0\0Z", 3);
    uint32_t hueco = poner(BASE + 0x240, "\0A\0\0Z", 5);
    uint32_t padre = poner(BASE + 0x260, "\0\0", 2);
    uint8_t con_cero[64];
    uint32_t n_cero;

    /* pArg = 0 is the empty list: the same block as pArg -> «\0\0». */
    CHECK_EQ(armar(nombre, 0, 0, padre, MAX), OS2BLOQUE_OK);
    n_cero = largo;
    memcpy(con_cero, buf, largo);
    CHECK(es(buf, largo, "\0\0\0\0P.EXE\0\0\0\0\0", 14));
    CHECK_EQ(armar(nombre, vacia, 0, padre, MAX), OS2BLOQUE_OK);
    CHECK(largo == n_cero && memcmp(buf, con_cero, largo) == 0);
    CHECK_EQ(os2bloque_leer(buf, largo, &x), 0);
    CHECK_EQ(x.arg_len, 2);
    /* A list that starts with an empty string goes on to the next pair of zeros. */
    CHECK_EQ(armar(nombre, hueco, 0, padre, MAX), OS2BLOQUE_OK);
    CHECK_EQ(os2bloque_leer(buf, largo, &x), 0);
    CHECK(es(x.arg, x.arg_len, "\0A\0\0", 4));
    /* The empty environment of the parent, and no environment address (0). */
    CHECK_EQ(os2bloque_leer(buf, largo, &x), 0);
    CHECK_EQ(x.env_len, 2);
    CHECK_EQ(armar(nombre, 0, 0, 0, MAX), OS2BLOQUE_OK);
    CHECK(es(buf, largo, "\0\0\0\0P.EXE\0\0\0\0\0", 14));
    /* An empty pName is a single NUL. */
    CHECK_EQ(armar(poner(BASE + 0x280, "", 1), 0, 0, padre, MAX), OS2BLOQUE_OK);
    CHECK_EQ(os2bloque_leer(buf, largo, &x), 0);
    CHECK_EQ(x.nombre_len, 0);
}

static void falla(void)
{
    uint32_t fin = BASE + PAGINAS * OS2BLOQUE_PAGINA;
    uint32_t padre = poner(BASE + 0x300, "\0\0", 2);
    uint32_t nombre = poner(BASE + 0x320, "P.EXE", 6);

    /* No terminator before a page that cannot be read: in pName, pArg, pEnv and the parent's. */
    poner(fin - 3u, "ABC", 3);
    CHECK_EQ(armar(fin - 3u, 0, 0, padre, MAX), OS2BLOQUE_FALLA);
    poner(fin - 4u, "AB\0C", 4);
    CHECK_EQ(armar(nombre, fin - 4u, 0, padre, MAX), OS2BLOQUE_FALLA);
    CHECK_EQ(armar(nombre, 0, fin - 4u, padre, MAX), OS2BLOQUE_FALLA);
    CHECK_EQ(armar(nombre, 0, 0, fin - 4u, MAX), OS2BLOQUE_FALLA);
    /* The terminator in the last byte of the last readable page: no read beyond it. */
    poner(fin - 4u, "AB\0\0", 4);
    CHECK_EQ(armar(nombre, fin - 4u, 0, padre, MAX), OS2BLOQUE_OK);
    poner(fin - 3u, "AB\0", 3);
    CHECK_EQ(armar(fin - 3u, 0, 0, padre, MAX), OS2BLOQUE_OK);
    CHECK(!cruza_pagina);
    /* A pointer to a page that is not there, and pointers that wrap at 2^32. */
    CHECK_EQ(armar(BASE - 16u, 0, 0, padre, MAX), OS2BLOQUE_FALLA);
    CHECK_EQ(os2bloque_armar(leer_todo, 0xFFFFFFF0u, 0, 0, 0, buf, MAX, &largo), OS2BLOQUE_FALLA);
    CHECK_EQ(os2bloque_armar(leer_todo, 0x1000u, 0xFFFFFFF0u, 0, 0, buf, MAX, &largo), OS2BLOQUE_LARGO);
}

static void maximo(void)
{
    /* A pArg that leaves the block at exactly MAX bytes, and one byte more. */
    uint32_t nombre = poner(BASE + 0x400, "P.EXE", 6);   /* 4 + 6 = 10 bytes before pArg */
    uint32_t padre = poner(BASE + 0x420, "\0\0", 2);
    uint32_t arg = BASE + 0x1000u;
    uint32_t n = MAX - 10u - 2u;   /* pArg ends in its two zeros; the parent's list takes 2 */
    struct os2bloque x;

    memset(ram + (arg - BASE), 'a', n);
    ram[arg - BASE + n - 2u] = 0;
    ram[arg - BASE + n - 1u] = 0;
    CHECK_EQ(armar(nombre, arg, 0, padre, MAX), OS2BLOQUE_OK);
    CHECK_EQ(largo, MAX);
    CHECK_EQ(os2bloque_leer(buf, largo, &x), 0);
    CHECK(mayor <= OS2BLOQUE_PAGINA);   /* page by page, never past the maximum */
    CHECK(!cruza_pagina);
    CHECK(lecturas > 4u);
    CHECK_EQ(buf[MAX], 0xEE);   /* nothing written past the maximum */
    /* One byte more in pArg: LARGO, with no read past the maximum. */
    ram[arg - BASE + n - 2u] = 'a';
    ram[arg - BASE + n - 1u] = 0;
    ram[arg - BASE + n] = 0;
    CHECK_EQ(armar(nombre, arg, 0, padre, MAX), OS2BLOQUE_LARGO);
    CHECK(!cruza_pagina);
    CHECK_EQ(buf[MAX], 0xEE);   /* the reads stop at the maximum */
    /* The same over the parent's list: the 16 KB are for the whole block (D-291, 2). */
    CHECK_EQ(armar(nombre, 0, 0, arg, MAX), OS2BLOQUE_LARGO);
    ram[arg - BASE + n - 2u] = 0;
    CHECK_EQ(armar(nombre, 0, 0, arg, MAX), OS2BLOQUE_OK);
    /* The empty list as the last one, exactly at MAX: pArg of n bytes and no parent's environment. */
    CHECK_EQ(armar(nombre, arg, 0, 0, MAX), OS2BLOQUE_OK);
    CHECK_EQ(largo, MAX);
    CHECK_EQ(buf[MAX - 2u], 0);
    CHECK_EQ(buf[MAX - 1u], 0);
    CHECK_EQ(buf[MAX], 0xEE);
    CHECK_EQ(armar(nombre, arg, 0, 0, MAX - 1u), OS2BLOQUE_LARGO);
    /* A cap smaller than the header. */
    CHECK_EQ(armar(nombre, 0, 0, padre, 3), OS2BLOQUE_LARGO);
    CHECK_EQ(leido_total, 0);
}

static void lectura(void)
{
    struct os2bloque x;
    static const uint8_t bien[] = "\0\0\0\0P\0\0\0E=1\0\0";
    uint8_t b[32];

    CHECK_EQ(os2bloque_leer(bien, sizeof bien - 1u, &x), 0);
    /* Another bit in the header, a missing part, and bytes after the last part. */
    memcpy(b, bien, sizeof bien - 1u);
    b[0] = 2;
    CHECK_EQ(os2bloque_leer(b, sizeof bien - 1u, &x), -1);
    b[0] = 0;
    b[3] = 1;
    CHECK_EQ(os2bloque_leer(b, sizeof bien - 1u, &x), -1);
    CHECK_EQ(os2bloque_leer(bien, sizeof bien - 2u, &x), -1);
    memcpy(b, bien, sizeof bien - 1u);
    b[sizeof bien - 1u] = 'Z';
    CHECK_EQ(os2bloque_leer(b, sizeof bien, &x), -1);
    /* With the flag, both environments are needed. */
    memcpy(b, bien, sizeof bien - 1u);
    b[0] = 1;
    CHECK_EQ(os2bloque_leer(b, sizeof bien - 1u, &x), -1);
    CHECK_EQ(os2bloque_leer(bien, 3, &x), -1);
    CHECK_EQ(os2bloque_leer(bien, 4, &x), -1);
}

/*
 * Edges that the mutation showed without a test (Spec H7, R2, closing): a
 * wrap after a chunk of one byte, a stale zero of the buffer right after a
 * chunk (it is not a terminator read from the guest), and a block whose last
 * part has no terminator inside its n bytes (ASan sees a read of b[n]).
 */
static void bordes(void)
{
    struct os2bloque x;
    uint32_t fin = BASE + PAGINAS * OS2BLOQUE_PAGINA;
    uint8_t *b;

    /* pName at 0xFFFFFFFF: a chunk of one byte, then the address wraps; nothing is read past it. */
    lecturas = 0;
    CHECK_EQ(os2bloque_armar(leer_todo, 0xFFFFFFFFu, 0, 0, 0, buf, MAX, &largo), OS2BLOQUE_FALLA);
    CHECK_EQ(lecturas, 1);
    /* «abc» at the end of the RAM, no NUL, and the next page cannot be read; zeros after it in buf. */
    poner(fin - 3u, "abc", 3);
    memset(buf, 0, sizeof buf);
    CHECK_EQ(os2bloque_armar(leer, fin - 3u, 0, 0, 0, buf, MAX, &largo), OS2BLOQUE_FALLA);
    /* A block of exactly its n bytes, with pName not terminated. */
    b = malloc(9);
    CHECK(b != 0);
    if (b != 0) {
        memcpy(b, "\0\0\0\0PNAME", 9);
        CHECK_EQ(os2bloque_leer(b, 9, &x), -1);
        free(b);
    }
}

static void variable(void)
{
    const uint8_t *v;
    uint32_t n;
    static const uint8_t env[] = "PATHX=no\0A=1\0PATH=D:\\;C:\\\0\0";
    static const uint8_t hueco[] = "\0PATH=D:\\\0\0";

    CHECK_EQ(os2bloque_variable(env, sizeof env - 1u, "PATH", &v, &n), 1);
    CHECK(es(v, n, "D:\\;C:\\", 7));
    CHECK_EQ(os2bloque_variable(env, sizeof env - 1u, "A", &v, &n), 1);
    CHECK(es(v, n, "1", 1));
    CHECK_EQ(os2bloque_variable(env, sizeof env - 1u, "B", &v, &n), 0);
    CHECK_EQ(os2bloque_variable(env, sizeof env - 1u, "path", &v, &n), 0);   /* byte by byte */
    CHECK_EQ(os2bloque_variable((const uint8_t *)"\0\0", 2, "PATH", &v, &n), 0);
    CHECK_EQ(os2bloque_variable(hueco, sizeof hueco - 1u, "PATH", &v, &n), 1);
    CHECK(es(v, n, "D:\\", 3));
    /* The first byte of the name counts: «XATH» is not «PATH». */
    CHECK_EQ(os2bloque_variable((const uint8_t *)"XATH=1\0PATH=2\0\0", 15, "PATH", &v, &n), 1);
    CHECK(es(v, n, "2", 1));
}

int main(void)
{
    PRUEBA(formato);
    PRUEBA(listas);
    PRUEBA(falla);
    PRUEBA(maximo);
    PRUEBA(lectura);
    PRUEBA(bordes);
    PRUEBA(variable);
    return PRUEBA_FIN();
}
