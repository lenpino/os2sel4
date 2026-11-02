/*
 * Host tests of the CPIO parser and of the ELF segment computation of the
 * root task (Spec S3, R3). The CPIO is built in the test; the invalid ELFs
 * derive from a valid synthetic one; out/test-host/elf_minimo is a real ELF.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpio.h"
#include "elf.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

#define REGION_LO 0x400000u
#define REGION_HI 0x70000000u

/* e_machine values (System V ABI): the one the x86_64 root task passes and another one. */
#define EM_X86_64 62
#define EM_AARCH64 183

static const char *elf_real;

/* --- CPIO ------------------------------------------------------------------ */

static uint8_t cpio[8192];
static size_t cpio_len;

static void cpio_agregar(const char *nombre, const void *datos, size_t n)
{
    size_t nlen = strlen(nombre) + 1;

    cpio_len += (size_t)sprintf((char *)cpio + cpio_len, "070701%08X%08X%08X%08X%08X%08X%08X%08X%08X%08X%08X%08X%08X",
                                1u, 0100644u, 0u, 0u, 1u, 0u, (unsigned)n, 0u, 0u, 0u, 0u, (unsigned)nlen, 0u);
    memcpy(cpio + cpio_len, nombre, nlen);
    cpio_len += nlen;
    while (cpio_len % 4)
        cpio[cpio_len++] = 0;
    memcpy(cpio + cpio_len, datos, n);
    cpio_len += n;
    while (cpio_len % 4)
        cpio[cpio_len++] = 0;
}

static void cpio_armar(void)
{
    cpio_len = 0;
    cpio_agregar("memory", "MEM", 3);
    cpio_agregar("console", "consola!", 8);
    cpio_agregar("vacio", "", 0);
    cpio_agregar("TRAILER!!!", "", 0);
}

static void cpio_recorre(void)
{
    struct cpio_entry e;
    size_t pos = 0;

    cpio_armar();
    CHECK_EQ(cpio_next(cpio, cpio_len, &pos, &e), 1);
    CHECK(e.name_len == 6 && memcmp(e.name, "memory", 6) == 0);
    CHECK(e.size == 3 && memcmp(e.data, "MEM", 3) == 0);
    CHECK_EQ(cpio_next(cpio, cpio_len, &pos, &e), 1);
    CHECK(e.size == 8 && memcmp(e.data, "consola!", 8) == 0);
    CHECK_EQ(cpio_next(cpio, cpio_len, &pos, &e), 1);
    CHECK_EQ(e.size, 0);
    CHECK_EQ(cpio_next(cpio, cpio_len, &pos, &e), 0);  /* TRAILER!!! */
}

static void cpio_busca(void)
{
    struct cpio_entry e;

    cpio_armar();
    CHECK_EQ(cpio_find(cpio, cpio_len, "console", 7, &e), 1);
    CHECK(e.size == 8 && memcmp(e.data, "consola!", 8) == 0);
    CHECK_EQ(cpio_find(cpio, cpio_len, "consol", 6, &e), 0);
    CHECK_EQ(cpio_find(cpio, cpio_len, "os2", 3, &e), 0);
}

static void cpio_mal_formado(void)
{
    struct cpio_entry e;
    size_t pos = 0;

    cpio_armar();
    cpio[1] = 'X';  /* magic */
    CHECK_EQ(cpio_next(cpio, cpio_len, &pos, &e), -1);
    cpio_armar();
    CHECK_EQ(cpio_find(cpio, 50, "memory", 6, &e), -1);  /* truncated in the header */
    cpio_armar();
    memcpy(cpio + 6 + 8 * 6, "0000FFFF", 8);           /* filesize beyond the end */
    CHECK_EQ(cpio_find(cpio, cpio_len, "memory", 6, &e), -1);
    cpio_armar();
    memcpy(cpio + 6 + 8 * 6, "0000000G", 8);           /* non-hex digit */
    CHECK_EQ(cpio_find(cpio, cpio_len, "memory", 6, &e), -1);
}

/* --- Synthetic ELF -------------------------------------------------------------- */

static uint8_t img[0x3000];

static void poner(uint8_t *p, uint64_t v, unsigned n)
{
    unsigned i;

    for (i = 0; i < n; i++)
        p[i] = (uint8_t)(v >> (8 * i));
}

