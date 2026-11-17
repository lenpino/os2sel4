/*
 * lxdump (Spec S6a, R6; D-74): normalized dump of an LX module made only with
 * the lib/lx interface. Host tool; the output for hello.exe is versioned in
 * test/fixtures/hello.lxdump.txt.
 *
 * Sections, in this order: module, EIP and ESP, objects (with their slice of
 * the page table), imported modules, expanded pages (32-bit FNV-1a of the
 * 4096 bytes, without fixups), imports used by the fixups (MODULE.ordinal or
 * MODULE.name, without repetition and in order), imported procedures (with
 * bit 7 of LEN apart) and entries.
 *
 * Usage: lxdump FILE
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lx.h"

#define MAX_OBJS 256
#define MAX_PAGINAS_OBJ 4096
#define MAX_IMPORTS 4096
#define MAX_ORDINAL 65535u

static const char *const errores[] = {
    "LX_OK", "LX_E_TRUNC", "LX_E_MAGIC", "LX_E_UNSUPPORTED", "LX_E_CORRUPT", "LX_E_RANGE", "LX_E_RESOLVE",
};

static const char *error(int e)
{
    return e >= 0 && e < (int)(sizeof errores / sizeof errores[0]) ? errores[e] : "?";
}

/* Import recorded by the resolution function. */
struct importacion {
    uint32_t mod;
    uint32_t ordinal;   /* 0 if by name */
    char nombre[256];
    size_t largo;
};

static struct importacion imports[MAX_IMPORTS];
static size_t nimports;

/*
 * Spec H6b, R2 (D-273): the 16-bit fixups are validated like in the loader,
 * so that their pages are dumped and their imports listed. The values
 * written only change the page hashes: the compatibility mapping (row
 * «Transición a 16 bits de las sondas» of docs/fuentes.md) on the link
 * bases, and any non-zero selector for 06h.
 */
#define SEL32_VOLCADO 1u

static int alias16(void *arg, uint32_t imp, uint32_t flat, uint32_t *selofs)
{
    (void)arg;
    (void)imp;
    *selofs = ((flat >> 13) | 7u) << 16 | (flat & 0xFFFFu);
    return 0;
}

static int registrar(void *arg, uint32_t mod, const char *name, size_t nlen, uint32_t ordinal, uint32_t *value)
{
    size_t i;

    (void)arg;
    *value = 0;
    for (i = 0; i < nimports; i++)
        if (imports[i].mod == mod && imports[i].ordinal == (name ? 0 : ordinal) && imports[i].largo == (name ? nlen : 0) &&
            (name == NULL || memcmp(imports[i].nombre, name, nlen) == 0))
            return 0;
    if (nimports == MAX_IMPORTS || nlen >= sizeof imports[0].nombre)
        return 1;
    imports[nimports].mod = mod;
    imports[nimports].ordinal = name ? 0 : ordinal;
    imports[nimports].largo = name ? nlen : 0;
    if (name)
        memcpy(imports[nimports].nombre, name, nlen);
    nimports++;
    return 0;
}

static int comparar(const void *a, const void *b)
{
    const struct importacion *x = a, *y = b;

    if (x->mod != y->mod)
        return x->mod < y->mod ? -1 : 1;
    if ((x->ordinal == 0) != (y->ordinal == 0))
        return x->ordinal == 0 ? 1 : -1;  /* ordinals before names */
    if (x->ordinal != y->ordinal)
        return x->ordinal < y->ordinal ? -1 : 1;
    if (x->largo != y->largo)
        return x->largo < y->largo ? -1 : 1;
    return memcmp(x->nombre, y->nombre, x->largo);
}

static uint32_t fnv1a(const uint8_t *p, size_t n)
{
    uint32_t h = 2166136261u;
    size_t i;

    for (i = 0; i < n; i++)
        h = (h ^ p[i]) * 16777619u;
    return h;
}

static void imprimir_nombre(const char *n, size_t l)
{
    fwrite(n, 1, l, stdout);
}

static uint8_t *cargar(const char *ruta, size_t *len)
{
    FILE *f = fopen(ruta, "rb");
    uint8_t *b;
    long n;

    if (f == NULL || fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fprintf(stderr, "lxdump: no se pudo leer %s\n", ruta);
        exit(2);
    }
    b = malloc(n > 0 ? (size_t)n : 1);
    if (b == NULL || fread(b, 1, (size_t)n, f) != (size_t)n) {
        fprintf(stderr, "lxdump: no se pudo leer %s\n", ruta);
        exit(2);
    }
    fclose(f);
    *len = (size_t)n;
    return b;
}

