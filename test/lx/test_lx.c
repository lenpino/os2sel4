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

static uint8_t *hello, *doscalls;
static size_t hello_len, doscalls_len;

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

int main(int argc, char **argv)
{
    if (argc != 3) {
        printf("uso: test_lx hello.exe DOSCALLS.DLL\n");
        return 2;
    }
    hello = cargar(argv[1], &hello_len);
    doscalls = cargar(argv[2], &doscalls_len);

    PRUEBA(abre_hello);
    PRUEBA(abre_doscalls);
    PRUEBA(rechazos_encabezado);
    return PRUEBA_FIN();
}