/* Program i: type, permissions, offset, address, sizes. */
static void phdr(unsigned i, uint32_t tipo, uint32_t flags, uint64_t off, uint64_t vaddr, uint64_t filesz,
                 uint64_t memsz)
{
    uint8_t *ph = img + 64 + 56 * i;

    poner(ph + 0, tipo, 4);
    poner(ph + 4, flags, 4);
    poner(ph + 8, off, 8);
    poner(ph + 16, vaddr, 8);
    poner(ph + 24, vaddr, 8);
    poner(ph + 32, filesz, 8);
    poner(ph + 40, memsz, 8);
    poner(ph + 48, ELF_PAGE, 8);
}

/*
 * Valid ELF: text (R-X) at 0x401000 with 0x100 bytes, data (RW-) at
 * 0x402800 with 0x80 bytes in the file and 0x2000 in memory, and a PT_NOTE.
 */
static void elf_armar(void)
{
    memset(img, 0, sizeof img);
    img[0] = 0x7F, img[1] = 'E', img[2] = 'L', img[3] = 'F';
    img[4] = 2, img[5] = 1, img[6] = 1;
    poner(img + 16, 2, 2);         /* ET_EXEC */
    poner(img + 18, EM_X86_64, 2);
    poner(img + 20, 1, 4);
    poner(img + 24, 0x401010, 8);  /* entry */
    poner(img + 32, 64, 8);        /* phoff */
    poner(img + 52, 64, 2);
    poner(img + 54, 56, 2);
    poner(img + 56, 3, 2);         /* phnum */
    poner(img + 58, 64, 2);
    phdr(0, 1, ELF_PF_R | ELF_PF_X, 0x1000, 0x401000, 0x100, 0x100);
    phdr(1, 4, ELF_PF_R, 0x200, 0, 0x20, 0x20);  /* PT_NOTE: not loaded */
    phdr(2, 1, ELF_PF_R | ELF_PF_W, 0x2800, 0x402800, 0x80, 0x2000);
}

static enum elf_error planear(struct elf_info *info)
{
    return elf_plan(img, sizeof img, EM_X86_64, REGION_LO, REGION_HI, info);
}

static void elf_valido(void)
{
    struct elf_info info;
    struct elf_fill f;

    elf_armar();
    CHECK_EQ(planear(&info), ELF_OK);
    CHECK_EQ(info.entry, 0x401010);
    CHECK_EQ(info.phoff, 64);
    CHECK_EQ(info.phnum, 3);
    CHECK_EQ(info.nseg, 2);
    CHECK_EQ(info.seg[0].flags, ELF_PF_R | ELF_PF_X);
    CHECK_EQ(info.seg[1].flags, ELF_PF_R | ELF_PF_W);
    CHECK_EQ(elf_seg_first_page(&info.seg[1]), 0x402000);
    CHECK_EQ(elf_seg_pages(&info.seg[0]), 1);
    CHECK_EQ(elf_seg_pages(&info.seg[1]), 3);  /* 0x402800 .. 0x404800 */
    CHECK_EQ(info.frames, 4);

    /* Page 0x402000: 0x80 bytes of the file at 0x800. */
    elf_page_fill(&info.seg[1], 0x402000, &f);
    CHECK_EQ(f.dst, 0x800);
    CHECK_EQ(f.src, 0x2800);
    CHECK_EQ(f.n, 0x80);
    /* Page 0x403000: bss only. */
    elf_page_fill(&info.seg[1], 0x403000, &f);
    CHECK_EQ(f.n, 0);
}

static void elf_page_fill_cruza_paginas(void)
{
    struct elf_seg s = { 0x400F00, 0x300, 0x1F00, 0x280, ELF_PF_R };
    struct elf_fill f;

    elf_page_fill(&s, 0x400000, &f);
    CHECK_EQ(f.dst, 0xF00);
    CHECK_EQ(f.src, 0x1F00);
    CHECK_EQ(f.n, 0x100);
    elf_page_fill(&s, 0x401000, &f);
    CHECK_EQ(f.dst, 0);
    CHECK_EQ(f.src, 0x2000);
    CHECK_EQ(f.n, 0x180);
}

