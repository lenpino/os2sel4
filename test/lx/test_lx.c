/*
 * Pruebas del parser LX en el host (Spec S6a, "Pruebas"), bajo ASan y UBSan.
 * Argumentos: hello.exe y la DOSCALLS.DLL de prueba.
 */

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "lx.h"
#include "prueba.h"
#include "sintetico.h"

int prueba_fallas;
int prueba_checks;

static uint8_t *hello, *doscalls, *hello_iter, *reloc_b1, *reloc_b2, *doscalls_b2, *sint;
static size_t hello_len, doscalls_len, hello_iter_len, reloc_b1_len, reloc_b2_len, doscalls_b2_len, sint_len;

#define B1 0x1D000000u  /* bases de prueba de test/lx/Makefile */
#define B2 0x2D350000u
#define DOSCALLS_BASE 0x1C000000u  /* guest/doscalls/README.md */
#define MF_INTERNAL_FIXUPS_APPLIED 0x10u  /* LX §2.2 */

#define HDR 0x80u  /* encabezado LX de hello.exe (Datos de partida) */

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
    b = malloc((size_t)n);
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

/* Copia de hello.exe en un búfer propio (para que ASan vigile sus bordes). */
static uint8_t *copia_hello(void)
{
    uint8_t *b = malloc(hello_len);

    memcpy(b, hello, hello_len);
    return b;
}

/* --- R1: apertura y validación --------------------------------------------- */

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

/* Variante de hello.exe con un campo de 16 o 32 bits cambiado. */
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

/* Prueba 4, parte de R1: rechazos del encabezado (LX §2.1 y §2.2). */
static void rechazos_encabezado(void)
{
    uint32_t flags = lee32(hello, HDR + 0x10);
    struct lx_module m;
    uint8_t *b;

    CHECK_EQ(variante(HDR + 0x08, 16, 0x01), LX_E_UNSUPPORTED);           /* CPU 01h */
    CHECK_EQ(variante(HDR + 0x0A, 16, 0x02), LX_E_UNSUPPORTED);           /* OS 02h */
    CHECK_EQ(variante(HDR + 0x02, 16, 0x0001), LX_E_UNSUPPORTED);         /* orden de bytes 01h */
    CHECK_EQ(variante(HDR + 0x04, 32, 1), LX_E_UNSUPPORTED);              /* nivel 1 */
    CHECK_EQ(variante(HDR + 0x10, 32, flags | 0x00020000u), LX_E_UNSUPPORTED);  /* PDD */
    CHECK_EQ(variante(HDR + 0x10, 32, flags | 0x00002000u), LX_E_UNSUPPORTED);  /* no cargable */
    CHECK_EQ(variante(HDR + 0x28, 32, 8192), LX_E_UNSUPPORTED);           /* página de 8192 */
    CHECK_EQ(variante(0x18, 16, 0x001C), LX_E_MAGIC);                     /* MZ con 18h != 40h */
    CHECK_EQ(variante(HDR, 16, 'L' | 'E' << 8), LX_E_MAGIC);             /* firma LE */
    CHECK_EQ(variante(0x3C, 32, (uint32_t)hello_len), LX_E_TRUNC);        /* 3Ch fuera del búfer */
    CHECK_EQ(variante(HDR + 0x44, 32, 0x10000000u), LX_E_TRUNC);          /* demasiados objetos */
    CHECK_EQ(variante(HDR + 0x18, 32, 3), LX_E_CORRUPT);                  /* objeto de EIP inexistente */
    CHECK_EQ(variante(HDR + 0x20, 32, 0), LX_E_CORRUPT);                  /* EXE sin objeto de ESP */

    /* Truncado dentro del encabezado LX. */
    b = copia_hello();
    CHECK_EQ(lx_open(&m, b, HDR + 0x40), LX_E_TRUNC);
    CHECK_EQ(lx_open(&m, b, 0x20), LX_E_TRUNC);
    free(b);
}

/* --- R2: páginas ------------------------------------------------------------ */