int main(int argc, char **argv)
{
    static uint32_t bases[MAX_OBJS];
    struct lx_module m;
    struct lx_object o;
    struct lx_ref eip, esp;
    struct lx_entry ent;
    uint8_t pag[LX_PAGE_SIZE];
    const char *n, *base;
    size_t len, l, i;
    uint32_t obj, p, ord, off, nobjs;
    uint8_t *img;
    int e, err, sobrecarga;

    if (argc != 2) {
        fprintf(stderr, "uso: lxdump ARCHIVO\n");
        return 2;
    }
    img = cargar(argv[1], &len);
    base = strrchr(argv[1], '/');
    printf("# lxdump (S6a): %s\n", base ? base + 1 : argv[1]);
    e = lx_open(&m, img, len);
    if (e != LX_OK) {
        printf("error %s\n", error(e));
        return 1;
    }

    if (lx_module_name(&m, &n, &l) == LX_OK) {
        printf("modulo ");
        imprimir_nombre(n, l);
        printf("\n");
    }
    printf("tipo %s\n", lx_kind(&m) == LX_EXE ? "EXE" : "DLL");
    printf("flags %08X\n", m.flags);
    lx_start(&m, &eip, &esp);
    printf("eip %u:%08X\n", eip.obj, eip.off);
    if (lx_kind(&m) == LX_EXE)
        printf("esp %u:%08X\n", esp.obj, esp.off);

    nobjs = lx_object_count(&m);
    if (nobjs > MAX_OBJS) {
        printf("error demasiados objetos (%u)\n", nobjs);
        return 1;
    }
    for (obj = 1; obj <= nobjs; obj++) {
        lx_object(&m, obj, &o);
        bases[obj - 1] = o.base;
        printf("objeto %u base=%08X tamano=%08X flags=%08X paginas=%u+%u\n", obj, o.base, o.vsize, o.flags,
               o.first_page, o.npages);
    }
    for (i = 1; i <= lx_import_count(&m); i++) {
        lx_import_module(&m, (uint32_t)i, &n, &l);
        printf("importa %zu ", i);
        imprimir_nombre(n, l);
        printf("\n");
    }

    /* Expanded pages and fixups with the link bases. */
    for (obj = 1; obj <= nobjs; obj++) {
        struct lx_reloc r = { bases, registrar, NULL, alias16, SEL32_VOLCADO };

        lx_object(&m, obj, &o);
        for (p = 1; p <= (o.vsize + (uint64_t)LX_PAGE_SIZE - 1) / LX_PAGE_SIZE && p <= MAX_PAGINAS_OBJ; p++) {
            e = lx_page(&m, obj, p, pag);
            if (e != LX_OK) {
                printf("pagina %u:%u %s\n", obj, p, error(e));
                continue;
            }
            printf("pagina %u:%u fnv=%08X\n", obj, p, fnv1a(pag, sizeof pag));
            e = lx_fixups(&m, obj, p, &r, pag, &err);
            if (e != LX_OK)
                printf("fixups %u:%u %s\n", obj, p, error(e));
        }
    }
    qsort(imports, nimports, sizeof imports[0], comparar);
    for (i = 0; i < nimports; i++) {
        if (lx_import_module(&m, imports[i].mod, &n, &l) != LX_OK)
            continue;
        printf("import ");
        imprimir_nombre(n, l);
        if (imports[i].ordinal != 0 || imports[i].largo == 0) {
            printf(".%u\n", imports[i].ordinal);
        } else {
            printf(".");
            imprimir_nombre(imports[i].nombre, imports[i].largo);
            printf("\n");
        }
    }

    /* Imported procedures: the first entry is null (LX §2.14). */
    for (off = 0; lx_import_proc(&m, off, &n, &l, &sobrecarga) == LX_OK; off += 1 + (uint32_t)l) {
        if (l == 0)
            continue;
        printf("procedimiento %u ", off);
        imprimir_nombre(n, l);
        printf("%s\n", sobrecarga ? " sobrecarga" : "");
    }

    for (ord = 1; ord <= MAX_ORDINAL; ord++) {
        e = lx_entry(&m, ord, &ent);
        if (e == LX_E_RANGE)
            continue;
        if (e != LX_OK)
            printf("entrada %u %s\n", ord, error(e));
        else if (ent.type == LX_ENTRY_32)
            printf("entrada %u obj=%u off=%08X flags=%02X\n", ord, ent.obj, ent.off, ent.flags);
        else
            printf("entrada %u forwarder mod=%u %s=%u flags=%02X\n", ord, ent.mod,
                   ent.flags & LX_FWD_BY_ORDINAL ? "ordinal" : "nombre", ent.value, ent.flags);
    }
    free(img);
    return 0;
}
