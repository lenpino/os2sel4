/*
 * LX module parser (Spec S6a; D-67 to D-74). Standalone C: it only uses
 * <stdint.h> and <stddef.h>, allocates no memory and keeps no global state.
 * The module is read from a contiguous buffer (D-68); the returned names
 * point into that buffer, which must stay alive while the module is used.
 *
 * Objects, pages and ordinals are numbered from 1, as in LX. struct
 * lx_module does not change after lx_open: it can be shared between calls
 * and between threads.
 *
 * Sections of the IBM LX specification (docs/fuentes.md): §2.1 and §2.2
 * (headers), §2.4 and §2.5 (objects and pages), §2.7 (names), §2.8
 * (entries), §2.11 and §2.12 (fixups), §2.13 and §2.14 (imports), §2.17
 * (iterated pages).
 */

#ifndef OS2SEL4_LX_H
#define OS2SEL4_LX_H

#include <stddef.h>
#include <stdint.h>

#define LX_PAGE_SIZE 4096u

/* Internal errors of the parser (D-72); S6b translates them to APIRETs. */
enum lx_err {
    LX_OK = 0,
    LX_E_TRUNC,        /* read outside the buffer */
    LX_E_MAGIC,        /* not an LX module */
    LX_E_UNSUPPORTED,  /* valid LX value but out of scope */
    LX_E_CORRUPT,      /* internal inconsistency */
    LX_E_RANGE,        /* requested index out of range */
    LX_E_RESOLVE,      /* the resolution function failed */
};

/* Module type (LX §2.2, mask 00038000h). */
#define LX_EXE 0x00000000u
#define LX_DLL 0x00008000u

/* State of an open module. The caller reserves it; the fields are internal
 * (absolute offsets inside the buffer, already validated). */
struct lx_module {
    const uint8_t *img;
    size_t len;
    size_t hdr;            /* LX header */
    uint32_t flags;        /* MODULE FLAGS */
    uint32_t npages;       /* MODULE # PAGES: entries of the page table */
    uint32_t eip_obj, eip, esp_obj, esp;
    uint32_t shift;        /* PAGE OFFSET SHIFT */
    uint32_t nobjs;
    size_t obj_tbl;
    size_t page_tbl;
    size_t data_pages;     /* relative to the file */
    size_t iter_pages;     /* relative to the file; 0 if none */
    size_t fixpage_tbl;    /* 0 if there are no fixups */
    size_t fixrec_tbl;
    uint32_t nimports;
    size_t impmod, impmod_end;
    size_t impproc, impproc_end;
    size_t resname, resname_end;   /* 0 if none */
    size_t nonres, nonres_end;     /* 0 if none */
    size_t entry_tbl, entry_end;   /* 0 if none */
};

/* Object (LX §2.4). first_page is the index in the page table. */
struct lx_object {
    uint32_t vsize;
    uint32_t base;         /* RELOC BASE ADDR */
    uint32_t flags;
    uint32_t first_page;
    uint32_t npages;       /* entries in the page table */
};

/* Address relative to an object. */
struct lx_ref {
    uint32_t obj;
    uint32_t off;
};

/* Entry of the entry table (LX §2.8). */
#define LX_ENTRY_32 3u    /* 32-bit Entry */
#define LX_ENTRY_FWD 4u   /* Forwarder Entry */
#define LX_FWD_BY_ORDINAL 0x01u

struct lx_entry {
    uint32_t type;   /* LX_ENTRY_32 or LX_ENTRY_FWD */
    uint32_t flags;  /* FLAGS of the entry */
    uint32_t obj;    /* LX_ENTRY_32: object; 0 = absolute value (LX §2.8.4) */
    uint32_t off;    /* LX_ENTRY_32: offset or absolute value */
    uint32_t mod;    /* LX_ENTRY_FWD: MOD ORD# (unresolved) */
    uint32_t value;  /* LX_ENTRY_FWD: ordinal or name offset, per flags */
};

/* Object flags of LX §3.4 used by the 16-bit fixups (Spec H6b, R2; D-273). */
#define LX_OBJ_EXEC 0x0004u
#define LX_OBJ_ALIAS16 0x1000u   /* 16:16 Alias Required */
#define LX_OBJ_BIG 0x2000u       /* Big/Default Bit Setting */

