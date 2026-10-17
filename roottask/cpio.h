/*
 * CPIO newc archive parser (Spec S3, R3; D-53). Without seL4 or libc: tested
 * in the host (test/host/test_cpio_elf.c).
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

struct cpio_entry {
    const char *name;     /* no terminator; name_len bytes */
    size_t name_len;
    const uint8_t *data;
    size_t size;
};

/*
 * Walks the archive: *pos starts at 0. Returns 1 and fills e with the next
 * entry, 0 on reaching TRAILER!!! or the end, and -1 if the archive is
 * malformed.
 */
int cpio_next(const uint8_t *archive, size_t len, size_t *pos, struct cpio_entry *e);

/* Looks up entry name (name_len bytes). Returns 1 if found, 0 if not and -1
 * if the archive is malformed. */
int cpio_find(const uint8_t *archive, size_t len, const char *name, size_t name_len, struct cpio_entry *e);
