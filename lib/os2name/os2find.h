/*
 * Search handles of DosFindFirst, DosFindNext and DosFindClose in the facade
 * (Spec H10, H10b; D-344, 4). Neutral code with no external symbols: os2
 * keeps one struct os2find_table per process, calls these functions from its
 * single loop, and gives them the enumeration of files (files.list, with a
 * cursor) through struct os2find_ops.
 *
 * A search is a directory, a pattern (the last component
 * of the name, wildcards allowed), the attributes asked for and a cursor of
 * files.list. The directory is a hold of files (Spec SG, R4; 4.5): the search
 * belongs to the object and not to its name, so it goes on after a rename, and
 * ends if the directory is removed (18 [OBS SG R1, J.TXT]). It is taken by
 * os2find_first, and released with the search: its close, another search on
 * HDIR_SYSTEM, or a failure of os2find_first. Each call fills FILEFINDBUF3 records (FIL_STANDARD, bsedos.h:
 * row «H10 R1: directories, enumeration and program search» of
 * docs/fuentes.md) into an output of at most cap bytes, and never more
 * than room bytes, the space that is left in the buffer of the program: the
 * caller (DOSCALLS) concatenates the outputs of several calls. An entry that
 * does not fit stays for the next call (cp1.inf, toc:522 to toc:529: after
 * 111 the next call starts from the same entry).
 *
 * Observed in H10 R1 (FIND.TXT): records of 29 bytes plus the name and its
 * NUL, rounded up to 4 bytes (oNextEntryOffset 32 for «.», 36 for
 * «A1.TXT», 44 for «NOMBRE-L.TXT»), the last with oNextEntryOffset 0; the
 * hidden, system and directory entries only when asked for; MUST_HAVE_x in
 * the high byte; HDIR_CREATE gives 2 and HDIR_SYSTEM is 1, and a second
 * DosFindFirst with HDIR_SYSTEM reuses it; no match gives 18, a buffer too
 * short for one entry 111, DosFindNext after the end 18 with the handle
 * still open, and after DosFindClose 6.
 */

#pragma once

#include <stdint.h>

#define OS2FIND_HANDLES 8u                 /* searches of one process (not a compatibility datum) */
#define OS2FIND_HDIR_SYSTEM 1u             /* bsedos.h */
#define OS2FIND_HDIR_CREATE 0xFFFFFFFFu    /* bsedos.h: (-1) */
#define OS2FIND_NAME_MAX 255u              /* CCHMAXPATHCOMP - 1 */
#define OS2FIND_RECORD_NAME 29u            /* offset of achName in FILEFINDBUF3 */
#define OS2FIND_ATTRS 0x37u                /* FILE_READONLY to FILE_ARCHIVED */
#define OS2FIND_ASKED 0x16u                /* hidden, system and directory: returned only when asked */

/* bseerr.h (docs/fuentes.md, row «H10b: search handles of os2»). */
#define OS2FIND_ERROR_INVALID_HANDLE 6u
#define OS2FIND_ERROR_NO_MORE_FILES 18u
#define OS2FIND_ERROR_BUFFER_OVERFLOW 111u
#define OS2FIND_ERROR_NO_MORE_SEARCH_HANDLES 113u

/* An entry of files.list, in its neutral form: os2find converts it (os2stat.h). */
struct os2find_entry {
    uint32_t attr;
    uint64_t size, allocated;
    uint32_t valid;                        /* GEN_FILES_VALID_WRITTEN or 0 (Spec SG, R2) */
    uint64_t written;                      /* the last write, neutral (idl/core/files.toml) */
    uint32_t name_len;
    char name[OS2FIND_NAME_MAX];
};

/*
 * The operations of files, for the process of the table. hold: a search hold of
 * the directory dir (dlen bytes, neutral), never 0, in *hold; release returns
 * it. list: the first entry of the directory of hold at or after *cursor, in
 * *e, with *cursor after it; *end = 1 when none is left or the directory is
 * gone. 0, or the APIRET of the failure (os2 translates the status of files).
 */
struct os2find_ops {
    void *ctx;
    uint32_t (*hold)(void *ctx, const char *dir, uint32_t dlen, uint32_t *hold);
    uint32_t (*list)(void *ctx, uint32_t hold, uint32_t *cursor, struct os2find_entry *e, uint32_t *end);
    void (*release)(void *ctx, uint32_t hold);
};

struct os2find_search {
    uint32_t used;
    uint32_t attr;
    uint32_t cursor;
    uint32_t hold;                         /* of its directory; it means nothing if used is 0 */
    uint32_t plen;
    char pat[OS2FIND_NAME_MAX];
};

/* The searches of one process: slot 0 is HDIR_SYSTEM, slot k the handle k + 1. */
struct os2find_table {
    struct os2find_search s[OS2FIND_HANDLES];
};

/* No search open: a new process, or the end of one, which frees its holds in files. */
void os2find_init(struct os2find_table *t);

/* 1 if the name (nlen bytes) matches the pattern (plen bytes), ignoring ASCII case. */
int os2find_match(const char *pat, uint32_t plen, const char *name, uint32_t nlen);

/* 1 if an entry with attributes attr is returned for the attributes asked for (flAttribute). */
int os2find_attrs(uint32_t asked, uint32_t attr);

/*
 * DosFindFirst: opens a search of pat (plen bytes) in the directory dir (dlen
 * bytes, neutral) with the attributes attr, on hdir_in (HDIR_SYSTEM, which
 * replaces a search open there, or HDIR_CREATE), and fills at most max
 * records into out (at most cap and room bytes) of *out_len bytes, *count
 * records. 0 with the handle in *hdir; or, with no handle allocated:
 * the failure of hold or of list, 18 without a match, 111 if room is too small for the
 * first one, 113 with every handle in use, 6 for another hdir_in.
 */
uint32_t os2find_first(struct os2find_table *t, const struct os2find_ops *ops, const char *dir, uint32_t dlen,
                       const char *pat, uint32_t plen, uint32_t attr, uint32_t hdir_in, uint32_t room, uint32_t max,
                       uint8_t *out, uint32_t cap, uint32_t *out_len, uint32_t *count, uint32_t *hdir);

/*
 * DosFindNext: the next records of the search hdir, as os2find_first. 0
 * with at least one record; 18 at the end (the handle stays open); 111 if
 * room is too small for the next one (it stays); 6 for a handle that is not
 * open; or the failure of list.
 */
uint32_t os2find_next(struct os2find_table *t, const struct os2find_ops *ops, uint32_t hdir, uint32_t room,
                      uint32_t max, uint8_t *out, uint32_t cap, uint32_t *out_len, uint32_t *count);

/* DosFindClose: 0, or 6 for a handle that is not open. */
uint32_t os2find_close(struct os2find_table *t, const struct os2find_ops *ops, uint32_t hdir);

/* Open searches (for the end of a process and the tests). */
uint32_t os2find_open_count(const struct os2find_table *t);
