/*
 * Validación de ELF64 y cálculo de segmentos (Spec S3, R3; D-53). Estructuras
 * según la especificación System V ABI / ELF-64; se leen campo a campo, sin
 * suponer alineación del archivo.
 */

#include "elf.h"

/* Desplazamientos en la cabecera ELF64. */
#define EH_CLASS 4
#define EH_DATA 5
#define EH_VERSION 6
#define EH_TYPE 16
#define EH_MACHINE 18
#define EH_ENTRY 24
#define EH_PHOFF 32
#define EH_SHOFF 40
#define EH_PHENTSIZE 54
#define EH_PHNUM 56
#define EH_SHENTSIZE 58
#define EH_SHNUM 60
#define EH_SIZE 64

/* Desplazamientos en una entrada de la tabla de programa. */
#define PH_TYPE 0
#define PH_FLAGS 4
#define PH_OFFSET 8
#define PH_VADDR 16
#define PH_FILESZ 32
#define PH_MEMSZ 40
#define PH_SIZE 56

/* Desplazamientos en una cabecera de sección y en un símbolo. */
#define SH_TYPE 4
#define SH_OFFSET 24
#define SH_SIZE 32
#define SH_LINK 40
#define SH_SIZEOF 64
#define SYM_NAME 0
#define SYM_VALUE 8
#define SYM_SIZEOF 24

#define ELFCLASS64 2
#define ELFDATA2LSB 1
#define ET_EXEC 2
#define EM_X86_64 62
#define PT_LOAD 1
#define SHT_SYMTAB 2

static uint64_t leer(const uint8_t *p, unsigned n)
{
    uint64_t v = 0;

    while (n-- > 0)
        v = (v << 8) | p[n];
    return v;
}

#define U16(p) ((uint32_t)leer((p), 2))
#define U32(p) ((uint32_t)leer((p), 4))
#define U64(p) leer((p), 8)

static uint64_t pagina_abajo(uint64_t x)
{
    return x & ~(uint64_t)(ELF_PAGE - 1);
}

uint64_t elf_seg_first_page(const struct elf_seg *s)
{
    return pagina_abajo(s->vaddr);
}

uint64_t elf_seg_pages(const struct elf_seg *s)
{
    uint64_t fin = s->vaddr + s->memsz;

    return (pagina_abajo(fin + ELF_PAGE - 1) - pagina_abajo(s->vaddr)) / ELF_PAGE;
}

enum elf_error elf_plan(const uint8_t *img, size_t len, uint64_t region_lo, uint64_t region_hi,
                        struct elf_info *info)
{
    uint64_t phoff;
    uint32_t phnum, i, j;
    int entrada_ok = 0;

    if (len < EH_SIZE)
        return ELF_ERR_SHORT;
    if (img[0] != 0x7F || img[1] != 'E' || img[2] != 'L' || img[3] != 'F')
        return ELF_ERR_MAGIC;
    if (img[EH_CLASS] != ELFCLASS64 || img[EH_DATA] != ELFDATA2LSB || img[EH_VERSION] != 1)
        return ELF_ERR_CLASS;
    if (U16(img + EH_TYPE) != ET_EXEC)
        return ELF_ERR_TYPE;
    if (U16(img + EH_MACHINE) != EM_X86_64)
        return ELF_ERR_MACHINE;

    phoff = U64(img + EH_PHOFF);
    phnum = U16(img + EH_PHNUM);
    if (U16(img + EH_PHENTSIZE) != PH_SIZE || phnum == 0 || phoff > len || (uint64_t)phnum * PH_SIZE > len - phoff)
        return ELF_ERR_PHDR;