/*
 * Relocation of a module: real base of every object (bases[obj - 1], with at
 * least lx_object_count elements) and import resolution. resolve receives
 * the index of the imported module (1..lx_import_count) and the name (name
 * not null, without terminator) or the ordinal (name null); it leaves in
 * *value the final address or the absolute constant of D-42 and returns 0,
 * or its own non-zero code on failure.
 *
 * Spec H6b, R2 (D-273): the 16-bit fixups need the caller too, because their
 * values depend on the executable target and not only on the format.
 *   alias16  for a source 13h (16:16 with the alias flag): flat is the
 *            target address (imp = 0 for an internal target, else the index
 *            of the imported module); it checks the executable target and
 *            leaves in *selofs selector << 16 | offset, returning 0, or its
 *            own non-zero code. Null: 13h is rejected (LX_E_UNSUPPORTED).
 *   sel32    the selector written by a source 06h (16:32); 0: 06h is
 *            rejected (LX_E_UNSUPPORTED).
 */
struct lx_reloc {
    const uint32_t *bases;
    int (*resolve)(void *arg, uint32_t mod, const char *name, size_t nlen,
                   uint32_t ordinal, uint32_t *value);
    void *arg;
    int (*alias16)(void *arg, uint32_t imp, uint32_t flat, uint32_t *selofs);
    uint32_t sel32;
};

/* Validates the module (LX §2.1 and §2.2) and leaves m ready for the other functions. */
int lx_open(struct lx_module *m, const void *img, size_t len);

uint32_t lx_kind(const struct lx_module *m);
uint32_t lx_object_count(const struct lx_module *m);
int lx_object(const struct lx_module *m, uint32_t obj, struct lx_object *o);

/* EIP and ESP of the header. In a DLL, eip->obj = 0 if it has no entry
 * routine and esp does not apply (obj = 0). */
int lx_start(const struct lx_module *m, struct lx_ref *eip, struct lx_ref *esp);

/* Expands page page (1..) of object obj into dst (LX §2.4, §2.5, §2.17). */
int lx_page(const struct lx_module *m, uint32_t obj, uint32_t page,
            uint8_t dst[LX_PAGE_SIZE]);

/* Applies the fixups of the page on dst, which already holds the expanded
 * page (LX §2.11, §2.12). *resolve_err stays 0, or holds the resolve or
 * alias16 code if the function returns LX_E_RESOLVE. On error, dst may be
 * partially applied: lx_check_fixups validates a whole module first.
 *
 * Admitted sources (D-69, modified by D-273): 07h and 08h in any object;
 * 13h (16:16 with the alias flag) in any object, with an internal target in
 * an object with LX_OBJ_ALIAS16 at an offset below 64 KB or an import by
 * ordinal; 06h (16:32) only inside an object with LX_OBJ_ALIAS16, with an
 * internal target in an object with LX_OBJ_EXEC and LX_OBJ_BIG and without
 * LX_OBJ_ALIAS16. Any other 16-bit source and the chained fixups give
 * LX_E_UNSUPPORTED. */
int lx_fixups(const struct lx_module *m, uint32_t obj, uint32_t page,
              const struct lx_reloc *r, uint8_t dst[LX_PAGE_SIZE], int *resolve_err);

/* Spec H6b, R2 (D-273, 1): validates every fixup of every page of the module,
 * resolving its targets with r, without writing anything, so that a module
 * that would be rejected leaves no image half fixed up. On error, *obj and
 * *page name where it happened. */
int lx_check_fixups(const struct lx_module *m, const struct lx_reloc *r, int *resolve_err,
                    uint32_t *obj, uint32_t *page);

int lx_entry(const struct lx_module *m, uint32_t ordinal, struct lx_entry *e);
int lx_export_by_name(const struct lx_module *m, const char *name, size_t len,
                      uint32_t *ordinal);
int lx_module_name(const struct lx_module *m, const char **name, size_t *len);
uint32_t lx_import_count(const struct lx_module *m);
int lx_import_module(const struct lx_module *m, uint32_t idx,
                     const char **name, size_t *len);

/* Imported procedure name at offset off of its table (LX §2.14), without
 * bit 7 of LEN; *overload reports that bit, whose type information is not
 * interpreted. For lxdump (S6a, implementation decision 10). */
int lx_import_proc(const struct lx_module *m, uint32_t off, const char **name, size_t *len, int *overload);

#endif