#define DATA_PAGES 0x230u    /* DATA PAGES OFFSET de hello.exe */
#define PAGE_TBL (HDR + 0xF4u)  /* OBJECT PAGE TABLE OFF, relativo al encabezado */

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
    /* Objeto 2: 0x106A0 bytes, una entrada; páginas 2 a 17 implícitas en
     * ceros (LX §2.4) y la 18 fuera del tamaño virtual. */
    for (p = 2; p <= 17; p++) {
        memset(pag, 0xEE, sizeof pag);
        CHECK_EQ(lx_page(&m, 2, p, pag), LX_OK);
        CHECK(es_cero(pag, sizeof pag));
    }
    CHECK_EQ(lx_page(&m, 2, 18, pag), LX_E_RANGE);
    CHECK_EQ(lx_page(&m, 1, 4, pag), LX_E_RANGE);  /* 0x275B bytes: 3 páginas */
    CHECK_EQ(lx_page(&m, 1, 0, pag), LX_E_RANGE);
    CHECK_EQ(lx_page(&m, 0, 1, pag), LX_E_RANGE);
    CHECK_EQ(lx_page(&m, 3, 1, pag), LX_E_RANGE);
}

/* Prueba 3: hello.exe con sus páginas iteradas (test/lx/iterar.py) da las
 * mismas páginas expandidas. */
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

