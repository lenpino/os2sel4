/*
 * Host tests of lib/os2name (Spec S12, R4; D-254, 4): the canonical name of
 * DosOpen («\NAME», ASCII upper case, without drive, relative to C:\), the
 * reasons of a name that files cannot take, and the reading from the guest
 * page by page with a simulated guest memory. The limits derive from
 * OS2NAME_CCHMAXPATH and OS2NAME_CCHMAXPATHCOMP (D-253, 3).
 */

#include <string.h>

#include "os2name.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

static char canon[OS2NAME_CANON_MAX];
static uint32_t largo;

static enum os2name_motivo c(const char *s)
{
    largo = 0xFFFFFFFFu;
    return os2name_canonico(s, (uint32_t)strlen(s), canon, &largo);
}

/* The canonical name of s is esperado. */
static int igual(const char *s, const char *esperado)
{
    return c(s) == OS2NAME_OK && largo == strlen(esperado) && memcmp(canon, esperado, largo) == 0;
}

static void formas(void)
{
    /* The four forms of the same file (D-254, 4). */
    CHECK(igual("abc.tmp", "\\ABC.TMP"));
    CHECK(igual("\\abc.tmp", "\\ABC.TMP"));
    CHECK(igual("C:abc.tmp", "\\ABC.TMP"));
    CHECK(igual("c:\\Abc.Tmp", "\\ABC.TMP"));
    /* Only ASCII changes case; other bytes are copied (provisional). */
    CHECK(igual("\xe1x\x80", "\\\xe1X\x80"));
    CHECK(igual("a b.", "\\A B."));
}

static void motivos(void)
{
    CHECK_EQ(c(""), OS2NAME_VACIO);
    CHECK_EQ(c("C:"), OS2NAME_VACIO);
    CHECK_EQ(c("\\"), OS2NAME_VACIO);
    CHECK_EQ(c("c:\\"), OS2NAME_VACIO);
    CHECK_EQ(c("Q:\\X"), OS2NAME_UNIDAD);
    CHECK_EQ(c("d:x"), OS2NAME_UNIDAD);
    CHECK_EQ(c("1:x"), OS2NAME_CARACTER);
    CHECK_EQ(c("C:\\DIR\\X.TMP"), OS2NAME_RUTA);
    CHECK_EQ(c("DIR/X"), OS2NAME_RUTA);
    CHECK_EQ(c("\\\\X"), OS2NAME_RUTA);
    CHECK_EQ(c("."), OS2NAME_DIRECTORIO);
    CHECK_EQ(c("C:\\.."), OS2NAME_DIRECTORIO);
    CHECK(igual("...", "\\..."));
    CHECK_EQ(c("A*.TMP"), OS2NAME_COMODIN);
    CHECK_EQ(c("A?.TMP"), OS2NAME_COMODIN);
    CHECK_EQ(c("A\x01"), OS2NAME_CARACTER);
    CHECK_EQ(c("A:B"), OS2NAME_UNIDAD);
    CHECK_EQ(c("AB:C"), OS2NAME_CARACTER);
    CHECK_EQ(c("A|B"), OS2NAME_CARACTER);
    CHECK_EQ(c("A\"B"), OS2NAME_CARACTER);
}

/* A name of n characters 'A', with the prefix p. */
static enum os2name_motivo de_largo(const char *p, uint32_t n)
{
    static char s[2 * OS2NAME_CCHMAXPATH];
    uint32_t k = (uint32_t)strlen(p);

    memcpy(s, p, k);
    memset(s + k, 'a', n);
    largo = 0;
    return os2name_canonico(s, k + n, canon, &largo);
}

static void largos(void)
{
    const uint32_t comp = OS2NAME_CCHMAXPATHCOMP - 1u;

    CHECK_EQ(de_largo("", comp), OS2NAME_OK);
    CHECK_EQ(largo, 1u + comp);
    CHECK_EQ(canon[comp], 'A');
    CHECK_EQ(de_largo("C:\\", comp), OS2NAME_OK);
    CHECK_EQ(de_largo("", comp + 1u), OS2NAME_LARGO);
    CHECK_EQ(de_largo("C:\\", comp + 1u), OS2NAME_LARGO);
    /* The whole string, NUL included, within CCHMAXPATH. */
    CHECK_EQ(de_largo("", OS2NAME_CCHMAXPATH - 1u), OS2NAME_LARGO);
    CHECK_EQ(de_largo("", OS2NAME_CCHMAXPATH), OS2NAME_LARGO);
}

/* --- Reading from the guest -------------------------------------------------- */

#define BASE 0x10000u
#define PAGINAS 3u

static uint8_t mem[PAGINAS * OS2NAME_PAGINA];
static uint32_t mapeada;   /* pages from BASE that can be read */
static uint32_t lecturas;

static int leer(uint32_t addr, void *buf, uint32_t n)
{
    lecturas++;
    /* A read never crosses a page. */
    CHECK((addr & (OS2NAME_PAGINA - 1u)) + n <= OS2NAME_PAGINA);
    if (addr < BASE || (uint64_t)addr + n > BASE + mapeada * OS2NAME_PAGINA)
        return -1;
    memcpy(buf, mem + (addr - BASE), n);
    return 0;
}

/* Every address readable, without a NUL: only the wrap of the address stops it. */
static int leer_todo(uint32_t addr, void *buf, uint32_t n)
{
    (void)addr;
    memset(buf, 'a', n);
    return 0;
}

static enum os2name_motivo leer_en(uint32_t addr, const char *s)
{
    memset(mem, 'z', sizeof mem);
    memcpy(mem + (addr - BASE), s, strlen(s) + 1);
    lecturas = 0;
    largo = 0;
    return os2name_leer(leer, addr, canon, &largo);
}

static void lectura(void)
{
    const uint32_t fin = BASE + OS2NAME_PAGINA;

    mapeada = 1;
    /* A short string at the end of the last readable page. */
    CHECK_EQ(leer_en(fin - 4u, "a.b"), OS2NAME_OK);
    CHECK_EQ(largo, 4);
    CHECK(memcmp(canon, "\\A.B", 4) == 0);
    CHECK_EQ(lecturas, 1);
    /* The string goes on into a page that cannot be read. */
    CHECK_EQ(leer_en(fin - 3u, "a.b"), OS2NAME_FALLA);
    mapeada = 2;
    CHECK_EQ(leer_en(fin - 3u, "a.b"), OS2NAME_OK);
    CHECK_EQ(lecturas, 2);
    /* An unreadable start, and the address space wrapping. */
    CHECK_EQ(os2name_leer(leer, BASE - 1u, canon, &largo), OS2NAME_FALLA);
    CHECK_EQ(os2name_leer(leer, 0xFFFFFFFEu, canon, &largo), OS2NAME_FALLA);
    CHECK_EQ(os2name_leer(leer_todo, 0xFFFFFFF0u, canon, &largo), OS2NAME_FALLA);
    /* No NUL within CCHMAXPATH bytes: the rest is not read. */
    memset(mem, 'a', sizeof mem);
    lecturas = 0;
    CHECK_EQ(os2name_leer(leer, BASE + 8u, canon, &largo), OS2NAME_LARGO);
    CHECK_EQ(lecturas, 1);
    /* The reason of the name, not of the reading. */
    CHECK_EQ(leer_en(BASE, "Q:\\X"), OS2NAME_UNIDAD);
}

int main(void)
{
    formas();
    motivos();
    largos();
    lectura();
    printf("%d comprobaciones, %d fallas\n", prueba_checks, prueba_fallas);
    return prueba_fallas != 0;
}