static void elf_invalidos(void)
{
    struct elf_info info;

    elf_armar();
    CHECK_EQ(elf_plan(img, 40, EM_X86_64, REGION_LO, REGION_HI, &info), ELF_ERR_SHORT);
    elf_armar();
    img[1] = 'X';
    CHECK_EQ(planear(&info), ELF_ERR_MAGIC);
    elf_armar();
    img[4] = 1;  /* ELF32 */
    CHECK_EQ(planear(&info), ELF_ERR_CLASS);
    elf_armar();
    poner(img + 16, 3, 2);  /* ET_DYN */
    CHECK_EQ(planear(&info), ELF_ERR_TYPE);
    elf_armar();
    poner(img + 18, 3, 2);  /* EM_386 */
    CHECK_EQ(planear(&info), ELF_ERR_MACHINE);
    /* Another machine (Spec SP, R2): rejected unless the caller asks for it. */
    elf_armar();
    poner(img + 18, EM_AARCH64, 2);
    CHECK_EQ(planear(&info), ELF_ERR_MACHINE);
    CHECK_EQ(elf_plan(img, sizeof img, EM_AARCH64, REGION_LO, REGION_HI, &info), ELF_OK);
    elf_armar();
    CHECK_EQ(elf_plan(img, sizeof img, EM_AARCH64, REGION_LO, REGION_HI, &info), ELF_ERR_MACHINE);
    elf_armar();
    poner(img + 54, 32, 2);  /* phentsize */
    CHECK_EQ(planear(&info), ELF_ERR_PHDR);
    elf_armar();
    poner(img + 56, 300, 2);  /* table beyond the end */
    CHECK_EQ(planear(&info), ELF_ERR_PHDR);
    elf_armar();
    phdr(2, 1, ELF_PF_R | ELF_PF_W, 0x2800, 0x402800, 0x3000, 0x3000);  /* outside the file */
    CHECK_EQ(planear(&info), ELF_ERR_SEGMENT);
    elf_armar();
    phdr(2, 1, ELF_PF_R | ELF_PF_W, 0x2800, 0x402800, 0x80, 0x40);  /* filesz > memsz */
    CHECK_EQ(planear(&info), ELF_ERR_SEGMENT);
    elf_armar();
    phdr(0, 1, ELF_PF_R | ELF_PF_X, 0x1000, 0x3FF000, 0x100, 0x100);  /* below the region */
    CHECK_EQ(planear(&info), ELF_ERR_REGION);
    elf_armar();
    phdr(2, 1, ELF_PF_R | ELF_PF_W, 0x2800, REGION_HI - 0x1000, 0x80, 0x2000);  /* crosses the top */
    CHECK_EQ(planear(&info), ELF_ERR_REGION);
    elf_armar();
    phdr(2, 1, ELF_PF_R | ELF_PF_W, 0x2800, 0x401800, 0x80, 0x100);  /* shares a page with the text */
    CHECK_EQ(planear(&info), ELF_ERR_OVERLAP);
    elf_armar();
    poner(img + 24, 0x402900, 8);  /* entry in data */
    CHECK_EQ(planear(&info), ELF_ERR_ENTRY);
}

/* --- Real ELF ------------------------------------------------------------------- */

static uint8_t *leer_archivo(const char *ruta, size_t *n)
{
    FILE *f = fopen(ruta, "rb");
    uint8_t *buf;

    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    *n = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    buf = ASIGNADO(malloc(*n));
    if (fread(buf, 1, *n, f) != *n) {
        free(buf);
        buf = NULL;
    }
    fclose(f);
    return buf;
}

static void elf_enlazado(void)
{
    struct elf_info info;
    uint64_t valor = 0;
    size_t n = 0;
    uint8_t *real = leer_archivo(elf_real, &n);
    unsigned i;

    CHECK(real != NULL);
    if (!real)
        return;
    CHECK_EQ(elf_plan(real, n, EM_X86_64, REGION_LO, REGION_HI, &info), ELF_OK);
    CHECK(info.nseg >= 2);
    for (i = 0; i < info.nseg; i++)
        CHECK(info.seg[i].vaddr >= REGION_LO);
    CHECK_EQ(elf_symbol(real, n, "kal42_thread_entry", &valor), 1);
    CHECK(valor >= REGION_LO && valor < REGION_HI);
    CHECK_EQ(elf_symbol(real, n, "kal42_thread_entr", &valor), 0);
    CHECK_EQ(elf_symbol(real, n, "no_existe", &valor), 0);
    /* With a region that does not contain it, it is rejected. */
    CHECK_EQ(elf_plan(real, n, EM_X86_64, 0x10000000u, REGION_HI, &info), ELF_ERR_REGION);
    free(real);
}

int main(int argc, char **argv)
{
    elf_real = argc > 1 ? argv[1] : "elf_minimo";
    PRUEBA(cpio_recorre);
    PRUEBA(cpio_busca);
    PRUEBA(cpio_mal_formado);
    PRUEBA(elf_valido);
    PRUEBA(elf_page_fill_cruza_paginas);
    PRUEBA(elf_invalidos);
    PRUEBA(elf_enlazado);
    return PRUEBA_FIN();
}
