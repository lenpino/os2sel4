/*
 * Interface between the logical file system (files.c) and a physical file
 * system of lib/files (Spec H7, R1; Spec SF, interface 2; D-282, D-283).
 * Standalone C, without seL4.
 *
 * A PFS stores the files of one volume and declares its capabilities: the
 * LFS resolves paths, keeps the open objects, the sharing, the positions and
 * the reservations, and never sees how a PFS stores its data. Data cross this
 * interface only as copies into or from buffers of the caller, never as
 * pointers to data that the PFS keeps (D-283), so that a pager (D-19) can be
 * added behind a PFS later.
 *
 * Since Spec H9, H9b R2 (D-332, 3), buscar and leer return an os_status, so
 * that a PFS over a disk can report a name the volume cannot hold, metadata
 * that contradict themselves and a failure of the device, each apart. Since
 * Spec H9, H9c R2 (D-333, 5), so do crear, quitar, crecer, truncar and
 * escribir: a failure of the device or of the metadata while writing reaches
 * the LFS, which returns it unchanged. ram and bootfs keep their behaviour:
 * ram answers OS_OK, or OS_NO_MEMORY where it answered «no space» before.
 *
 * Directories (Spec H10, H10b; D-344, 3 and 8). The LFS walks the components
 * of a path and the PFS looks one name up inside one directory, as the
 * vnodes of OS/2 PPC. A directory is named by an identity, like a file;
 * FILES_ROOT names the root directory of every volume. An identity is opaque
 * to the LFS, which only passes it back and compares it. It is valid while
 * the LFS uses it: every OS_OK of buscar and crear gives the LFS one use of
 * the identity it returns, and the LFS returns each use with soltar once the
 * user that took it is gone (an open object with all its references, a hold,
 * or the request in progress, which includes one call of an enumeration).
 * Simultaneous uses keep the identity valid until the last one is returned.
 * FILES_ROOT is never taken nor returned. A PFS whose identities stay valid
 * without uses (ram, bootfs) may leave soltar null.
 *
 * Space (Spec H10, «Maintenance before H10e»; D-255 and D-334, 16,
 * precisions of 24 December 2026). Documented in OS/2 PPC (PHYFSREF.INF,
 * text not verified): the PFS reports the size of its allocation unit and its
 * free units (fs_volstat, toc:870, toc:873 to toc:876), and the PFS grows a
 * file (vn_grow, toc:279 to toc:287), also inside a write (vn_rdwr, toc:185
 * and toc:186). Here a PFS declares its unit in unit and grows the file in
 * crecer, which stays the authority on the physical allocation. Own policy of
 * os2sel4, not of PPC: the LFS reserves, for a write in progress, the whole
 * units that its growth takes, so that the chunks of D-255 (2) find their
 * space. Provisional, for FAT16 and ram: the LFS computes those units by
 * rounding the logical sizes up to the unit. That is no contract for every
 * PFS: one with sparse files, extents or metadata that take space would
 * answer the cost itself (option B of the spec, not implemented).
 */

#pragma once

#include <stdint.h>

#include "os_tipos.h"

/* Name rules of a volume (D-282), in three separate parts. */
#define FILES_CONSERVA_ESCRITO 1u      /* keeps the name as written when the file was created */
#define FILES_CONSERVA_MAYUSCULAS 2u   /* keeps the name in ASCII upper case (FAT, D-334) */
#define FILES_COMPARA_EXACTA 1u        /* two names are equal byte by byte */
#define FILES_COMPARA_ASCII 2u         /* equal ignoring ASCII case; other bytes byte by byte */

/* The identity of the root directory of a volume (Spec H10, H10b). */
#define FILES_ROOT 0xFFFFFFFFu

/*
 * Attributes of an entry (Spec H10, H10b; D-344, 4): the bits of the
 * attribute byte of a FAT directory entry (misc/fatspec.pdf, p. 23), which
 * are also those of OS/2 (FILE_READONLY to FILE_ARCHIVED of bsedos.h). A PFS
 * without attributes gives FILES_ATTR_ARCHIVE, or FILES_ATTR_DIRECTORY.
 */
#define FILES_ATTR_READONLY 0x01u
#define FILES_ATTR_HIDDEN 0x02u
#define FILES_ATTR_SYSTEM 0x04u
#define FILES_ATTR_DIRECTORY 0x10u
#define FILES_ATTR_ARCHIVE 0x20u

/* Bytes of the name of an entry of an enumeration. */
#define FILES_ENTRY_NAME_MAX 255u

/*
 * One entry of a directory (Spec H10, H10b; D-344, 4). date and time are
 * those of the last write in the 16-bit encoding that FAT (p. 25) and the
 * FDATE and FTIME of OS/2 share, or 0 if the volume keeps none.
 */