    info->entry = U64(img + EH_ENTRY);
    info->phoff = phoff;
    info->phnum = phnum;
    info->phentsize = PH_SIZE;
    info->nseg = 0;
    info->frames = 0;
    for (i = 0; i < phnum; i++) {
        const uint8_t *ph = img + phoff + (uint64_t)i * PH_SIZE;
        struct elf_seg s;

        if (U32(ph + PH_TYPE) != PT_LOAD)
            continue;
        s.flags = U32(ph + PH_FLAGS) & (ELF_PF_R | ELF_PF_W | ELF_PF_X);
        s.offset = U64(ph + PH_OFFSET);
        s.vaddr = U64(ph + PH_VADDR);
        s.filesz = U64(ph + PH_FILESZ);
        s.memsz = U64(ph + PH_MEMSZ);
        if (s.memsz == 0)
            continue;
        if (s.filesz > s.memsz || s.offset > len || s.filesz > len - s.offset)
            return ELF_ERR_SEGMENT;
        if (s.vaddr < region_lo || s.vaddr > region_hi || s.memsz > region_hi - s.vaddr)
            return ELF_ERR_REGION;
        if (info->nseg == ELF_MAX_SEGS)
            return ELF_ERR_TOO_MANY;
        for (j = 0; j < info->nseg; j++) {
            const struct elf_seg *o = &info->seg[j];
            uint64_t a0 = elf_seg_first_page(&s), a1 = a0 + elf_seg_pages(&s) * ELF_PAGE;
            uint64_t b0 = elf_seg_first_page(o), b1 = b0 + elf_seg_pages(o) * ELF_PAGE;

            if (a0 < b1 && b0 < a1)
                return ELF_ERR_OVERLAP;
        }
        if ((s.flags & ELF_PF_X) && info->entry >= s.vaddr && info->entry - s.vaddr < s.memsz)
            entrada_ok = 1;
        info->seg[info->nseg++] = s;
        info->frames += elf_seg_pages(&s);
    }
    if (!entrada_ok)
        return ELF_ERR_ENTRY;
    return ELF_OK;
}

void elf_page_fill(const struct elf_seg *s, uint64_t page, struct elf_fill *f)
{
    uint64_t ini = s->vaddr > page ? s->vaddr : page;
    uint64_t fin = s->vaddr + s->filesz;

    if (page + ELF_PAGE < fin)
        fin = page + ELF_PAGE;
    f->dst = (uint32_t)(ini - page);
    if (fin <= ini) {
        f->src = 0;
        f->n = 0;
        return;
    }
    f->src = s->offset + (ini - s->vaddr);
    f->n = (uint32_t)(fin - ini);
}

int elf_symbol(const uint8_t *img, size_t len, const char *name, uint64_t *value)
{
    uint64_t shoff = U64(img + EH_SHOFF);
    uint32_t shnum = U16(img + EH_SHNUM), i;

    if (U16(img + EH_SHENTSIZE) != SH_SIZEOF || shoff > len || (uint64_t)shnum * SH_SIZEOF > len - shoff)
        return 0;
    for (i = 0; i < shnum; i++) {
        const uint8_t *sh = img + shoff + (uint64_t)i * SH_SIZEOF;
        const uint8_t *strsh;
        uint64_t off, size, str, strsize, k;
        uint32_t link;

        if (U32(sh + SH_TYPE) != SHT_SYMTAB)
            continue;
        off = U64(sh + SH_OFFSET);
        size = U64(sh + SH_SIZE);
        link = U32(sh + SH_LINK);
        if (off > len || size > len - off || link >= shnum)
            return 0;
        strsh = img + shoff + (uint64_t)link * SH_SIZEOF;
        str = U64(strsh + SH_OFFSET);
        strsize = U64(strsh + SH_SIZE);
        if (str > len || strsize > len - str)
            return 0;
        for (k = 0; k + SYM_SIZEOF <= size; k += SYM_SIZEOF) {
            const uint8_t *sym = img + off + k;
            uint64_t n = U32(sym + SYM_NAME), c;

            if (n >= strsize)
                continue;
            for (c = 0; n + c < strsize && name[c] != '\0' && img[str + n + c] == (uint8_t)name[c]; c++)
                ;
            if (name[c] == '\0' && n + c < strsize && img[str + n + c] == '\0') {
                *value = U64(sym + SYM_VALUE);
                return 1;
            }
        }
    }
    return 0;
}
