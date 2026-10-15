/*
 * Pruebas del parser LX en el host (Spec S6a, "Pruebas"), bajo ASan y UBSan.
 * Argumentos: hello.exe y la DOSCALLS.DLL de prueba.
 */

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "lx.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

static uint8_t *hello, *doscalls, *hello_iter, *reloc_b1, *reloc_b2, *doscalls_b2;
static size_t hello_len, doscalls_len, hello_iter_len, reloc_b1_len, reloc_b2_len, doscalls_b2_len;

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

int main(int argc, char **argv)
{
    if (argc != 7) {
        printf("uso: test_lx hello.exe DOSCALLS.DLL hello_iter.exe reloc_b1.dll reloc_b2.dll doscalls_b2.dll\n");
        return 2;
    }
    hello = cargar(argv[1], &hello_len);
    doscalls = cargar(argv[2], &doscalls_len);
    hello_iter = cargar(argv[3], &hello_iter_len);
    reloc_b1 = cargar(argv[4], &reloc_b1_len);
    reloc_b2 = cargar(argv[5], &reloc_b2_len);
    doscalls_b2 = cargar(argv[6], &doscalls_b2_len);

    PRUEBA(abre_hello);
    PRUEBA(abre_doscalls);
    PRUEBA(rechazos_encabezado);
    PRUEBA(paginas_hello);
    PRUEBA(paginas_iteradas);
    PRUEBA(rechazos_pagina);
    PRUEBA(enlace_dll);
    return PRUEBA_FIN();
}