struct files_entry {
    uint32_t attr;                /* FILES_ATTR_* */
    uint64_t size;                /* bytes of data; 0 for a directory */
    uint64_t allocated;           /* bytes of the space the volume gave it */
    uint32_t date, time;
    uint32_t name_len;            /* bytes of name */
    char name[FILES_ENTRY_NAME_MAX];
};

struct files_capacidades {
    uint32_t solo_lectura;     /* 1: no file is created, written or truncated */
    uint32_t conservacion;     /* FILES_CONSERVA_* */
    uint32_t comparacion;      /* FILES_COMPARA_* */
    uint32_t nombre_max;       /* bytes of a name; a name has no «/» and no zero byte */
    uint64_t tam_max;          /* bytes of the largest file */
};

struct files_pfs {
    const struct files_capacidades *cap;
    void *ctx;
    /* Bytes of the allocation unit of the volume, never 0 (files_montar
     * refuses it): the cluster in FAT16; 1 in ram, whose limit counts bytes,
     * and in bootfs. See «Space» above. */
    uint32_t unit;
    /*
     * Error path (Spec H9, «H9b», «Model», 1; D-332, 3): OS_OK, *id and *attr
     * (FILES_ATTR_*) if an entry of the directory dir has a name equal to n
     * under cap->comparacion; OS_NOT_FOUND if none has; otherwise the status
     * of the failure, which the LFS returns unchanged (for example
     * OS_NAME_RANGE, OS_BUSY, OS_CORRUPT or OS_IO_ERROR). dir is FILES_ROOT or
     * a directory that buscar gave and the LFS still uses. OS_OK gives one use
     * of *id. ram and bootfs have only the root and answer only OS_OK and
     * OS_NOT_FOUND.
     */
    enum os_status (*buscar)(void *ctx, uint32_t dir, const char *n, uint32_t largo, uint32_t *id, uint32_t *attr);
    /* An empty file named n in the directory dir (the caller checked that none
     * exists): OS_OK and *id, with one use, or the status of the failure
     * (OS_NO_MEMORY without a free entry in ram). Not called on a read-only
     * volume. */
    enum os_status (*crear)(void *ctx, uint32_t dir, const char *n, uint32_t largo, uint32_t *id);
    /* Removes the file id and its data (the undo of crear); the use of id
     * stays, and the LFS returns it with soltar. OS_OK, or the status of the
     * failure; ram always answers OS_OK. */
    enum os_status (*quitar)(void *ctx, uint32_t id);
    uint64_t (*tam)(void *ctx, uint32_t id);
    /* Copies n bytes of the file id from pos into buf; pos + n <= tam. OS_OK,
     * or the status of the failure (D-332, 3), which the LFS returns
     * unchanged; buf is then undefined. ram and bootfs always answer OS_OK. */
    enum os_status (*leer)(void *ctx, uint32_t id, uint64_t pos, uint8_t *buf, uint32_t n);
    /* Grows the file id to tam bytes, zero beyond the old end. OS_OK;
     * OS_NO_MEMORY without space, and then nothing changes (D-334, 14); or the
     * status of another failure. */
    enum os_status (*crecer)(void *ctx, uint32_t id, uint64_t tam);
    /* Truncates the file id to 0 bytes. OS_OK, or the status of the failure;
     * ram always answers OS_OK. */
    enum os_status (*truncar)(void *ctx, uint32_t id);
    /* Copies n bytes of buf into the file id at pos; pos + n <= tam. OS_OK, or
     * the status of the failure; ram always answers OS_OK. */
    enum os_status (*escribir)(void *ctx, uint32_t id, uint64_t pos, const uint8_t *buf, uint32_t n);
    /* Bytes of the space of the volume that data do not use, in *bytes.
     * OS_OK, or the status of the failure that kept them from being counted
     * (BUG-022); ram and bootfs always answer OS_OK. */
    enum os_status (*libre)(void *ctx, uint64_t *bytes);
    /*
     * Enumeration (Spec H10, H10b; D-344, 4): the first entry of the
     * directory dir at or after the position *cursor (0 is the first), in *e,
     * and in *cursor the position after it; *end = 1 and nothing else when
     * none is left. The PFS keeps nothing between calls: the cursor is all
     * the state, and an entry changed between two calls is seen or not as
     * its position falls. OS_OK, or the status of the failure.
     */
    enum os_status (*list)(void *ctx, uint32_t dir, uint32_t *cursor, struct files_entry *e, uint32_t *end);
    /* Returns one use of id (D-344, 8); null if the identities need none. */
    void (*release)(void *ctx, uint32_t id);
};

/* 1 if a and b are the same name under the rule comparacion (FILES_COMPARA_*). */
int files_nombres_iguales(uint32_t comparacion, const char *a, uint32_t la, const char *b, uint32_t lb);