/* lx_page de una variante: entrada de página i (1..4) cambiada. */
static int pagina_variante(const uint8_t *base, size_t len, uint32_t i, uint32_t off, uint32_t tam, uint32_t tipo,
                           uint32_t obj, uint32_t page)
{
    struct lx_module m;
    uint8_t *b = malloc(len), pag[LX_PAGE_SIZE];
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

/* Prueba 4, parte de R2: tipos de página rechazados y datos inconsistentes. */
static void rechazos_pagina(void)
{
    struct lx_module m;
    uint8_t *b, pag[LX_PAGE_SIZE];
    uint32_t primero;

    CHECK_EQ(pagina_variante(hello, hello_len, 1, 0, 0x1000, 0x04, 1, 1), LX_E_UNSUPPORTED);  /* 04h */
    CHECK_EQ(pagina_variante(hello, hello_len, 1, 0, 0x1000, 0x05, 1, 1), LX_E_UNSUPPORTED);  /* 05h */
    CHECK_EQ(pagina_variante(hello, hello_len, 1, 0, 0x1000, 0x02, 1, 1), LX_E_CORRUPT);      /* inválida */
    CHECK_EQ(pagina_variante(hello, hello_len, 1, 0, 0x1000, 0x06, 1, 1), LX_E_CORRUPT);      /* sin definir */
    CHECK_EQ(pagina_variante(hello, hello_len, 1, 0, 0x1001, 0x00, 1, 1), LX_E_CORRUPT);      /* más de 4096 */
    CHECK_EQ(pagina_variante(hello, hello_len, 1, 0x3000, 0x1000, 0x00, 1, 1), LX_E_TRUNC);   /* fuera del archivo */
    CHECK_EQ(pagina_variante(hello, hello_len, 1, 0, 0, 0x03, 1, 1), LX_OK);                  /* 03h en ceros */
    /* Última entrada del objeto 2 inválida: las páginas implícitas también. */
    CHECK_EQ(pagina_variante(hello, hello_len, 4, 0, 0, 0x02, 2, 2), LX_E_CORRUPT);
    CHECK_EQ(pagina_variante(hello, hello_len, 4, 0, 0, 0x03, 2, 2), LX_OK);

    /* Registros iterados (LX §2.17), sobre la variante iterada. */
    primero = lee32(hello_iter, PAGE_TBL);
    b = malloc(hello_iter_len);
    memcpy(b, hello_iter, hello_iter_len);
    pon16(b, DATA_PAGES + primero + 2, 2049);  /* DATA LENGTH > mitad de página */
    CHECK_EQ(lx_open(&m, b, hello_iter_len), LX_OK);
    CHECK_EQ(lx_page(&m, 1, 1, pag), LX_E_CORRUPT);
    memcpy(b, hello_iter, hello_iter_len);
    pon16(b, DATA_PAGES + primero, 0xFFFF);    /* expansión de más de 4096 */
    CHECK_EQ(lx_open(&m, b, hello_iter_len), LX_OK);
    CHECK_EQ(lx_page(&m, 1, 1, pag), LX_E_CORRUPT);
    memcpy(b, hello_iter, hello_iter_len);
    pon16(b, PAGE_TBL + 4, 3);                 /* data_size corta un registro */
    CHECK_EQ(lx_open(&m, b, hello_iter_len), LX_OK);
    CHECK_EQ(lx_page(&m, 1, 1, pag), LX_E_CORRUPT);
    memcpy(b, hello_iter, hello_iter_len);
    pon32(b, HDR + 0x4C, 0);                   /* sin OBJECT ITER PAGES OFF */
    CHECK_EQ(lx_open(&m, b, hello_iter_len), LX_OK);
    CHECK_EQ(lx_page(&m, 1, 1, pag), LX_E_CORRUPT);
    free(b);
}

/* --- R5: nuevo enlace de las DLL (D-70) -------------------------------------- */

static void enlace_dll(void)
{
    struct lx_module m;
    struct lx_object o1, o2;
    uint32_t i;

    /* DOSCALLS: base propia, distinta de la del EXE, sin el indicador 10h. */
    CHECK_EQ(lx_open(&m, doscalls, doscalls_len), LX_OK);
    CHECK_EQ(m.flags & MF_INTERNAL_FIXUPS_APPLIED, 0);
    CHECK_EQ(lx_object(&m, 1, &o1), LX_OK);
    CHECK_EQ(o1.base, DOSCALLS_BASE);
    CHECK(o1.base != 0x10000);
    CHECK_EQ(lx_open(&m, doscalls_b2, doscalls_b2_len), LX_OK);
    CHECK_EQ(lx_object(&m, 1, &o1), LX_OK);
    CHECK_EQ(o1.base, B2);

    /* reloc: tres objetos (código, datos y el segundo objeto de código),
     * enlazados en B1 y B2, sin el indicador 10h. */
    for (i = 0; i < 2; i++) {
        CHECK_EQ(lx_open(&m, i == 0 ? reloc_b1 : reloc_b2, i == 0 ? reloc_b1_len : reloc_b2_len), LX_OK);
        CHECK_EQ(lx_kind(&m), LX_DLL);
        CHECK_EQ(m.flags & MF_INTERNAL_FIXUPS_APPLIED, 0);
        CHECK_EQ(lx_object_count(&m), 3);
        CHECK_EQ(lx_object(&m, 1, &o1), LX_OK);
        CHECK_EQ(lx_object(&m, 3, &o2), LX_OK);
        CHECK_EQ(o1.base, i == 0 ? B1 : B2);
        CHECK(o1.flags & 0x0004u);  /* ejecutable (LX §2.4) */
        CHECK(o2.flags & 0x0004u);
    }
    /* El puntero de cruce (offsets 0FFEh a 1001h del objeto de datos) apunta
     * a dato_b (offset 1006h). Las bases están alineadas a 64 KB: los dos
     * bytes bajos coinciden y los altos, en la página siguiente, difieren. */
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

/* Resolución de prueba: 0xD0000000 + (mod << 16) + ordinal, o
 * 0xE0000000 + (mod << 16) + largo para un nombre, que se registra. */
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

/* Página expandida con sus fixups aplicados. */
static int pagina_fija(const struct lx_module *m, const struct lx_reloc *r, uint32_t obj, uint32_t page,
                       uint8_t *dst, int *err)
{
    int e = lx_page(m, obj, page, dst);

    return e != LX_OK ? e : lx_fixups(m, obj, page, r, dst, err);
}

/* Prueba 1: los 16 fixups de hello.exe (origen 08h, importación por
 * ordinal; listado de wdump en los Datos de partida). En cada sitio queda el
 * valor resuelto menos la dirección siguiente al campo. */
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
    struct lx_reloc r = { bases, resolver, &reg };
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
        CHECK(memcmp(crudo, fijo, sizeof crudo) == 0);  /* nada más cambió */
    }
    CHECK_EQ(cambiados, 16);
    CHECK_EQ(reg.llamadas, 16);
    /* El objeto 2 y sus páginas implícitas no tienen fixups. */
    CHECK_EQ(pagina_fija(&m, &r, 2, 1, fijo, &err), LX_OK);
    CHECK_EQ(pagina_fija(&m, &r, 2, 5, fijo, &err), LX_OK);
    CHECK_EQ(reg.llamadas, 16);
}

/* Prueba 2: un módulo enlazado en B1 y abierto con las bases de B2 da las
 * mismas páginas que el enlazado en B2, ambos con sus fixups aplicados.
 * wlink deja en cero el campo de los relativos internos (08h) y solo aplica
 * de antemano los absolutos, de modo que la página cruda de B2 coincide
 * salvo en esos sitios (decisión de implementación 6). */
/* Bytes en que difieren dos páginas. */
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
    struct lx_reloc r = { bases2, resolver, &reg };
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
    CHECK_EQ(reg.llamadas, 0);  /* sin importaciones */
    return relativos;
}

