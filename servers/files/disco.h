/*
 * The volume disk of the files server (Spec H9, «H9b», «Model», 3; D-331,
 * D-332). Built into files only in the images that declare the ports of the
 * primary ATA channel (h9b, h9bn, h9c and h9cn, OS2_FILES_DISCO); production
 * does not change. Since H9c R3 the volume is mounted read/write (D-334, 12);
 * in h9c, OS2_FILES_FALLA_MARCA adds the two injections of disco.c.
 *
 * files_disco_montar runs IDENTIFY on the ATA PIO backend, opens the
 * partition with blq_particion_abrir (the only use of the raw device,
 * D-331, precision of 11 December 2026) and mounts the FAT16 volume of the
 * view as «disk». Any refusal leaves files without disk, with its reason on
 * COM2 in a line «files: disco …»; ram and bootfs are not affected.
 *
 * With OS2_FILES_MEDIDA (h9bn and h9cm only; D-324), the cycles of the TSC that
 * files spends on each objref.open, io.read and, since Spec SC, io.write and
 * files.list of /disk are kept and written on COM2 when the process that made
 * them ends.
 */

#pragma once

#include <stdint.h>

#include "files.h"
#include "submit.h"

/* Mounts disk in fs, or writes why not. Returns 1 if mounted. Its requests wait for each block with waiter (Spec SR, 4.1). */
int files_disco_montar(struct files_fs *fs, const struct blq_waiter *waiter);

/* After a request of the volume vol: if it is disk and its PFS of disk recorded a failure of the device
 * since the last call, writes its diagnostic record on COM2 (D-332, 3). */
void files_disco_fallas(uint32_t vol);

#ifdef OS2_FILES_MEDIDA
/* The operations measured. */
enum files_medida_op { MEDIDA_OPEN = 0, MEDIDA_READ = 1, MEDIDA_WRITE = 2, MEDIDA_LIST = 3 };

/* 1 if the path is /disk or under it. */
int files_disco_ruta(const uint8_t *nombre, uint32_t largo);
/* 1 if the hold is of a file or directory of disk (Spec SG, R4). */
int files_disco_hold(const struct files_fs *fs, uint32_t hold);
/* 1 if the handle h of the process pid refers to a file of disk. */
int files_disco_handle(const struct files_fs *fs, uint32_t pid, os_handle_t h);
/* Records the cycles of one request; op is an enum files_medida_op. */
void files_disco_medir(uint32_t op, uint64_t ciclos);
/* Writes the cycles recorded and empties the record. */
void files_disco_medidas(void);
#endif
