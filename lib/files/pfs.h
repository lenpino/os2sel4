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
 * added behind a PFS later. A file is named by the PFS with an id that stays
 * valid while the file exists.
 *
 * Since Spec H9, H9b R2 (D-332, 3), buscar and leer return an os_status, so
 * that a PFS over a disk can report a name the volume cannot hold, metadata
 * that contradict themselves and a failure of the device, each apart. Since
 * Spec H9, H9c R2 (D-333, 5), so do crear, quitar, crecer, truncar and
 * escribir: a failure of the device or of the metadata while writing reaches
 * the LFS, which returns it unchanged. ram and bootfs keep their behaviour:
 * ram answers OS_OK, or OS_NO_MEMORY where it answered «no space» before.
 */

#pragma once

#include <stdint.h>

#include "os_tipos.h"

/* Name rules of a volume (D-282), in three separate parts. */
#define FILES_CONSERVA_ESCRITO 1u      /* keeps the name as written when the file was created */
#define FILES_CONSERVA_MAYUSCULAS 2u   /* keeps the name in ASCII upper case (FAT, D-334) */
#define FILES_COMPARA_EXACTA 1u        /* two names are equal byte by byte */
#define FILES_COMPARA_ASCII 2u         /* equal ignoring ASCII case; other bytes byte by byte */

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
    /*
     * Error path (Spec H9, «H9b», «Model», 1; D-332, 3): OS_OK and *id if a
     * file has a name equal to n under cap->comparacion; OS_NOT_FOUND if none
     * has; otherwise the status of the failure, which the LFS returns
     * unchanged (for example OS_NAME_RANGE, OS_BUSY, OS_CORRUPT or
     * OS_IO_ERROR). ram and bootfs answer only OS_OK and OS_NOT_FOUND.
     */
    enum os_status (*buscar)(void *ctx, const char *n, uint32_t largo, uint32_t *id);
    /* An empty file named n (the caller checked that none exists): OS_OK and *id,
     * or the status of the failure (OS_NO_MEMORY without a free entry in ram).
     * Not called on a read-only volume. */
    enum os_status (*crear)(void *ctx, const char *n, uint32_t largo, uint32_t *id);
    /* Removes the file id and its data (the undo of crear). OS_OK, or the
     * status of the failure; ram always answers OS_OK. */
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
};

/* 1 if a and b are the same name under the rule comparacion (FILES_COMPARA_*). */
int files_nombres_iguales(uint32_t comparacion, const char *a, uint32_t la, const char *b, uint32_t lb);