static void reubicacion(void)
{
    struct registro_resolve reg = { 0 };
    struct lx_module m;
    uint8_t p1[LX_PAGE_SIZE], p2[LX_PAGE_SIZE];
    uint32_t bases[3] = { B1, B1 + 0x10000, B1 + 0x20000 };
    struct lx_reloc r = { bases, resolver, &reg };
    int err;

    /* En reloc solo difiere de la página cruda el relativo 08h entre
     * objetos (offset 18h del objeto 1), que wlink deja en cero. */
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

/* Módulo sintético: cada tipo de registro de LX §2.12. */
#define SB1 0x00500000u
#define SB2 0x00700000u

static void fixups_sintetico(void)
{
    static const uint32_t bases[2] = { SB1, SB2 };
    struct registro_resolve reg = { 0 };
    struct lx_reloc r = { bases, resolver, &reg };
    struct lx_module m;
    uint8_t pag[LX_PAGE_SIZE];
    int err = -1, i;

    CHECK_EQ(lx_open(&m, sint, sint_len), LX_OK);
    CHECK_EQ(pagina_fija(&m, &r, 1, 1, pag, &err), LX_OK);
    CHECK_EQ(err, 0);
    /* Interno con aditivo de 16 bits y lista de tres orígenes. */
    CHECK_EQ(lee32(pag, 0x10), SB2 + 0x20 + 5);
    CHECK_EQ(lee32(pag, 0x20), SB2 + 0x20 + 5);
    CHECK_EQ(lee32(pag, 0x30), SB2 + 0x20 + 5);
    /* 03h hacia la entrada absoluta 2, con aditivo de 32 bits. */
    CHECK_EQ(lee32(pag, 0x40), 0xCAFE0000u + 0x10);
    /* 03h relativo hacia la entrada 1 (objeto 1, 100h). */
    CHECK_EQ(lee32(pag, 0x50), 0x100u - (0x50 + 4));
    /* Ordinal de 8 bits; nombre con el bit 7 de LEN (sin el bit); ordinal de
     * 32 bits con módulo de 16 bits. */
    CHECK_EQ(lee32(pag, 0x60), 0xD0000000u + (1u << 16) + 0x2A);
    CHECK_EQ(lee32(pag, 0x70), 0xE0000000u + (2u << 16) + 6);
    CHECK_EQ(reg.largo, 6);
    CHECK(memcmp(reg.nombre, "Nombre", 6) == 0);
    CHECK_EQ(lee32(pag, 0x80), 0xD0000000u + (1u << 16) + 0x12345);
    /* Relativo interno con objeto, offset y aditivo de 32 bits. */
    CHECK_EQ(lee32(pag, 0x90), 0x1800u - 0x10 - (0x90 + 4));
    /* Cruce de página: dos bytes en cada página. */
    CHECK_EQ(pag[0xFFE], (SB2 + 0x100) & 0xFF);
    CHECK_EQ(pag[0xFFF], ((SB2 + 0x100) >> 8) & 0xFF);
    for (i = 0; i < 0x10; i++)
        CHECK_EQ(pag[i], 0x10);  /* el resto, sin tocar */
    CHECK_EQ(pagina_fija(&m, &r, 1, 2, pag, &err), LX_OK);
    CHECK_EQ(pag[0], ((SB2 + 0x100) >> 16) & 0xFF);
    CHECK_EQ(pag[1], (SB2 + 0x100) >> 24);
    CHECK_EQ(pag[2], 0x20);
    CHECK_EQ(pagina_fija(&m, &r, 2, 1, pag, &err), LX_OK);
    CHECK_EQ(lee32(pag, 4), SB1 + 0x200 - (SB2 + 4 + 4));
    CHECK_EQ(reg.llamadas, 3);
}

/* Variante del sintético con un byte cambiado; devuelve lx_fixups de la
 * página 1 del objeto 1. */
static int fixup_variante(size_t off, uint8_t valor, int fallar, int *err)
{
    static const uint32_t bases[2] = { SB1, SB2 };
    struct registro_resolve reg = { 0 };
    struct lx_reloc r = { bases, resolver, &reg };
    struct lx_module m;
    uint8_t *b = malloc(sint_len), pag[LX_PAGE_SIZE];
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

/* Prueba 4, parte de R3: fixups rechazados. */
static void rechazos_fixup(void)
{
    struct lx_module m;
    static const uint32_t bases[2] = { 0x10000, 0x20000 };
    struct registro_resolve reg = { 0 };
    struct lx_reloc r = { bases, resolver, &reg };
    uint8_t *b = copia_hello(), pag[LX_PAGE_SIZE];
    size_t primero = HDR + 0x136;  /* FIXUP RECORD TABLE OFF de hello.exe */
    int err;

    /* Sobre hello.exe: origen 05h y fixup encadenado. */
    b[primero] = 0x05;
    CHECK_EQ(lx_open(&m, b, hello_len), LX_OK);
    CHECK_EQ(pagina_fija(&m, &r, 1, 1, pag, &err), LX_E_UNSUPPORTED);
    memcpy(b, hello, hello_len);
    b[primero + 1] |= 0x08;
    CHECK_EQ(lx_open(&m, b, hello_len), LX_OK);
    CHECK_EQ(pagina_fija(&m, &r, 1, 1, pag, &err), LX_E_UNSUPPORTED);
    free(b);

    /* Sobre el sintético. */
    CHECK_EQ(fixup_variante(SIN_R_LISTA, 0x02, 0, &err), LX_E_UNSUPPORTED);         /* selector */
    CHECK_EQ(fixup_variante(SIN_R_LISTA, 0x03, 0, &err), LX_E_UNSUPPORTED);         /* 16:16 */
    CHECK_EQ(fixup_variante(SIN_R_LISTA, 0x06, 0, &err), LX_E_UNSUPPORTED);         /* 16:32 */
    CHECK_EQ(fixup_variante(SIN_R_LISTA, 0x07 | 0x10, 0, &err), LX_E_UNSUPPORTED);  /* alias */
    CHECK_EQ(fixup_variante(SIN_R_LISTA, 0x47, 0, &err), LX_E_CORRUPT);             /* bit sin definir */
    CHECK_EQ(fixup_variante(SIN_R_ABS + 4, 3, 0, &err), LX_E_UNSUPPORTED);          /* 03h a entrada 16 bits */
    CHECK_EQ(fixup_variante(SIN_R_ABS + 4, 4, 0, &err), LX_E_UNSUPPORTED);          /* 03h a forwarder */
    CHECK_EQ(fixup_variante(SIN_R_ABS + 4, 5, 0, &err), LX_E_CORRUPT);              /* 03h a entrada sin uso */
    CHECK_EQ(fixup_variante(SIN_R_ABS + 4, 99, 0, &err), LX_E_CORRUPT);             /* 03h fuera de la tabla */
    CHECK_EQ(fixup_variante(SIN_R_LISTA + 3, 3, 0, &err), LX_E_CORRUPT);            /* objeto inexistente */
    CHECK_EQ(fixup_variante(SIN_R_ORD8 + 4, 3, 0, &err), LX_E_CORRUPT);             /* módulo inexistente */
    CHECK_EQ(fixup_variante(SIN_R_ORD8 + 4, 0, 0, &err), LX_E_CORRUPT);             /* módulo 0 */
    CHECK_EQ(fixup_variante(SIN_R_NOMBRE + 5, 0x40, 0, &err), LX_E_CORRUPT);        /* nombre fuera de la tabla */
    CHECK_EQ(fixup_variante(SIN_R_ORD8 + 2, 0x00, 0, &err), LX_OK);                 /* origen 0 */
    CHECK_EQ(fixup_variante(SIN_R_ORD8 + 2, 0xFC, 0, &err), LX_OK);                 /* -4 + 1 byte de alto: */
    CHECK_EQ(fixup_variante(SIN_R_ORD8 + 3, 0x10, 0, &err), LX_E_CORRUPT);          /* 10FCh: fuera de la página */
    err = 0;
    CHECK_EQ(fixup_variante(SIN_R_LISTA, 0x27, 42, &err), LX_E_RESOLVE);            /* resolve falla */
    CHECK_EQ(err, 42);
}

/* --- R4: entradas, nombres e importaciones ------------------------------------ */

/* Verdadero si (p, n) es la cadena s. */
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
    CHECK_EQ(lx_entry(&m, 1, &e), LX_E_RANGE);  /* tabla de entradas vacía */
    CHECK_EQ(lx_export_by_name(&m, "HELLO.EXE", 9, &ord), LX_E_RANGE);
}

/* DOSCALLS de prueba: diez entradas de 32 bits en el objeto 1, separadas por
 * bundles sin uso (listado de wdump). */
static void entradas_doscalls(void)
{
    static const struct { uint32_t ord, off; } esperadas[] = {
        { 0xE0, 0x00 }, { 0xEA, 0x0D }, { 0xFE, 0x1A }, { 0x100, 0x27 }, { 0x101, 0x34 },
        { 0x11A, 0x41 }, { 0x123, 0x4E }, { 0x12B, 0x5B }, { 0x130, 0x68 },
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
        CHECK_EQ(e.flags & 0x01, 0x01);  /* exportada (LX §2.8.4) */
    }
    for (ord = 1; ord < 0x400; ord++)
        total += lx_entry(&m, ord, &e) == LX_OK;
    CHECK_EQ(total, 10);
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
    CHECK_EQ(lx_entry(&m, 2, &e), LX_OK);  /* absoluta (LX §2.8.4) */
    CHECK(e.type == LX_ENTRY_32 && e.obj == 0 && e.off == 0xCAFE0000u);
    CHECK_EQ(lx_entry(&m, 3, &e), LX_E_UNSUPPORTED);  /* 16 bits */
    CHECK_EQ(lx_entry(&m, 4, &e), LX_OK);
    CHECK(e.type == LX_ENTRY_FWD && e.flags == LX_FWD_BY_ORDINAL && e.mod == 1 && e.value == 77);
    CHECK_EQ(lx_entry(&m, 5, &e), LX_E_RANGE);  /* sin uso */
    CHECK_EQ(lx_entry(&m, 6, &e), LX_OK);       /* bundle con 80h */
    CHECK(e.type == LX_ENTRY_32 && e.obj == 2 && e.off == 0x10);
    CHECK_EQ(lx_entry(&m, 7, &e), LX_OK);
    CHECK(e.type == LX_ENTRY_FWD && e.flags == 0 && e.mod == 2 && e.value == 1);
    CHECK_EQ(lx_entry(&m, 8, &e), LX_E_RANGE);

    /* Residentes (salvo el primero) y luego no residentes; byte a byte. */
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
    CHECK_EQ(lx_import_proc(&m, 0, &n, &l, &sobrecarga), LX_OK);  /* entrada nula */
    CHECK_EQ(l, 0);
    CHECK_EQ(sobrecarga, 0);
    CHECK_EQ(lx_import_proc(&m, 100, &n, &l, &sobrecarga), LX_E_RANGE);

    /* Prueba 4, parte de R4: tipo de bundle inexistente y objeto fuera de
     * rango en un bundle de 32 bits. */
    b = malloc(sint_len);
    memcpy(b, sint, sint_len);
    b[SIN_O_ENT + 1] = 0x05;
    CHECK_EQ(lx_open(&m, b, sint_len), LX_E_CORRUPT);
    memcpy(b, sint, sint_len);
    b[SIN_O_ENT + 2] = 3;
    CHECK_EQ(lx_open(&m, b, sint_len), LX_E_CORRUPT);
    free(b);
}

int main(int argc, char **argv)
{
    if (argc != 8) {
        printf("uso: test_lx hello.exe DOSCALLS.DLL hello_iter.exe reloc_b1.dll reloc_b2.dll doscalls_b2.dll "
               "sintetico.dll\n");
        return 2;
    }
    hello = cargar(argv[1], &hello_len);
    doscalls = cargar(argv[2], &doscalls_len);
    hello_iter = cargar(argv[3], &hello_iter_len);
    reloc_b1 = cargar(argv[4], &reloc_b1_len);
    reloc_b2 = cargar(argv[5], &reloc_b2_len);
    doscalls_b2 = cargar(argv[6], &doscalls_b2_len);
    sint = cargar(argv[7], &sint_len);

    PRUEBA(abre_hello);
    PRUEBA(abre_doscalls);
    PRUEBA(rechazos_encabezado);
    PRUEBA(paginas_hello);
    PRUEBA(paginas_iteradas);
    PRUEBA(rechazos_pagina);
    PRUEBA(enlace_dll);
    PRUEBA(fixups_hello);
    PRUEBA(reubicacion);
    PRUEBA(fixups_sintetico);
    PRUEBA(rechazos_fixup);
    PRUEBA(nombres_hello);
    PRUEBA(entradas_doscalls);
    PRUEBA(entradas_sintetico);
    return PRUEBA_FIN();
}
