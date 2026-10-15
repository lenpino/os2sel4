/*
 * Prueba 5 de S6a (D-72): mutaciones y truncamientos de módulos reales bajo
 * ASan y UBSan. Con semilla fija, 10 000 mutaciones de cada archivo (bytes
 * invertidos, campos de offset y conteo del encabezado al azar, bytes y
 * palabras al azar en las tablas) y truncamientos cada 64 bytes. Cada
 * variante se copia a un búfer de su tamaño exacto, para que ASan detecte
 * cualquier lectura fuera de él, y se recorre con todas las funciones de
 * lib/lx. Ninguna debe caerse y todas deben devolver LX_OK o un error.
 *
 * Uso: test_mutacion ARCHIVO...
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lx.h"

#define MUTACIONES 10000
#define MAX_BASES 1024
#define MAX_OBJS_RECORRIDOS 16
#define MAX_PAGINAS_RECORRIDAS 24
#define MAX_ORDINAL 80

static uint64_t semilla = 0x53364100u;  /* fija */
static unsigned long variantes, abiertas, malas;

static uint32_t azar(void)
{
    semilla = semilla * 6364136223846793005ull + 1442695040888963407ull;
    return (uint32_t)(semilla >> 33);
}

/* Campos de offset y conteo del encabezado LX (LX §2.2). */
static const uint32_t campos[] = {
    0x14, 0x18, 0x1C, 0x20, 0x24, 0x2C, 0x30, 0x38, 0x40, 0x44, 0x48, 0x4C,
    0x58, 0x5C, 0x68, 0x6C, 0x70, 0x74, 0x78, 0x80, 0x88, 0x8C,
};

static void error_valido(int e)
{
    if (e < LX_OK || e > LX_E_RESOLVE) {
        printf("código de error fuera de rango: %d\n", e);
        malas++;
    }
}

static int resolver(void *arg, uint32_t mod, const char *name, size_t nlen, uint32_t ordinal, uint32_t *value)
{
    size_t i;
    uint32_t h = mod ^ ordinal;

    (void)arg;
    for (i = 0; name != NULL && i < nlen; i++)  /* lee todo el nombre */
        h = h * 31 + (uint8_t)name[i];
    *value = h;
    return (h & 0xFF) == 0x5A ? 7 : 0;
}

/* Recorre el módulo con todas las funciones de la interfaz. */
static void ejercitar(const uint8_t *img, size_t len)
{
    static uint32_t bases[MAX_BASES];
    static const char *const nombres[] = { "Prueba", "DOSCALLS", "", "Exportada" };
    struct lx_module m;
    struct lx_object o;
    struct lx_ref eip, esp;
    struct lx_entry ent;
    uint8_t pag[LX_PAGE_SIZE];
    const char *n;
    size_t l;
    uint32_t obj, p, i, ord, nobjs;
    int e, err, sobrecarga;

    variantes++;
    e = lx_open(&m, img, len);
    error_valido(e);
    if (e != LX_OK)
        return;
    abiertas++;
    (void)lx_kind(&m);
    error_valido(lx_start(&m, &eip, &esp));
    error_valido(lx_module_name(&m, &n, &l));
    nobjs = lx_object_count(&m);
    for (i = 0; i < MAX_BASES; i++)
        bases[i] = 0x10000u * (i + 1);
    for (obj = 0; obj <= nobjs + 1 && obj <= MAX_OBJS_RECORRIDOS; obj++) {
        struct lx_reloc r = { bases, resolver, NULL };

        e = lx_object(&m, obj, &o);
        error_valido(e);
        for (p = 0; p <= MAX_PAGINAS_RECORRIDAS; p++) {
            e = lx_page(&m, obj, p, pag);
            error_valido(e);
            if (nobjs <= MAX_BASES) {
                e = lx_fixups(&m, obj, p, &r, pag, &err);
                error_valido(e);
            }
        }
    }
    for (ord = 0; ord <= MAX_ORDINAL; ord++)
        error_valido(lx_entry(&m, ord, &ent));
    for (i = 0; i < sizeof nombres / sizeof nombres[0]; i++)
        error_valido(lx_export_by_name(&m, nombres[i], strlen(nombres[i]), &ord));
    for (i = 0; i <= lx_import_count(&m) + 1 && i < 64; i++)
        error_valido(lx_import_module(&m, i, &n, &l));
    for (i = 0; i < 80; i++)
        error_valido(lx_import_proc(&m, i, &n, &l, &sobrecarga));
}

static void ejercitar_copia(const uint8_t *img, size_t len)
{
    uint8_t *b = malloc(len ? len : 1);

    memcpy(b, img, len);
    ejercitar(b, len);
    free(b);
}

static void mutar(uint8_t *b, size_t len, size_t hdr)
{
    unsigned k, veces = 1 + azar() % 4;
    uint32_t v;
    size_t off;

    for (k = 0; k < veces; k++) {
        switch (azar() % 4) {
        case 0:  /* bytes invertidos */
            b[azar() % len] ^= (uint8_t)(1u << (azar() % 8));
            break;
        case 1:  /* campo de offset o conteo del encabezado */
            off = hdr + campos[azar() % (sizeof campos / sizeof campos[0])];
            if (off + 4 > len)
                break;
            switch (azar() % 6) {
            case 0: v = 0; break;
            case 1: v = (uint32_t)len - azar() % 8; break;
            case 2: v = 0xFFFFFFFFu - azar() % 4; break;
            case 3: v = azar() % 0x400; break;
            case 4: v = 0x80000000u; break;
            default: v = azar(); break;
            }
            b[off] = (uint8_t)v;
            b[off + 1] = (uint8_t)(v >> 8);
            b[off + 2] = (uint8_t)(v >> 16);
            b[off + 3] = (uint8_t)(v >> 24);
            break;
        case 2:  /* byte al azar en las tablas (después del encabezado) */
            off = hdr + 0xB0 + azar() % 0x400;
            if (off < len)
                b[off] = (uint8_t)azar();
            break;
        default:  /* palabra al azar en las tablas */
            off = hdr + 0xB0 + azar() % 0x400;
            if (off + 2 <= len) {
                v = azar();
                b[off] = (uint8_t)v;
                b[off + 1] = (uint8_t)(v >> 8);
            }
            break;
        }
    }
}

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
    if (fread(b, 1, (size_t)n, f) != (size_t)n)
        exit(2);
    fclose(f);
    *len = (size_t)n;
    return b;
}

int main(int argc, char **argv)
{
    int a;

    for (a = 1; a < argc; a++) {
        size_t len, hdr, t;
        uint8_t *orig = cargar(argv[a], &len), *b = malloc(len);
        unsigned long antes = variantes, abiertas_antes = abiertas;
        int i;

        hdr = len >= 0x40 && orig[0] == 'M' && orig[1] == 'Z'
                  ? (size_t)orig[0x3C] | (size_t)orig[0x3D] << 8 | (size_t)orig[0x3E] << 16 | (size_t)orig[0x3F] << 24
                  : 0;
        ejercitar_copia(orig, len);
        for (i = 0; i < MUTACIONES; i++) {
            memcpy(b, orig, len);
            mutar(b, len, hdr);
            ejercitar_copia(b, len);
        }
        for (t = 0; t < len; t += 64)  /* truncamientos */
            ejercitar_copia(orig, t);
        printf("%s: %lu variantes, %lu abiertas con LX_OK\n", argv[a], variantes - antes, abiertas - abiertas_antes);
        free(b);
        free(orig);
    }
    printf("mutación: %lu variantes, %lu códigos fuera de rango\n", variantes, malas);
    return malas != 0;
}
