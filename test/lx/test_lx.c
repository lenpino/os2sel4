/*
 * Host tests of the LX parser (Spec S6a, "Pruebas"), under ASan and UBSan.
 * Arguments: hello.exe and the test DOSCALLS.DLL.
 */

#include "doscalls_simbolos.h"   /* out/test-dll/, scripts/stubgen.sh (Spec H7b, R1) */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "lx.h"
#include "prueba.h"
#include "sintetico.h"

int prueba_fallas;
int prueba_checks;

static uint8_t *hello, *doscalls, *hello_iter, *reloc_b1, *reloc_b2, *doscalls_b2, *sint, *exepack, *exepk1, *exepk2,
    *sint16;
static size_t hello_len, doscalls_len, hello_iter_len, reloc_b1_len, reloc_b2_len, doscalls_b2_len, sint_len, sint16_len,
    exepack_len, exepk1_len, exepk2_len;

#define B1 0x1D000000u  /* test bases of test/lx/Makefile */
#define B2 0x2D350000u
#define DOSCALLS_BASE 0x1C000000u  /* guest/doscalls/README.md */
#define MF_INTERNAL_FIXUPS_APPLIED 0x10u  /* LX §2.2 */

#define HDR 0x80u  /* LX header of hello.exe (Datos de partida) */

