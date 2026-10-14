/*
 * Validación de ELF64 y cálculo de segmentos, permisos y frames (Spec S3, R3;
 * D-53). Sin seL4 ni libc: se prueba en el host (test/host/test_cpio_elf.c).
 * La carga en sí (crear frames, copiar y mapear) está en loader.c.
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

#define ELF_PAGE 4096u
#define ELF_MAX_SEGS 8

/* Permisos de un segmento (p_flags del ELF). */
#define ELF_PF_X 1u
#define ELF_PF_W 2u
#define ELF_PF_R 4u

enum elf_error {
    ELF_OK = 0,
    ELF_ERR_SHORT,       /* archivo truncado */
    ELF_ERR_MAGIC,       /* no es ELF */
    ELF_ERR_CLASS,       /* no es ELF64 little endian versión 1 */
    ELF_ERR_TYPE,        /* no es ET_EXEC */
    ELF_ERR_MACHINE,     /* no es x86-64 */
    ELF_ERR_PHDR,        /* tabla de programa inválida */
    ELF_ERR_SEGMENT,     /* segmento inválido (filesz > memsz o fuera del archivo) */
    ELF_ERR_REGION,      /* segmento fuera de la región permitida */
    ELF_ERR_OVERLAP,     /* segmentos solapados (a nivel de página) */
    ELF_ERR_TOO_MANY,    /* más de ELF_MAX_SEGS segmentos PT_LOAD */
    ELF_ERR_ENTRY,       /* punto de entrada fuera de un segmento ejecutable */
};

struct elf_seg {
    uint64_t vaddr, memsz;
    uint64_t offset, filesz;
    uint32_t flags;      /* ELF_PF_* */
};

struct elf_info {
    uint64_t entry;
    uint64_t phoff;      /* tabla de programa, para AT_PHDR */
    uint32_t phnum, phentsize;
    unsigned nseg;
    struct elf_seg seg[ELF_MAX_SEGS];
    uint64_t frames;     /* frames de 4 KB que ocupan los segmentos */
};

/*
 * Valida img (len bytes) y calcula sus segmentos. Todos deben caer en
 * [region_lo, region_hi). Devuelve ELF_OK o el error.
 */
enum elf_error elf_plan(const uint8_t *img, size_t len, uint64_t region_lo, uint64_t region_hi,
                        struct elf_info *info);

/* Primera página y número de páginas del segmento s. */
uint64_t elf_seg_first_page(const struct elf_seg *s);
uint64_t elf_seg_pages(const struct elf_seg *s);

/*
 * Bytes del archivo que van en la página page del segmento s: n bytes desde
 * el desplazamiento src del archivo, a partir del desplazamiento dst dentro
 * de la página. El resto de la página queda en cero. n puede ser 0.
 */
struct elf_fill {
    uint64_t src;
    uint32_t dst, n;
};
void elf_page_fill(const struct elf_seg *s, uint64_t page, struct elf_fill *f);

/* Busca el símbolo name en .symtab. Devuelve 1 y su valor en *value, o 0. */
int elf_symbol(const uint8_t *img, size_t len, const char *name, uint64_t *value);
