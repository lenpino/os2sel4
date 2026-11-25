/*
 * PFS of the volume ram (Spec H7, R1; D-140, D-255, D-282, D-288): files in
 * RAM, read and write, without persistence. A file is a chain of blocks of
 * FILES_BLOQUE bytes in a pool that the caller provides. The space limit
 * counts bytes of file data (the sum of the sizes); the LFS adds the bytes
 * reserved by the writes in progress (D-255, 3). The pool has room for the
 * limit plus one partial block per file, so a growth that the limit admits
 * always finds blocks.
 *
 * Name rules (D-282; Spec H7, «Decisiones de implementación aceptadas (R1)»):
 * a name keeps the form written when the file was created; two names are
 * equal ignoring ASCII case; at most FILES_NOMBRE_MAX bytes.
 */

#pragma once

#include <stdint.h>

#include "pfs.h"

#define FILES_BLOQUE 4096u
#define FILES_NADA 0xFFFFFFFFu

#ifndef FILES_MAX_ARCHIVOS
#define FILES_MAX_ARCHIVOS 64u
#endif
#define FILES_NOMBRE_MAX 255u

struct files_archivo {
    int usado;
    uint32_t largo;               /* bytes of nombre */
    char nombre[FILES_NOMBRE_MAX];
    uint64_t tam;
    uint32_t primero;             /* first block, or FILES_NADA */
    uint32_t bloques;             /* blocks in the chain */
};

struct files_ram {
    struct files_archivo arch[FILES_MAX_ARCHIVOS];
    uint8_t *datos;               /* nbloques × FILES_BLOQUE */
    uint32_t *sig;                /* next block of every block */
    uint32_t nbloques, libre;     /* free list */
    uint64_t limite, usado;
};

/* Blocks the pool needs for a limit: the limit plus one partial block per file. */
#define FILES_BLOQUES(limite) ((uint32_t)(((limite) + FILES_BLOQUE - 1) / FILES_BLOQUE) + FILES_MAX_ARCHIVOS)

/* datos: FILES_BLOQUES(limite) × FILES_BLOQUE bytes; sig: FILES_BLOQUES(limite) words. */
void files_ram_init(struct files_ram *r, uint64_t limite, uint8_t *datos, uint32_t *sig);

/* The interface of r for files_montar. */
void files_ram_pfs(struct files_ram *r, struct files_pfs *pfs);

/* The file id of r (the instrumentation of servers/files reads its name and blocks). */
const struct files_archivo *files_ram_archivo(const struct files_ram *r, uint32_t id);