static uint8_t *cargar(const char *ruta, size_t *len)
{
    FILE *f = fopen(ruta, "rb");
    uint8_t *b;
    long n;

    if (f == NULL) {
        printf("no se pudo abrir %s\n", ruta);
        exit(2);
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    b = ASIGNADO(malloc((size_t)n));
    if (fread(b, 1, (size_t)n, f) != (size_t)n) {
        printf("no se pudo leer %s\n", ruta);
        exit(2);
    }
    fclose(f);
    *len = (size_t)n;
    return b;
}

static void pon16(uint8_t *b, size_t off, uint32_t v)
{
    b[off] = (uint8_t)v;
    b[off + 1] = (uint8_t)(v >> 8);
}

static void pon32(uint8_t *b, size_t off, uint32_t v)
{
    pon16(b, off, v & 0xFFFF);
    pon16(b, off + 2, v >> 16);
}

static uint32_t lee32(const uint8_t *b, size_t off)
{
    return (uint32_t)b[off] | (uint32_t)b[off + 1] << 8 | (uint32_t)b[off + 2] << 16 | (uint32_t)b[off + 3] << 24;
}

/* Copy of hello.exe in its own buffer (so that ASan watches its edges). */
static uint8_t *copia_hello(void)
{
    uint8_t *b = ASIGNADO(malloc(hello_len));

    memcpy(b, hello, hello_len);
    return b;
}

/* --- R1: opening and validation --------------------------------------------- */

static void abre_hello(void)
{
    struct lx_module m;
    struct lx_object o;
    struct lx_ref eip, esp;

    CHECK_EQ(lx_open(&m, hello, hello_len), LX_OK);
    CHECK_EQ(lx_kind(&m), LX_EXE);
    CHECK_EQ(lx_object_count(&m), 2);
    CHECK_EQ(lx_object(&m, 1, &o), LX_OK);
    CHECK_EQ(o.base, 0x10000);
    CHECK_EQ(o.first_page, 1);
    CHECK_EQ(o.npages, 3);
    CHECK_EQ(lx_object(&m, 2, &o), LX_OK);
    CHECK_EQ(o.base, 0x20000);
    CHECK_EQ(o.vsize, 0x106A0);
    CHECK_EQ(o.first_page, 4);
    CHECK_EQ(o.npages, 1);
    CHECK_EQ(lx_object(&m, 0, &o), LX_E_RANGE);
    CHECK_EQ(lx_object(&m, 3, &o), LX_E_RANGE);
    CHECK_EQ(lx_start(&m, &eip, &esp), LX_OK);
    CHECK_EQ(eip.obj, 1);
    CHECK_EQ(eip.off, 0xA8);
    CHECK_EQ(esp.obj, 2);
    CHECK_EQ(esp.off, 0x106A0);
}

static void abre_doscalls(void)
{
    struct lx_module m;

    CHECK_EQ(lx_open(&m, doscalls, doscalls_len), LX_OK);
    CHECK_EQ(lx_kind(&m), LX_DLL);
}

/* Variant of hello.exe with a 16- or 32-bit field changed. */
static int variante(size_t off, int ancho, uint32_t valor)
{
    struct lx_module m;
    uint8_t *b = copia_hello();
    int e;

    if (ancho == 16)
        pon16(b, off, valor);
    else
        pon32(b, off, valor);
    e = lx_open(&m, b, hello_len);
    free(b);
    return e;
}

/* Test 4, R1 part: header rejections (LX §2.1 and §2.2). */
static void rechazos_encabezado(void)
{
    uint32_t flags = lee32(hello, HDR + 0x10);
    struct lx_module m;
    uint8_t *b;

    CHECK_EQ(variante(HDR + 0x08, 16, 0x01), LX_E_UNSUPPORTED);           /* CPU 01h */
    CHECK_EQ(variante(HDR + 0x0A, 16, 0x02), LX_E_UNSUPPORTED);           /* OS 02h */
    CHECK_EQ(variante(HDR + 0x02, 16, 0x0001), LX_E_UNSUPPORTED);         /* byte order 01h */
    CHECK_EQ(variante(HDR + 0x04, 32, 1), LX_E_UNSUPPORTED);              /* level 1 */
    CHECK_EQ(variante(HDR + 0x10, 32, flags | 0x00020000u), LX_E_UNSUPPORTED);  /* PDD */
    CHECK_EQ(variante(HDR + 0x10, 32, flags | 0x00002000u), LX_E_UNSUPPORTED);  /* not loadable */
    CHECK_EQ(variante(HDR + 0x28, 32, 8192), LX_E_UNSUPPORTED);           /* 8192-byte page */
    CHECK_EQ(variante(0x18, 16, 0x001C), LX_E_MAGIC);                     /* MZ with 18h != 40h */
    CHECK_EQ(variante(HDR, 16, 'L' | 'E' << 8), LX_E_MAGIC);             /* LE signature */
    CHECK_EQ(variante(0x3C, 32, (uint32_t)hello_len), LX_E_TRUNC);        /* 3Ch outside the buffer */
    CHECK_EQ(variante(HDR + 0x44, 32, 0x10000000u), LX_E_TRUNC);          /* too many objects */
    CHECK_EQ(variante(HDR + 0x18, 32, 3), LX_E_CORRUPT);                  /* nonexistent EIP object */
    CHECK_EQ(variante(HDR + 0x20, 32, 0), LX_E_CORRUPT);                  /* EXE without an ESP object */

    /* Truncated inside the LX header. */
    b = copia_hello();
    CHECK_EQ(lx_open(&m, b, HDR + 0x40), LX_E_TRUNC);
    CHECK_EQ(lx_open(&m, b, 0x20), LX_E_TRUNC);
    free(b);
}

/* --- R2: pages --------------------------------------------------------------- */

#define DATA_PAGES 0x230u    /* DATA PAGES OFFSET of hello.exe */
#define PAGE_TBL (HDR + 0xF4u)  /* OBJECT PAGE TABLE OFF, relative to the header */

static int es_cero(const uint8_t *p, size_t n)
{
    size_t i;

    for (i = 0; i < n; i++)
        if (p[i] != 0)
            return 0;
    return 1;
}

static void paginas_hello(void)
{
    static const struct { uint32_t obj, page, off, tam; } esperadas[] = {
        { 1, 1, 0x0000, 0x1000 }, { 1, 2, 0x1000, 0x1000 }, { 1, 3, 0x2000, 0x75B }, { 2, 1, 0x275B, 0x476 },
    };
    struct lx_module m;
    uint8_t pag[LX_PAGE_SIZE];
    uint32_t i, p;

    CHECK_EQ(lx_open(&m, hello, hello_len), LX_OK);
    for (i = 0; i < 4; i++) {
        memset(pag, 0xEE, sizeof pag);
        CHECK_EQ(lx_page(&m, esperadas[i].obj, esperadas[i].page, pag), LX_OK);
        CHECK(memcmp(pag, hello + DATA_PAGES + esperadas[i].off, esperadas[i].tam) == 0);
        CHECK(es_cero(pag + esperadas[i].tam, LX_PAGE_SIZE - esperadas[i].tam));
    }
    /* Object 2: 0x106A0 bytes, one entry; pages 2 to 17 implicit and
     * zero-filled (LX §2.4) and 18 beyond the virtual size. */
    for (p = 2; p <= 17; p++) {
        memset(pag, 0xEE, sizeof pag);
        CHECK_EQ(lx_page(&m, 2, p, pag), LX_OK);
        CHECK(es_cero(pag, sizeof pag));
    }
    CHECK_EQ(lx_page(&m, 2, 18, pag), LX_E_RANGE);
    CHECK_EQ(lx_page(&m, 1, 4, pag), LX_E_RANGE);  /* 0x275B bytes: 3 pages */
    CHECK_EQ(lx_page(&m, 1, 0, pag), LX_E_RANGE);
    CHECK_EQ(lx_page(&m, 0, 1, pag), LX_E_RANGE);
    CHECK_EQ(lx_page(&m, 3, 1, pag), LX_E_RANGE);
}

/* Test 3: hello.exe with its pages iterated (test/lx/iterar.py) gives the
 * same expanded pages. */
static void paginas_iteradas(void)
{
    struct lx_module a, b;
    uint8_t pa[LX_PAGE_SIZE], pb[LX_PAGE_SIZE];
    uint32_t obj, p;

    CHECK_EQ(lx_open(&a, hello, hello_len), LX_OK);
    CHECK_EQ(lx_open(&b, hello_iter, hello_iter_len), LX_OK);
    for (obj = 1; obj <= 2; obj++)
        for (p = 1; p <= (obj == 1 ? 3u : 17u); p++) {
            memset(pa, 0x11, sizeof pa);
            memset(pb, 0x22, sizeof pb);
            CHECK_EQ(lx_page(&a, obj, p, pa), LX_OK);
            CHECK_EQ(lx_page(&b, obj, p, pb), LX_OK);
            CHECK(memcmp(pa, pb, sizeof pa) == 0);
        }
}

/* lx_page of a variant: page entry i (1..4) changed. */
static int pagina_variante(const uint8_t *base, size_t len, uint32_t i, uint32_t off, uint32_t tam, uint32_t tipo,
                           uint32_t obj, uint32_t page)
{
    struct lx_module m;
    uint8_t *b = ASIGNADO(malloc(len)), pag[LX_PAGE_SIZE];
    int e;

    memcpy(b, base, len);
    pon32(b, PAGE_TBL + (i - 1) * 8, off);
    pon16(b, PAGE_TBL + (i - 1) * 8 + 4, tam);
    pon16(b, PAGE_TBL + (i - 1) * 8 + 6, tipo);
    e = lx_open(&m, b, len);
    if (e == LX_OK)
        e = lx_page(&m, obj, page, pag);
    free(b);
    return e;
}

/* Test 4, R2 part: rejected page types and inconsistent data. */
static void rechazos_pagina(void)
{
    struct lx_module m;
    uint8_t *b, pag[LX_PAGE_SIZE];
    uint32_t primero;

    CHECK_EQ(pagina_variante(hello, hello_len, 1, 0, 0x1000, 0x04, 1, 1), LX_E_UNSUPPORTED);  /* 04h */
    CHECK_EQ(pagina_variante(hello, hello_len, 1, 0, 0x1000, 0x02, 1, 1), LX_E_CORRUPT);      /* invalid */
    CHECK_EQ(pagina_variante(hello, hello_len, 1, 0, 0x1000, 0x06, 1, 1), LX_E_CORRUPT);      /* undefined */
    CHECK_EQ(pagina_variante(hello, hello_len, 1, 0, 0x1001, 0x00, 1, 1), LX_E_CORRUPT);      /* more than 4096 */
    CHECK_EQ(pagina_variante(hello, hello_len, 1, 0x3000, 0x1000, 0x00, 1, 1), LX_E_TRUNC);   /* outside the file */
    CHECK_EQ(pagina_variante(hello, hello_len, 1, 0, 0, 0x03, 1, 1), LX_OK);                  /* zero-filled 03h */
    /* Last entry of object 2 invalid: the implicit pages too. */
    CHECK_EQ(pagina_variante(hello, hello_len, 4, 0, 0, 0x02, 2, 2), LX_E_CORRUPT);
    CHECK_EQ(pagina_variante(hello, hello_len, 4, 0, 0, 0x03, 2, 2), LX_OK);

    /* Iterated records (LX §2.17), on the iterated variant. */
    primero = lee32(hello_iter, PAGE_TBL);
    b = ASIGNADO(malloc(hello_iter_len));
    memcpy(b, hello_iter, hello_iter_len);
    pon16(b, DATA_PAGES + primero + 2, 4097);  /* DATA LENGTH > the page (D-176) */
    CHECK_EQ(lx_open(&m, b, hello_iter_len), LX_OK);
    CHECK_EQ(lx_page(&m, 1, 1, pag), LX_E_CORRUPT);
    memcpy(b, hello_iter, hello_iter_len);
    pon16(b, DATA_PAGES + primero, 0xFFFF);    /* expansion of more than 4096 */
    CHECK_EQ(lx_open(&m, b, hello_iter_len), LX_OK);
    CHECK_EQ(lx_page(&m, 1, 1, pag), LX_E_CORRUPT);
    memcpy(b, hello_iter, hello_iter_len);
    pon16(b, PAGE_TBL + 4, 3);                 /* data_size cuts a record */
    CHECK_EQ(lx_open(&m, b, hello_iter_len), LX_OK);
    CHECK_EQ(lx_page(&m, 1, 1, pag), LX_E_CORRUPT);
    memcpy(b, hello_iter, hello_iter_len);
    pon32(b, HDR + 0x4C, 0);                   /* no OBJECT ITER PAGES OFF */
    CHECK_EQ(lx_open(&m, b, hello_iter_len), LX_OK);
    CHECK_EQ(lx_page(&m, 1, 1, pag), LX_E_CORRUPT);
    free(b);
}

/* --- R5: relinking of the DLLs (D-70) ---------------------------------------- */

static void enlace_dll(void)
{
    struct lx_module m;
    struct lx_object o1, o2;
    uint32_t i;

    /* DOSCALLS: own base, different from the EXE one, without flag 10h. */
    CHECK_EQ(lx_open(&m, doscalls, doscalls_len), LX_OK);
    CHECK_EQ(m.flags & MF_INTERNAL_FIXUPS_APPLIED, 0);
    CHECK_EQ(lx_object(&m, 1, &o1), LX_OK);
    CHECK_EQ(o1.base, DOSCALLS_BASE);
    CHECK(o1.base != 0x10000);
    CHECK_EQ(lx_open(&m, doscalls_b2, doscalls_b2_len), LX_OK);
    CHECK_EQ(lx_object(&m, 1, &o1), LX_OK);
    CHECK_EQ(o1.base, B2);

    /* reloc: three objects (code, data and the second code object), linked
     * at B1 and B2, without flag 10h. */
    for (i = 0; i < 2; i++) {
        CHECK_EQ(lx_open(&m, i == 0 ? reloc_b1 : reloc_b2, i == 0 ? reloc_b1_len : reloc_b2_len), LX_OK);
        CHECK_EQ(lx_kind(&m), LX_DLL);
        CHECK_EQ(m.flags & MF_INTERNAL_FIXUPS_APPLIED, 0);
        CHECK_EQ(lx_object_count(&m), 3);
        CHECK_EQ(lx_object(&m, 1, &o1), LX_OK);
        CHECK_EQ(lx_object(&m, 3, &o2), LX_OK);
        CHECK_EQ(o1.base, i == 0 ? B1 : B2);
        CHECK(o1.flags & 0x0004u);  /* executable (LX §2.4) */
        CHECK(o2.flags & 0x0004u);
    }
    /* The crossing pointer (offsets 0FFEh to 1001h of the data object) points
     * to dato_b (offset 1006h). The bases are aligned to 64 KB: the two low
     * bytes match and the high ones, in the next page, differ. */
    {
        struct lx_module a, b;
        uint8_t pa[LX_PAGE_SIZE], pb[LX_PAGE_SIZE];

        CHECK_EQ(lx_open(&a, reloc_b1, reloc_b1_len), LX_OK);
        CHECK_EQ(lx_open(&b, reloc_b2, reloc_b2_len), LX_OK);
        CHECK_EQ(lx_page(&a, 2, 1, pa), LX_OK);
        CHECK_EQ(lx_page(&b, 2, 1, pb), LX_OK);
        CHECK(pa[0xFFE] == 0x06 && pa[0xFFF] == 0x10 && memcmp(pa + 0xFFE, pb + 0xFFE, 2) == 0);
        CHECK_EQ(lx_page(&a, 2, 2, pa), LX_OK);
        CHECK_EQ(lx_page(&b, 2, 2, pb), LX_OK);
        CHECK(memcmp(pa, pb, 2) != 0);
    }
}

/* --- R3: fixups ------------------------------------------------------------- */

/* Test resolution: 0xD0000000 + (mod << 16) + ordinal, or
 * 0xE0000000 + (mod << 16) + length for a name, which is recorded. */
struct registro_resolve {
    int llamadas;
    int fallar;
    char nombre[64];
    size_t largo;
};

static int resolver(void *arg, uint32_t mod, const char *name, size_t nlen, uint32_t ordinal, uint32_t *value)
{
    struct registro_resolve *r = arg;

    r->llamadas++;
    if (r->fallar)
        return r->fallar;
    if (name != NULL) {
        r->largo = nlen < sizeof r->nombre ? nlen : sizeof r->nombre;
        memcpy(r->nombre, name, r->largo);
        *value = 0xE0000000u + (mod << 16) + (uint32_t)nlen;
    } else {
        *value = 0xD0000000u + (mod << 16) + ordinal;
    }
    return 0;
}

/* Expanded page with its fixups applied. */
static int pagina_fija(const struct lx_module *m, const struct lx_reloc *r, uint32_t obj, uint32_t page,
                       uint8_t *dst, int *err)
{
    int e = lx_page(m, obj, page, dst);

    return e != LX_OK ? e : lx_fixups(m, obj, page, r, dst, err);
}

/* Test 1: the 16 fixups of hello.exe (source 08h, import by ordinal; wdump
 * listing in the Datos de partida). Every site holds the resolved value
 * minus the address following the field. */
static void fixups_hello(void)
{
    static const struct { uint32_t page, off, mod, ord; } sitios[16] = {
        { 1, 0x015C, 1, 0x011A }, { 1, 0x0177, 1, 0x011A }, { 1, 0x03B5, 1, 0x015C }, { 1, 0x041D, 1, 0xEA },
        { 2, 0x0C7B, 1, 0x0100 }, { 2, 0x0CA5, 1, 0xFE },   { 2, 0x0CFE, 1, 0x0100 }, { 2, 0x0D12, 1, 0x011A },
        { 2, 0x0F90, 1, 0x012B }, { 3, 0x0089, 1, 0x012B }, { 3, 0x00AD, 1, 0x0130 }, { 3, 0x02C8, 1, 0x0101 },
        { 3, 0x0411, 1, 0xE0 },   { 3, 0x0536, 2, 0x06 },   { 3, 0x0562, 1, 0x0123 }, { 3, 0x0634, 1, 0x0130 },
    };
    static const uint32_t bases[2] = { 0x10000, 0x20000 };
    struct registro_resolve reg = { 0 };
    struct lx_reloc r = { bases, resolver, &reg, 0, 0 };
    struct lx_module m;
    uint8_t crudo[LX_PAGE_SIZE], fijo[LX_PAGE_SIZE];
    uint32_t page, i, cambiados = 0;
    int err = -1;

    CHECK_EQ(lx_open(&m, hello, hello_len), LX_OK);
    for (page = 1; page <= 3; page++) {
        CHECK_EQ(lx_page(&m, 1, page, crudo), LX_OK);
        CHECK_EQ(pagina_fija(&m, &r, 1, page, fijo, &err), LX_OK);
        CHECK_EQ(err, 0);
        for (i = 0; i < 16; i++) {
            uint32_t v;

            if (sitios[i].page != page)
                continue;
            v = 0xD0000000u | sitios[i].mod << 16 | sitios[i].ord;
            v -= 0x10000 + (page - 1) * LX_PAGE_SIZE + sitios[i].off + 4;
            CHECK_EQ(lee32(fijo, sitios[i].off), v);
            memcpy(crudo + sitios[i].off, fijo + sitios[i].off, 4);
            cambiados++;
        }
        CHECK(memcmp(crudo, fijo, sizeof crudo) == 0);  /* nothing else changed */
    }
    CHECK_EQ(cambiados, 16);
    CHECK_EQ(reg.llamadas, 16);
    /* Object 2 and its implicit pages have no fixups. */
    CHECK_EQ(pagina_fija(&m, &r, 2, 1, fijo, &err), LX_OK);
    CHECK_EQ(pagina_fija(&m, &r, 2, 5, fijo, &err), LX_OK);
    CHECK_EQ(reg.llamadas, 16);
}

/* Test 2: a module linked at B1 and opened with the B2 bases gives the same
 * pages as the one linked at B2, both with their fixups applied. wlink
 * leaves the field of the internal relative ones (08h) zeroed and only
 * pre-applies the absolute ones, so the raw page of B2 matches except at
 * those sites (implementation decision 6). */
/* Bytes where two pages differ. */
static uint32_t diferencias(const uint8_t *a, const uint8_t *b)
{
    uint32_t i, n = 0;

    for (i = 0; i < LX_PAGE_SIZE; i++)
        n += a[i] != b[i];
    return n;
}

static uint32_t reubica(const uint8_t *b1, size_t l1, const uint8_t *b2, size_t l2)
{
    uint32_t relativos = 0;
    struct registro_resolve reg = { 0 };
    struct lx_module m1, m2;
    struct lx_object o;
    uint32_t bases2[8], obj, page;
    uint8_t p1[LX_PAGE_SIZE], p2[LX_PAGE_SIZE], p2f[LX_PAGE_SIZE];
    struct lx_reloc r = { bases2, resolver, &reg, 0, 0 };
    int err;

    CHECK_EQ(lx_open(&m1, b1, l1), LX_OK);
    CHECK_EQ(lx_open(&m2, b2, l2), LX_OK);
    CHECK_EQ(lx_object_count(&m1), lx_object_count(&m2));
    for (obj = 1; obj <= lx_object_count(&m2) && obj <= 8; obj++) {
        CHECK_EQ(lx_object(&m2, obj, &o), LX_OK);
        bases2[obj - 1] = o.base;
    }
    for (obj = 1; obj <= lx_object_count(&m2) && obj <= 8; obj++) {
        CHECK_EQ(lx_object(&m2, obj, &o), LX_OK);
        for (page = 1; page <= (o.vsize + LX_PAGE_SIZE - 1) / LX_PAGE_SIZE; page++) {
            CHECK_EQ(pagina_fija(&m1, &r, obj, page, p1, &err), LX_OK);
            CHECK_EQ(lx_page(&m2, obj, page, p2), LX_OK);
            CHECK_EQ(pagina_fija(&m2, &r, obj, page, p2f, &err), LX_OK);
            CHECK(memcmp(p1, p2f, sizeof p1) == 0);
            relativos += diferencias(p2, p2f);
        }
    }
    CHECK_EQ(reg.llamadas, 0);  /* no imports */
    return relativos;
}

static void reubicacion(void)
{
    struct registro_resolve reg = { 0 };
    struct lx_module m;
    uint8_t p1[LX_PAGE_SIZE], p2[LX_PAGE_SIZE];
    uint32_t bases[3] = { B1, B1 + 0x10000, B1 + 0x20000 };
    struct lx_reloc r = { bases, resolver, &reg, 0, 0 };
    int err;

    /* In reloc only the inter-object relative 08h (offset 18h of object 1),
     * which wlink leaves zeroed, differs from the raw page. */
    CHECK(reubica(reloc_b1, reloc_b1_len, reloc_b2, reloc_b2_len) <= 4);
    CHECK(reubica(reloc_b2, reloc_b2_len, reloc_b1, reloc_b1_len) <= 4);
    CHECK_EQ(reubica(doscalls, doscalls_len, doscalls_b2, doscalls_b2_len), 0);
    CHECK_EQ(lx_open(&m, reloc_b1, reloc_b1_len), LX_OK);
    CHECK_EQ(lx_page(&m, 1, 1, p1), LX_OK);
    CHECK_EQ(lee32(p1, 0x18), 0);
    CHECK_EQ(pagina_fija(&m, &r, 1, 1, p2, &err), LX_OK);
    CHECK_EQ(lee32(p2, 0x18), 0x20000u - (0x18 + 4));
    memcpy(p1 + 0x18, p2 + 0x18, 4);
    CHECK(memcmp(p1, p2, sizeof p1) == 0);
}

/* Synthetic module: every record type of LX §2.12. */
#define SB1 0x00500000u
#define SB2 0x00700000u

static void fixups_sintetico(void)
{
    static const uint32_t bases[2] = { SB1, SB2 };
    struct registro_resolve reg = { 0 };
    struct lx_reloc r = { bases, resolver, &reg, 0, 0 };
    struct lx_module m;
    uint8_t pag[LX_PAGE_SIZE];
    int err = -1, i;

    CHECK_EQ(lx_open(&m, sint, sint_len), LX_OK);
    CHECK_EQ(pagina_fija(&m, &r, 1, 1, pag, &err), LX_OK);
    CHECK_EQ(err, 0);
    /* Internal with a 16-bit additive and a list of three sources. */
    CHECK_EQ(lee32(pag, 0x10), SB2 + 0x20 + 5);
    CHECK_EQ(lee32(pag, 0x20), SB2 + 0x20 + 5);
    CHECK_EQ(lee32(pag, 0x30), SB2 + 0x20 + 5);
    /* 03h towards absolute entry 2, with a 32-bit additive. */
    CHECK_EQ(lee32(pag, 0x40), 0xCAFE0000u + 0x10);
    /* Relative 03h towards entry 1 (object 1, 100h). */
    CHECK_EQ(lee32(pag, 0x50), 0x100u - (0x50 + 4));
    /* 8-bit ordinal; name with bit 7 of LEN (without the bit); 32-bit ordinal
     * with a 16-bit module. */
    CHECK_EQ(lee32(pag, 0x60), 0xD0000000u + (1u << 16) + 0x2A);
    CHECK_EQ(lee32(pag, 0x70), 0xE0000000u + (2u << 16) + 6);
    CHECK_EQ(reg.largo, 6);
    CHECK(memcmp(reg.nombre, "Nombre", 6) == 0);
    CHECK_EQ(lee32(pag, 0x80), 0xD0000000u + (1u << 16) + 0x12345);
    /* Internal relative with 32-bit object, offset and additive. */
    CHECK_EQ(lee32(pag, 0x90), 0x1800u - 0x10 - (0x90 + 4));
    /* Page crossing: two bytes in each page. */
    CHECK_EQ(pag[0xFFE], (SB2 + 0x100) & 0xFF);
    CHECK_EQ(pag[0xFFF], ((SB2 + 0x100) >> 8) & 0xFF);
    for (i = 0; i < 0x10; i++)
        CHECK_EQ(pag[i], 0x10);  /* the rest, untouched */
    CHECK_EQ(pagina_fija(&m, &r, 1, 2, pag, &err), LX_OK);
    CHECK_EQ(pag[0], ((SB2 + 0x100) >> 16) & 0xFF);
    CHECK_EQ(pag[1], (SB2 + 0x100) >> 24);
    CHECK_EQ(pag[2], 0x20);
    CHECK_EQ(pagina_fija(&m, &r, 2, 1, pag, &err), LX_OK);
    CHECK_EQ(lee32(pag, 4), SB1 + 0x200 - (SB2 + 4 + 4));
    CHECK_EQ(reg.llamadas, 3);
}

/* Variant of the synthetic one with a byte changed; returns lx_fixups of
 * page 1 of object 1. */
static int fixup_variante(size_t off, uint8_t valor, int fallar, int *err)
{
    static const uint32_t bases[2] = { SB1, SB2 };
    struct registro_resolve reg = { 0 };
    struct lx_reloc r = { bases, resolver, &reg, 0, 0 };
    struct lx_module m;
    uint8_t *b = ASIGNADO(malloc(sint_len)), pag[LX_PAGE_SIZE];
    int e;

    memcpy(b, sint, sint_len);
    b[off] = valor;
    reg.fallar = fallar;
    e = lx_open(&m, b, sint_len);
    if (e == LX_OK)
        e = pagina_fija(&m, &r, 1, 1, pag, err);
    free(b);
    return e;
}

/* Test 4, R3 part: rejected fixups. */
static void rechazos_fixup(void)
{
    struct lx_module m;
    static const uint32_t bases[2] = { 0x10000, 0x20000 };
    struct registro_resolve reg = { 0 };
    struct lx_reloc r = { bases, resolver, &reg, 0, 0 };
    uint8_t *b = copia_hello(), pag[LX_PAGE_SIZE];
    size_t primero = HDR + 0x136;  /* FIXUP RECORD TABLE OFF of hello.exe */
    int err;

    /* On hello.exe: source 05h and chained fixup. */
    b[primero] = 0x05;
    CHECK_EQ(lx_open(&m, b, hello_len), LX_OK);
    CHECK_EQ(pagina_fija(&m, &r, 1, 1, pag, &err), LX_E_UNSUPPORTED);
    memcpy(b, hello, hello_len);
    b[primero + 1] |= 0x08;
    CHECK_EQ(lx_open(&m, b, hello_len), LX_OK);
    CHECK_EQ(pagina_fija(&m, &r, 1, 1, pag, &err), LX_E_UNSUPPORTED);
    free(b);

    /* On the synthetic one. */
    CHECK_EQ(fixup_variante(SIN_R_LISTA, 0x02, 0, &err), LX_E_UNSUPPORTED);         /* selector */
    CHECK_EQ(fixup_variante(SIN_R_LISTA, 0x03, 0, &err), LX_E_UNSUPPORTED);         /* 16:16 */
    CHECK_EQ(fixup_variante(SIN_R_LISTA, 0x06, 0, &err), LX_E_UNSUPPORTED);         /* 16:32 */
    CHECK_EQ(fixup_variante(SIN_R_LISTA, 0x07 | 0x10, 0, &err), LX_E_UNSUPPORTED);  /* alias */
    CHECK_EQ(fixup_variante(SIN_R_LISTA, 0x47, 0, &err), LX_E_CORRUPT);             /* undefined bit */
    CHECK_EQ(fixup_variante(SIN_R_ABS + 4, 3, 0, &err), LX_E_UNSUPPORTED);          /* 03h to a 16-bit entry */
    CHECK_EQ(fixup_variante(SIN_R_ABS + 4, 4, 0, &err), LX_E_UNSUPPORTED);          /* 03h to a forwarder */
    CHECK_EQ(fixup_variante(SIN_R_ABS + 4, 5, 0, &err), LX_E_CORRUPT);              /* 03h to an unused entry */
    CHECK_EQ(fixup_variante(SIN_R_ABS + 4, 99, 0, &err), LX_E_CORRUPT);             /* 03h outside the table */
    CHECK_EQ(fixup_variante(SIN_R_LISTA + 3, 3, 0, &err), LX_E_CORRUPT);            /* nonexistent object */
    CHECK_EQ(fixup_variante(SIN_R_ORD8 + 4, 3, 0, &err), LX_E_CORRUPT);             /* nonexistent module */
    CHECK_EQ(fixup_variante(SIN_R_ORD8 + 4, 0, 0, &err), LX_E_CORRUPT);             /* module 0 */
    CHECK_EQ(fixup_variante(SIN_R_NOMBRE + 5, 0x40, 0, &err), LX_E_CORRUPT);        /* name outside the table */
    CHECK_EQ(fixup_variante(SIN_R_ORD8 + 2, 0x00, 0, &err), LX_OK);                 /* source 0 */
    CHECK_EQ(fixup_variante(SIN_R_ORD8 + 2, 0xFC, 0, &err), LX_OK);                 /* -4 + 1 high byte: */
    CHECK_EQ(fixup_variante(SIN_R_ORD8 + 3, 0x10, 0, &err), LX_E_CORRUPT);          /* 10FCh: outside the page */
    err = 0;
    CHECK_EQ(fixup_variante(SIN_R_LISTA, 0x27, 42, &err), LX_E_RESOLVE);            /* resolve fails */
    CHECK_EQ(err, 42);
}

/* --- Spec H6b, R2 (D-273): 16-bit fixups -------------------------------------- */

#include "sintetico16.h"

static const uint32_t bases16[3] = { 0x10000, 0x20000, 0x30000 };
static int alias_llamadas, alias_imp, alias_falla;
static uint32_t alias_flat;

/* The compatibility mapping, as lib/os2exec computes it (test value). */
static int alias16(void *arg, uint32_t imp, uint32_t flat, uint32_t *selofs)
{
    (void)arg;
    alias_llamadas++;
    alias_imp = (int)imp;
    alias_flat = flat;
    if (alias_falla)
        return alias_falla;
    *selofs = ((flat >> 13) | 7u) << 16 | (flat & 0xFFFFu);
    return 0;
}

static int resolver16(void *arg, uint32_t mod, const char *name, size_t nlen, uint32_t ordinal, uint32_t *value)
{
    (void)arg;
    (void)name;
    (void)nlen;
    (void)mod;
    *value = 0x00440000u + ordinal;
    return 0;
}

/* Applies the fixups of one page of a copy of sintetico16.dll with byte off
 * set to valor (off 0: unchanged). */
static int pagina16(size_t off, uint8_t valor, uint32_t obj, uint8_t pag[LX_PAGE_SIZE], int *err, int con_alias,
                    uint32_t sel32)
{
    struct lx_module m;
    struct lx_reloc r = { bases16, resolver16, 0, con_alias ? alias16 : 0, sel32 };
    uint8_t *b = ASIGNADO(malloc(sint16_len));
    int e;

    memcpy(b, sint16, sint16_len);
    if (off != 0)
        b[off] = valor;
    memset(pag, 0, LX_PAGE_SIZE);
    e = lx_open(&m, b, sint16_len);
    if (e == LX_OK)
        e = lx_fixups(&m, obj, 1, &r, pag, err);
    free(b);
    return e;
}

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void fixups16(void)
{
    uint8_t pag[LX_PAGE_SIZE];
    int err = 0;

    /* 13h, internal and by ordinal: the value of alias16 at the site. */
    alias_llamadas = 0;
    CHECK_EQ(pagina16(0, 0, 1, pag, &err, 1, 0x5B), LX_OK);
    CHECK_EQ(alias_llamadas, 2);
    CHECK_EQ(le32(pag + 0x10), (((0x20010u >> 13) | 7u) << 16) | 0x0010u);
    CHECK_EQ(le32(pag + 0x20), (((0x440004u >> 13) | 7u) << 16) | 0x0004u);
    CHECK_EQ(alias_imp, 1);
    /* 06h inside the alias object: 32-bit offset and the selector. */
    CHECK_EQ(pagina16(0, 0, 2, pag, &err, 1, 0x5B), LX_OK);
    CHECK_EQ(le32(pag + 0x08), 0x10123u);
    CHECK_EQ(pag[0x0C] | pag[0x0D] << 8, 0x5Bu);
    CHECK_EQ(pag[0x0E], 0);
}

static void rechazos16(void)
{
    uint8_t pag[LX_PAGE_SIZE];
    int err = 0;

    /* Without the callbacks of the caller, nothing of 16 bits is admitted. */
    CHECK_EQ(pagina16(0, 0, 1, pag, &err, 0, 0x5B), LX_E_UNSUPPORTED);
    CHECK_EQ(pagina16(0, 0, 2, pag, &err, 1, 0), LX_E_UNSUPPORTED);
    /* 13h to an object without the alias flag, and at 64 KB. */
    CHECK_EQ(pagina16(S16_R13_INT + 4, 3, 1, pag, &err, 1, 0x5B), LX_E_UNSUPPORTED);
    CHECK_EQ(pagina16(S16_R13_INT + 7, 1, 1, pag, &err, 1, 0x5B), LX_E_UNSUPPORTED);   /* offset 0x10010 */
    /* Other sources: 12h (selector with alias), 03h without alias, 05h, and chained. */
    CHECK_EQ(pagina16(S16_R13_INT, 0x12, 1, pag, &err, 1, 0x5B), LX_E_UNSUPPORTED);
    CHECK_EQ(pagina16(S16_R13_INT, 0x03, 1, pag, &err, 1, 0x5B), LX_E_UNSUPPORTED);
    CHECK_EQ(pagina16(S16_R13_INT, 0x05, 1, pag, &err, 1, 0x5B), LX_E_UNSUPPORTED);
    CHECK_EQ(pagina16(S16_R13_INT + 1, 0x18, 1, pag, &err, 1, 0x5B), LX_E_UNSUPPORTED);
    /* 13h to an import by name and to an entry. */
    CHECK_EQ(pagina16(S16_R13_ORD + 1, 0x02, 1, pag, &err, 1, 0x5B), LX_E_UNSUPPORTED);
    CHECK_EQ(pagina16(S16_R13_ORD + 1, 0x03, 1, pag, &err, 1, 0x5B), LX_E_UNSUPPORTED);
    /* 06h with alias, to data, to the alias object itself, and outside an alias object. */
    CHECK_EQ(pagina16(S16_R06, 0x16, 2, pag, &err, 1, 0x5B), LX_E_UNSUPPORTED);
    CHECK_EQ(pagina16(S16_R06 + 4, 3, 2, pag, &err, 1, 0x5B), LX_E_UNSUPPORTED);
    CHECK_EQ(pagina16(S16_R06 + 4, 2, 2, pag, &err, 1, 0x5B), LX_E_UNSUPPORTED);
    CHECK_EQ(pagina16(S16_O_OBJ + 24 + 9, 0x00, 2, pag, &err, 1, 0x5B), LX_E_UNSUPPORTED);
    /* The caller rejects the executable target: LX_E_RESOLVE with its code. */
    alias_falla = 77;
    CHECK_EQ(pagina16(0, 0, 1, pag, &err, 1, 0x5B), LX_E_RESOLVE);
    CHECK_EQ(err, 77);
    alias_falla = 0;
}

/* D-273 (1): lx_check_fixups walks the whole module without writing and
 * names where the first rejection is. */
static void verificar16(void)
{
    struct lx_module m;
    struct lx_reloc r = { bases16, resolver16, 0, alias16, 0x5B };
    uint8_t *b = ASIGNADO(malloc(sint16_len));
    uint32_t obj, page;
    int err;

    memcpy(b, sint16, sint16_len);
    CHECK_EQ(lx_open(&m, b, sint16_len), LX_OK);
    CHECK_EQ(lx_check_fixups(&m, &r, &err, &obj, &page), LX_OK);
    CHECK_EQ(obj, 0);
    /* The 06h of object 2 to data: rejected at object 2, page 1. */
    b[S16_R06 + 4] = 3;
    CHECK_EQ(lx_open(&m, b, sint16_len), LX_OK);
    CHECK_EQ(lx_check_fixups(&m, &r, &err, &obj, &page), LX_E_UNSUPPORTED);
    CHECK_EQ(obj, 2);
    CHECK_EQ(page, 1);
    /* The module image does not change: the check writes nothing. */
    b[S16_R06 + 4] = 1;
    CHECK(memcmp(b, sint16, sint16_len) == 0);
    free(b);
}

/* --- R4: entries, names and imports -------------------------------------------- */

/* True if (p, n) is the string s. */
static int es(const char *p, size_t n, const char *s)
{
    return n == strlen(s) && memcmp(p, s, n) == 0;
}

static void nombres_hello(void)
{
    struct lx_module m;
    struct lx_entry e;
    const char *n;
    size_t l;
    uint32_t ord;

    CHECK_EQ(lx_open(&m, hello, hello_len), LX_OK);
    CHECK_EQ(lx_module_name(&m, &n, &l), LX_OK);
    CHECK(es(n, l, "HELLO.EXE"));
    CHECK_EQ(lx_import_count(&m), 2);
    CHECK_EQ(lx_import_module(&m, 1, &n, &l), LX_OK);
    CHECK(es(n, l, "DOSCALLS"));
    CHECK_EQ(lx_import_module(&m, 2, &n, &l), LX_OK);
    CHECK(es(n, l, "NLS"));
    CHECK_EQ(lx_import_module(&m, 0, &n, &l), LX_E_RANGE);
    CHECK_EQ(lx_import_module(&m, 3, &n, &l), LX_E_RANGE);
    CHECK_EQ(lx_entry(&m, 1, &e), LX_E_RANGE);  /* empty entry table */
    CHECK_EQ(lx_export_by_name(&m, "HELLO.EXE", 9, &ord), LX_E_RANGE);
}

/* Test DOSCALLS: 32-bit entries in object 1 (DosSleep, 0xE5, since Spec ST;
 * the provisional entries since Spec H6, R2), separated by unused bundles
 * (wdump listing). */
/*
 * Spec H7b, R1: how many jmp rel32 (E9) of the first 32 bytes at desde, in object 1, land on
 * destino. The bytes come from the linked DLL; the offsets, from the map of wlink.
 */
static int salta_a(const struct lx_module *m, uint32_t desde, uint32_t destino)
{
    static uint8_t pag[2][LX_PAGE_SIZE];
    uint32_t p = desde / LX_PAGE_SIZE, i, o;
    int n = 0;

    if (lx_page(m, 1, p + 1, pag[0]) != LX_OK)
        return -1;
    if (lx_page(m, 1, p + 2, pag[1]) != LX_OK)
        memset(pag[1], 0, LX_PAGE_SIZE);
    for (i = 0; i < 32; i++) {
        const uint8_t *b = &pag[0][0] + (desde % LX_PAGE_SIZE) + i;
        int32_t rel;

        if (*b != 0xE9)
            continue;
        o = desde + i;
        rel = (int32_t)((uint32_t)b[1] | (uint32_t)b[2] << 8 | (uint32_t)b[3] << 16 | (uint32_t)b[4] << 24);
        n += o + 5u + (uint32_t)rel == destino;
    }
    return n;
}

static void entradas_doscalls(void)
{
    static const struct { uint32_t ord, off; } esperadas[] = {
        /* Since Spec S10 (R7) also DosResumeThread (0xED) and DosCreateThread (0x137); since Spec S12
         * (R4), DosOpen (0x111) and DosRead (0x119). Since Spec H6 (R2) the stubs of the provisional
         * entries (0xDA, 0xDB, 0xDF, 0xE6, ...) come first in ordinal order, 13 bytes each. Since Spec
         * H7 (R2), DosKillProcess (0xEB), DosWaitChild (0x118) and DosExecPgm (0x11B); since R3, DosSetFHState
         * (0xDD), DosDupHandle (0x104) and DosQueryFHState (0x114), and DosSetRelMaxFH is no longer provisional;
         * since R4, DosCreatePipe (0xEF), so the stubs after it move 13 bytes. Since Spec H7b (R1),
         * DosExit (0xEA) is not here: 234 exports its wrapper (checked below). That 0xEB stays at
         * 0x68 only checks that the layout of the stubs is stable; it does not show that the
         * remote stub of 234 exists or works (test_h7b.py of stubgen and the tests of DosExit
         * and S13 in A and B cover that). Since Spec H10 (H10b), DosSetDefaultDisk (0xDC) comes in, so
         * the stubs after it move 13 bytes; 264, 265 and 274 are local (no stub) and 270 and 278 are
         * provisional (a stub each), so from 0x111 on the layout is the same as before, except 0x114,
         * which has 274 less before it. Since Spec SG (R2), 0xDF, 0x103 and 0x117 are local (no stub),
         * so the stubs after each one move back 13 bytes; since R3, 0xDA and 0xDB too, and 0x10F, which had no stub;
         * since R4, 0x10E too, and 0xE2, which had no stub. */
        { 0xDC, 0x00 }, { 0xDD, 0x0D }, { 0xE0, 0x1A }, { 0xE5, 0x27 }, { 0xEB, 0x4E }, { 0xED, 0x5B },
        { 0xEF, 0x68 }, { 0xFE, 0x75 }, { 0x100, 0x82 }, { 0x101, 0x8F }, { 0x104, 0x9C }, { 0x111, 0xB6 },
        { 0x114, 0xD0 }, { 0x118, 0xEA }, { 0x119, 0xF7 }, { 0x11A, 0x104 }, { 0x11B, 0x111 }, { 0x123, 0x11E },
        { 0x12B, 0x12B }, { 0x130, 0x138 }, { 0x137, 0x152 },
    };
    struct lx_module m;
    struct lx_entry e;
    const char *n;
    size_t l;
    uint32_t i, ord, total = 0;

    CHECK_EQ(lx_open(&m, doscalls, doscalls_len), LX_OK);
    CHECK_EQ(lx_module_name(&m, &n, &l), LX_OK);
    CHECK(es(n, l, "DOSCALLS.DLL"));
    CHECK_EQ(lx_import_count(&m), 0);
    for (i = 0; i < sizeof esperadas / sizeof esperadas[0]; i++) {
        CHECK_EQ(lx_entry(&m, esperadas[i].ord, &e), LX_OK);
        CHECK_EQ(e.type, LX_ENTRY_32);
        CHECK_EQ(e.obj, 1);
        CHECK_EQ(e.off, esperadas[i].off);
        CHECK_EQ(e.flags & 0x01, 0x01);  /* exported (LX §2.8.4) */
    }
    /* Since Spec S10 (R6) also the local APIs 454 and 455 (guest/doscalls/tlm.c), exported. */
    for (ord = 454; ord <= 455; ord++) {
        CHECK_EQ(lx_entry(&m, ord, &e), LX_OK);
        CHECK_EQ(e.type, LX_ENTRY_32);
        CHECK_EQ(e.flags & 0x01, 0x01);
    }
    /* Since Spec H6b (R4) also the local APIs 425 and 426 (guest/doscalls/flatsel.asm), exported. */
    for (ord = 425; ord <= 426; ord++) {
        CHECK_EQ(lx_entry(&m, ord, &e), LX_OK);
        CHECK_EQ(e.type, LX_ENTRY_32);
        CHECK_EQ(e.flags & 0x01, 0x01);
    }
    /* Since Spec H7b (R1) also the local APIs 354 to 356 (guest/doscalls/xcpt.c), exported;
     * 357 was a provisional entry and is local now. */
    for (ord = 354; ord <= 357; ord++) {
        CHECK_EQ(lx_entry(&m, ord, &e), LX_OK);
        CHECK_EQ(e.type, LX_ENTRY_32);
        CHECK_EQ(e.flags & 0x01, 0x01);
    }
    /* Spec H7b, R4 (D-304): 378 (guest/doscalls/senales.c) and the remote 418, exported. */
    CHECK_EQ(lx_entry(&m, 378, &e), LX_OK);
    CHECK_EQ(e.flags & 0x01, 0x01);
    CHECK_EQ(lx_entry(&m, 418, &e), LX_OK);
    CHECK_EQ(e.flags & 0x01, 0x01);
    /* Spec H7b, R1 (implementation decision 1): 234 exports exactly the wrapper, at the offset
     * of dos_exit_envoltorio in the map of wlink (doscalls_simbolos.h, generated by
     * scripts/stubgen.sh), and the wrapper holds a jmp rel32 to the remote stub DosExit. */
    CHECK_EQ(lx_entry(&m, 234, &e), LX_OK);
    CHECK_EQ(e.type, LX_ENTRY_32);
    CHECK_EQ(e.obj, 1);
    CHECK_EQ(e.flags & 0x01, 0x01);
    CHECK_EQ(e.off, DOSCALLS_OFF_ENVOLTORIO);
    CHECK_EQ(salta_a(&m, DOSCALLS_OFF_ENVOLTORIO, DOSCALLS_OFF_DOSEXIT), 1);
    for (ord = 1; ord < 0x400; ord++)
        total += lx_entry(&m, ord, &e) == LX_OK;
    CHECK_EQ(total, 62);   /* since Spec S10 (R6b) also DosQueryMem (306); since R7, 237 and 311; since R8, 349; since Spec SM, 331, 333, 334, 335 and 336; since Spec S12 (R4), 273 and 281; since Spec H6 (R2), the 15 provisional entries; since Spec H6b (R4), 425 and 426; since Spec H7 (R1), 320; since R2, 235, 280 and 283; since R3, 221, 260 and 276; since R4, 239; since Spec H7b (R1), 354, 355 and 356 (357, no longer provisional); since R4, 378 and 418; since Spec H10 (H10b), 220, 228, 255, 270 and 278; since Spec SG (R2), 110; since R3, 271; since R4, 226 */
    CHECK_EQ(lx_entry(&m, 0, &e), LX_E_RANGE);
    CHECK_EQ(lx_entry(&m, 0xE1, &e), LX_E_RANGE);
    CHECK_EQ(lx_export_by_name(&m, "DOSCALLS.DLL", 12, &ord), LX_E_RANGE);
}

static void entradas_sintetico(void)
{
    struct lx_module m;
    struct lx_entry e;
    const char *n;
    size_t l;
    uint32_t ord = 0;
    int sobrecarga = -1;
    uint8_t *b;

    CHECK_EQ(lx_open(&m, sint, sint_len), LX_OK);
    CHECK_EQ(lx_module_name(&m, &n, &l), LX_OK);
    CHECK(es(n, l, "SINTETICO"));

    CHECK_EQ(lx_entry(&m, 1, &e), LX_OK);
    CHECK(e.type == LX_ENTRY_32 && e.obj == 1 && e.off == 0x100 && e.flags == 0x01);
    CHECK_EQ(lx_entry(&m, 2, &e), LX_OK);  /* absolute (LX §2.8.4) */
    CHECK(e.type == LX_ENTRY_32 && e.obj == 0 && e.off == 0xCAFE0000u);
    CHECK_EQ(lx_entry(&m, 3, &e), LX_E_UNSUPPORTED);  /* 16 bits */
    CHECK_EQ(lx_entry(&m, 4, &e), LX_OK);
    CHECK(e.type == LX_ENTRY_FWD && e.flags == LX_FWD_BY_ORDINAL && e.mod == 1 && e.value == 77);
    CHECK_EQ(lx_entry(&m, 5, &e), LX_E_RANGE);  /* unused */
    CHECK_EQ(lx_entry(&m, 6, &e), LX_OK);       /* bundle with 80h */
    CHECK(e.type == LX_ENTRY_32 && e.obj == 2 && e.off == 0x10);
    CHECK_EQ(lx_entry(&m, 7, &e), LX_OK);
    CHECK(e.type == LX_ENTRY_FWD && e.flags == 0 && e.mod == 2 && e.value == 1);
    CHECK_EQ(lx_entry(&m, 8, &e), LX_E_RANGE);

    /* Resident (except the first) and then non-resident; byte by byte. */
    CHECK_EQ(lx_export_by_name(&m, "Exportada", 9, &ord), LX_OK);
    CHECK_EQ(ord, 1);
    CHECK_EQ(lx_export_by_name(&m, "Absoluta", 8, &ord), LX_OK);
    CHECK_EQ(ord, 2);
    CHECK_EQ(lx_export_by_name(&m, "NoResidente", 11, &ord), LX_OK);
    CHECK_EQ(ord, 6);
    CHECK_EQ(lx_export_by_name(&m, "exportada", 9, &ord), LX_OK);
    CHECK_EQ(ord, 7);
    CHECK_EQ(lx_export_by_name(&m, "EXPORTADA", 9, &ord), LX_E_RANGE);
    CHECK_EQ(lx_export_by_name(&m, "Exportad", 8, &ord), LX_E_RANGE);
    CHECK_EQ(lx_export_by_name(&m, "SINTETICO", 9, &ord), LX_E_RANGE);

    CHECK_EQ(lx_import_count(&m), 2);
    CHECK_EQ(lx_import_module(&m, 2, &n, &l), LX_OK);
    CHECK(es(n, l, "MODB"));
    CHECK_EQ(lx_import_proc(&m, 1, &n, &l, &sobrecarga), LX_OK);
    CHECK(es(n, l, "Nombre"));
    CHECK_EQ(sobrecarga, 1);
    CHECK_EQ(lx_import_proc(&m, 0, &n, &l, &sobrecarga), LX_OK);  /* null entry */
    CHECK_EQ(l, 0);
    CHECK_EQ(sobrecarga, 0);
    CHECK_EQ(lx_import_proc(&m, 100, &n, &l, &sobrecarga), LX_E_RANGE);

    /* Test 4, R4 part: nonexistent bundle type and object out of range in a
     * 32-bit bundle. */
    b = ASIGNADO(malloc(sint_len));
    memcpy(b, sint, sint_len);
    b[SIN_O_ENT + 1] = 0x05;
    CHECK_EQ(lx_open(&m, b, sint_len), LX_E_CORRUPT);
    memcpy(b, sint, sint_len);
    b[SIN_O_ENT + 2] = 3;
    CHECK_EQ(lx_open(&m, b, sint_len), LX_E_CORRUPT);
    free(b);
}

/* --- S6a-2, R2: EXEPACK:1 of lxLite (D-176) ------------------------------------ */

/* Page table entry n (1-based) of an LX with an MZ stub: offset of the entry. */
static size_t entrada_pagina(const uint8_t *b, uint32_t n)
{
    uint32_t h = lee32(b, 0x3C);

    return h + lee32(b, h + 0x48) + (size_t)(n - 1) * 8;
}

/* File offset of the iterated records of page entry n. */
static size_t registros_pagina(const uint8_t *b, uint32_t n)
{
    uint32_t h = lee32(b, 0x3C);

    return lee32(b, h + 0x4C) + (lee32(b, entrada_pagina(b, n)) << lee32(b, h + 0x2C));
}

/* Every page of EXEPK1.EXE (4 of them iterated, ending with #ITERATIONS = 0
 * and one record of 4076 bytes) expands to the page of EXEPACK.EXE. */
static void exepack1_real(void)
{
    struct lx_module a, b;
    uint8_t pa[LX_PAGE_SIZE], pb[LX_PAGE_SIZE];
    uint32_t obj, p, iteradas = 0;
    struct lx_object o;

    CHECK_EQ(lx_open(&a, exepack, exepack_len), LX_OK);
    CHECK_EQ(lx_open(&b, exepk1, exepk1_len), LX_OK);
    for (obj = 1; obj <= lx_object_count(&b); obj++) {
        CHECK_EQ(lx_object(&b, obj, &o), LX_OK);
        for (p = 1; p <= (o.vsize + LX_PAGE_SIZE - 1) / LX_PAGE_SIZE; p++) {
            memset(pa, 0x11, sizeof pa);
            memset(pb, 0x22, sizeof pb);
            CHECK_EQ(lx_page(&a, obj, p, pa), LX_OK);
            CHECK_EQ(lx_page(&b, obj, p, pb), LX_OK);
            CHECK(memcmp(pa, pb, sizeof pa) == 0);
        }
    }
    for (p = 1; p <= 6; p++)
        iteradas += (exepk1[entrada_pagina(exepk1, p) + 6] == 0x01);
    CHECK_EQ(iteradas, 4);
}

/* lx_page of object 2, page 3 of a copy of EXEPK1.EXE changed by f (page
 * entry 4: records 5×4 bytes and 1×4076 bytes, then 00 00). */
static int pk1_variante(void (*f)(uint8_t *b, size_t e, size_t r), uint8_t pag[LX_PAGE_SIZE])
{
    struct lx_module m;
    uint8_t *b = ASIGNADO(malloc(exepk1_len));
    int err;

    memcpy(b, exepk1, exepk1_len);
    f(b, entrada_pagina(b, 4), registros_pagina(b, 4));
    err = lx_open(&m, b, exepk1_len);
    if (err == LX_OK)
        err = lx_page(&m, 2, 3, pag);
    free(b);
    return err;
}

static void sin_terminador(uint8_t *b, size_t e, size_t r) { (void)r; pon16(b, e + 4, b[e + 4] + 256 * b[e + 5] - 2); }
static void corta_registro(uint8_t *b, size_t e, size_t r) { (void)r; pon16(b, e + 4, b[e + 4] + 256 * b[e + 5] - 3); }
static void medio_terminador(uint8_t *b, size_t e, size_t r) { (void)r; pon16(b, e + 4, b[e + 4] + 256 * b[e + 5] - 1); }
static void largo_excesivo(uint8_t *b, size_t e, size_t r) { (void)e; pon16(b, r + 8 + 2, 4097); }
static void largo_maximo(uint8_t *b, size_t e, size_t r) { (void)e; pon16(b, r + 8 + 2, 4096); }
static void expansion_excesiva(uint8_t *b, size_t e, size_t r) { (void)e; pon16(b, r + 8, 2); }
static void cero_al_medio(uint8_t *b, size_t e, size_t r) { (void)e; pon16(b, r + 8, 0); }
static void final_sin_largo(uint8_t *b, size_t e, size_t r) { pon16(b, r + b[e + 4] + 256 * b[e + 5] - 2, 1); }

/* Mutations that try to go past the limits of D-176. */
static void exepack1_limites(void)
{
    uint8_t pag[LX_PAGE_SIZE], plana[LX_PAGE_SIZE];
    struct lx_module a;
    size_t i;
    int ceros = 1;

    CHECK_EQ(lx_open(&a, exepack, exepack_len), LX_OK);
    CHECK_EQ(lx_page(&a, 2, 3, plana), LX_OK);
    /* Without the final 00 00 the records end at the end of the data. */
    CHECK_EQ(pk1_variante(sin_terminador, pag), LX_OK);
    CHECK(memcmp(pag, plana, sizeof pag) == 0);
    /* A record cut by the size of the page; half a terminator. */
    CHECK_EQ(pk1_variante(corta_registro, pag), LX_E_CORRUPT);
    CHECK_EQ(pk1_variante(medio_terminador, pag), LX_E_CORRUPT);
    /* DATA LENGTH above the page; at the page, the data does not fit. */
    CHECK_EQ(pk1_variante(largo_excesivo, pag), LX_E_CORRUPT);
    CHECK_EQ(pk1_variante(largo_maximo, pag), LX_E_CORRUPT);
    /* 2 × 4076 bytes do not fit in what is left of the 4096. */
    CHECK_EQ(pk1_variante(expansion_excesiva, pag), LX_E_CORRUPT);
    /* #ITERATIONS = 0 in the middle: the 20 bytes before it, then zeros. */
    CHECK_EQ(pk1_variante(cero_al_medio, pag), LX_OK);
    CHECK(memcmp(pag, plana, 20) == 0);
    for (i = 20; i < LX_PAGE_SIZE; i++)
        ceros &= pag[i] == 0;
    CHECK(ceros);
    /* A final #ITERATIONS that is not 0 needs its DATA LENGTH. */
    CHECK_EQ(pk1_variante(final_sin_largo, pag), LX_E_CORRUPT);
}

/* --- S6a-2, R3: EXEPACK:2 (D-177) ------------------------------------------------ */

/* Every page of EXEPK2.EXE (5 of them compressed, with the four token types)
 * expands to the page of EXEPACK.EXE. */
static void exepack2_real(void)
{
    struct lx_module a, b;
    uint8_t pa[LX_PAGE_SIZE], pb[LX_PAGE_SIZE];
    uint32_t obj, p, comprimidas = 0;
    struct lx_object o;

    CHECK_EQ(lx_open(&a, exepack, exepack_len), LX_OK);
    CHECK_EQ(lx_open(&b, exepk2, exepk2_len), LX_OK);
    for (obj = 1; obj <= lx_object_count(&b); obj++) {
        CHECK_EQ(lx_object(&b, obj, &o), LX_OK);
        for (p = 1; p <= (o.vsize + LX_PAGE_SIZE - 1) / LX_PAGE_SIZE; p++) {
            memset(pa, 0x11, sizeof pa);
            memset(pb, 0x22, sizeof pb);
            CHECK_EQ(lx_page(&a, obj, p, pa), LX_OK);
            CHECK_EQ(lx_page(&b, obj, p, pb), LX_OK);
            CHECK(memcmp(pa, pb, sizeof pa) == 0);
        }
    }
    for (p = 1; p <= 6; p++)
        comprimidas += (exepk2[entrada_pagina(exepk2, p) + 6] == 0x05);
    CHECK_EQ(comprimidas, 5);
}

/* Token headers (D-177). */
#define LIT(n) (uint8_t)((n) << 2)
#define CORTA(n, l, d) (uint8_t)(1 | (n) << 2 | ((l) - 3) << 4 | ((d) & 1) << 7), (uint8_t)((d) >> 1)
#define MEDIA(l, d) (uint8_t)(2 | ((l) - 3) << 2 | ((d) & 15) << 4), (uint8_t)((d) >> 4)
#define LARGA(n, l, d) (uint8_t)(3 | (n) << 2 | ((l) & 3) << 6), (uint8_t)((l) >> 2 | ((d) & 15) << 4), (uint8_t)((d) >> 4)

/* lx_page of object 1, page 1 of a copy of EXEPK2.EXE whose data are the n
 * bytes of t (written over the data of that page, n at most its size). */
static int pk2_tokens(const uint8_t *t, size_t n, uint8_t pag[LX_PAGE_SIZE])
{
    struct lx_module m;
    uint8_t *b = ASIGNADO(malloc(exepk2_len));
    size_t e, d;
    uint32_t h;
    int err;

    memcpy(b, exepk2, exepk2_len);
    e = entrada_pagina(b, 1);
    h = lee32(b, 0x3C);
    d = lee32(b, h + 0x80) + lee32(b, e);
    memcpy(b + d, t, n);
    pon16(b, e + 4, (uint32_t)n);
    pon16(b, e + 6, 0x05);
    err = lx_open(&m, b, exepk2_len);
    if (err == LX_OK)
        err = lx_page(&m, 1, 1, pag);
    free(b);
    return err;
}

#define PK2(...) pk2_tokens((const uint8_t[]){ __VA_ARGS__ }, sizeof((const uint8_t[]){ __VA_ARGS__ }), pag)

/* 16 repetitions of 255 bytes: 4080 bytes written. */
#define LLENO 0, 255, 'r', 0, 255, 'r', 0, 255, 'r', 0, 255, 'r', 0, 255, 'r', 0, 255, 'r', 0, 255, 'r', \
    0, 255, 'r', 0, 255, 'r', 0, 255, 'r', 0, 255, 'r', 0, 255, 'r', 0, 255, 'r', 0, 255, 'r', 0, 255, 'r', \
    0, 255, 'r'

static int resto_cero(const uint8_t *pag, size_t desde)
{
    size_t i;

    for (i = desde; i < LX_PAGE_SIZE; i++)
        if (pag[i] != 0)
            return 0;
    return 1;
}

/* Valid forms and mutations of the four token types that try to go past the
 * limits of D-177. */
static void exepack2_limites(void)
{
    uint8_t pag[LX_PAGE_SIZE];

    /* Valid: the three ends, overlapping copies and the four types. */
    CHECK_EQ(PK2(LIT(2), 'a', 'b', 0, 0), LX_OK);
    CHECK(pag[0] == 'a' && pag[1] == 'b' && resto_cero(pag, 2));
    CHECK_EQ(PK2(LIT(1), 'a', 0, 0, 0x99), LX_OK);              /* three-byte end code */
    CHECK(pag[0] == 'a' && resto_cero(pag, 1));
    CHECK_EQ(PK2(LIT(1), 'a', 0, 5, 'z'), LX_OK);               /* data run out */
    CHECK(memcmp(pag, "azzzzz", 6) == 0 && resto_cero(pag, 6));
    CHECK_EQ(PK2(CORTA(1, 5, 1), 'x', MEDIA(4, 2), LARGA(2, 7, 3), 'p', 'q', 0, 0), LX_OK);
    CHECK(memcmp(pag, "xxxxxx" "xxxx" "pqxpqxpqx", 19) == 0 && resto_cero(pag, 19));
    CHECK_EQ(PK2(LIT(1), 'k', LARGA(0, 0, 0), 0, 0), LX_OK);    /* Long String of length 0 */
    CHECK(pag[0] == 'k' && resto_cero(pag, 1));

    /* 00: literals or a repetition beyond the data or past 4096. */
    CHECK_EQ(PK2(LIT(5), 'a', 'b'), LX_E_CORRUPT);
    CHECK_EQ(PK2(LLENO, LIT(17), 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17), LX_E_CORRUPT);
    CHECK_EQ(PK2(LLENO, LIT(16), 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16), LX_OK);
    CHECK(pag[4095] == 16);
    CHECK_EQ(PK2(LLENO, 0, 17, 'x'), LX_E_CORRUPT);
    CHECK_EQ(PK2(LIT(1), 'a', 0, 5), LX_E_CORRUPT);             /* repetition without its byte */
    CHECK_EQ(PK2(LIT(1), 'a', 0), LX_E_CORRUPT);                /* half an end */
    /* 01: header cut, literals beyond the data, copy before the start. */
    CHECK_EQ(PK2(LIT(1), 'a', 0x01), LX_E_CORRUPT);
    CHECK_EQ(PK2(CORTA(3, 3, 1), 'a'), LX_E_CORRUPT);
    CHECK_EQ(PK2(LIT(2), 'a', 'b', CORTA(0, 3, 3)), LX_E_CORRUPT);
    CHECK_EQ(PK2(LIT(2), 'a', 'b', CORTA(0, 3, 0)), LX_E_CORRUPT);   /* offset 0 */
    CHECK_EQ(PK2(LLENO, LIT(14), 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, CORTA(0, 3, 1)), LX_E_CORRUPT);
    /* 10: header cut, copy before the start, copy past 4096. */
    CHECK_EQ(PK2(LIT(1), 'a', 0x02), LX_E_CORRUPT);
    CHECK_EQ(PK2(LIT(1), 'a', MEDIA(3, 2)), LX_E_CORRUPT);
    CHECK_EQ(PK2(LLENO, LIT(15), 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, MEDIA(3, 4095)), LX_E_CORRUPT);
    CHECK_EQ(PK2(LLENO, LIT(13), 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, MEDIA(3, 4093)), LX_OK);
    CHECK(pag[4093] == 'r' && pag[4095] == 'r');
    /* 11: header cut, literals beyond the data, copy before the start or past 4096. */
    CHECK_EQ(PK2(LIT(1), 'a', 0x03, 0x00), LX_E_CORRUPT);
    CHECK_EQ(PK2(LARGA(15, 3, 1), 'a', 'b'), LX_E_CORRUPT);
    CHECK_EQ(PK2(LIT(4), 'a', 'b', 'c', 'd', LARGA(0, 3, 5)), LX_E_CORRUPT);
    CHECK_EQ(PK2(LLENO, LARGA(0, 63, 4080)), LX_E_CORRUPT);
    CHECK_EQ(PK2(LLENO, LARGA(0, 16, 4080)), LX_OK);
    CHECK(pag[4095] == 'r');
}

int main(int argc, char **argv)
{
    if (argc != 12) {
        printf("uso: test_lx hello.exe DOSCALLS.DLL hello_iter.exe reloc_b1.dll reloc_b2.dll doscalls_b2.dll "
               "sintetico.dll sintetico16.dll EXEPACK.EXE EXEPK1.EXE EXEPK2.EXE\n");
        return 2;
    }
    hello = cargar(argv[1], &hello_len);
    doscalls = cargar(argv[2], &doscalls_len);
    hello_iter = cargar(argv[3], &hello_iter_len);
    reloc_b1 = cargar(argv[4], &reloc_b1_len);
    reloc_b2 = cargar(argv[5], &reloc_b2_len);
    doscalls_b2 = cargar(argv[6], &doscalls_b2_len);
    sint = cargar(argv[7], &sint_len);
    sint16 = cargar(argv[8], &sint16_len);
    exepack = cargar(argv[9], &exepack_len);
    exepk1 = cargar(argv[10], &exepk1_len);
    exepk2 = cargar(argv[11], &exepk2_len);

    PRUEBA(abre_hello);
    PRUEBA(abre_doscalls);
    PRUEBA(rechazos_encabezado);
    PRUEBA(paginas_hello);
    PRUEBA(paginas_iteradas);
    PRUEBA(rechazos_pagina);
    PRUEBA(exepack1_real);
    PRUEBA(exepack1_limites);
    PRUEBA(exepack2_real);
    PRUEBA(exepack2_limites);
    PRUEBA(enlace_dll);
    PRUEBA(fixups_hello);
    PRUEBA(reubicacion);
    PRUEBA(fixups_sintetico);
    PRUEBA(rechazos_fixup);
    PRUEBA(fixups16);
    PRUEBA(rechazos16);
    PRUEBA(verificar16);
    PRUEBA(nombres_hello);
    PRUEBA(entradas_doscalls);
    PRUEBA(entradas_sintetico);
    return PRUEBA_FIN();
}
