/*
 * PFS of the volume bootfs (Spec H7, R1; D-53, D-280, D-288): the CPIO newc
 * archive that the root task maps read-only, read with roottask/cpio.c, the
 * same parser that the loader uses (D-280, 2: the loader and DosOpen see the
 * same bytes for the same name). Read only. A file is an entry of the root
 * of the archive (a name without «/»), and its id is the offset of its
 * header in the archive. Name rules (D-282): the name as stored in the CPIO;
 * two names are equal ignoring ASCII case, as the loader searches (D-149).
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "pfs.h"

struct files_bootfs {
    const uint8_t *cpio;
    size_t len;
};

/* cpio and len: the mapped archive (len 0: an empty volume). */
void files_bootfs_init(struct files_bootfs *b, const uint8_t *cpio, size_t len);

/* The interface of b for files_montar. */
void files_bootfs_pfs(struct files_bootfs *b, struct files_pfs *pfs);
