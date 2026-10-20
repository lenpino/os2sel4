/*
 * ELF64 validation and computation of segments, permissions and frames
 * (Spec S3, R3; D-53). Without seL4 or libc: tested in the host
 * (test/host/test_cpio_elf.c). The load itself (create frames, copy and map)
 * is in loader.c.
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

#define ELF_PAGE 4096u
#define ELF_MAX_SEGS 8

/* Permissions of a segment (ELF p_flags). */
#define ELF_PF_X 1u
#define ELF_PF_W 2u
#define ELF_PF_R 4u

enum elf_error {
    ELF_OK = 0,
    ELF_ERR_SHORT,       /* truncated file */
    ELF_ERR_MAGIC,       /* not ELF */
    ELF_ERR_CLASS,       /* not ELF64 little endian version 1 */
    ELF_ERR_TYPE,        /* not ET_EXEC */
    ELF_ERR_MACHINE,     /* not the requested machine */
    ELF_ERR_PHDR,        /* invalid program table */
    ELF_ERR_SEGMENT,     /* invalid segment (filesz > memsz or outside the file) */
    ELF_ERR_REGION,      /* segment outside the allowed region */
    ELF_ERR_OVERLAP,     /* overlapping segments (at page level) */
    ELF_ERR_TOO_MANY,    /* more than ELF_MAX_SEGS PT_LOAD segments */
    ELF_ERR_ENTRY,       /* entry point outside an executable segment */
};

struct elf_seg {
    uint64_t vaddr, memsz;
    uint64_t offset, filesz;
    uint32_t flags;      /* ELF_PF_* */
};

struct elf_info {
    uint64_t entry;
    uint64_t phoff;      /* program table, for AT_PHDR */
    uint32_t phnum, phentsize;
    unsigned nseg;
    struct elf_seg seg[ELF_MAX_SEGS];
    uint64_t frames;     /* 4 KB frames taken by the segments */
};

/*
 * Validates img (len bytes) for the e_machine machine (the root task passes
 * sel4arch_elf_machine()) and computes its segments. All must lie in
 * [region_lo, region_hi). Returns ELF_OK or the error.
 */
enum elf_error elf_plan(const uint8_t *img, size_t len, uint16_t machine, uint64_t region_lo, uint64_t region_hi,
                        struct elf_info *info);

/* First page and number of pages of segment s. */
uint64_t elf_seg_first_page(const struct elf_seg *s);
uint64_t elf_seg_pages(const struct elf_seg *s);

/*
 * File bytes that go into page page of segment s: n bytes from file offset
 * src, starting at offset dst inside the page. The rest of the page stays
 * zero. n may be 0.
 */
struct elf_fill {
    uint64_t src;
    uint32_t dst, n;
};
void elf_page_fill(const struct elf_seg *s, uint64_t page, struct elf_fill *f);

/* Looks up symbol name in .symtab. Returns 1 and its value in *value, or 0. */
int elf_symbol(const uint8_t *img, size_t len, const char *name, uint64_t *value);
