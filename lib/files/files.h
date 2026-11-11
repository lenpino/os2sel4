/*
 * Core of the files server (Spec S12, R2; D-140, D-254, D-255, D-256): files
 * in RAM, open objects, sharing, the space limit with the reservation of the
 * growth of every write, and the positions. Standalone C, without seL4:
 * tested in the host (test/files/). The caller provides the storage.
 *
 * A file is a chain of blocks of FILES_BLOQUE bytes. The space limit counts
 * bytes of file data (the sum of the sizes) plus the bytes reserved by the
 * writes in progress; the block pool has room for the limit plus one partial
 * block per file, so a write that the limit admits always finds blocks.
 *
 * Every open object is the reference (PID index, handle index) that
 * objref.open registers (D-256): there is no objref.add for files. The
 * operations validate the reference, then whether the object supports the
 * operation, then the right (order of idl/core/io.toml).
 *
 * The open parameters use the bit layout of the observed API (fuentes.md,
 * rows «DosOpen, fsOpenFlags» and «fsOpenMode», S12 R0) as their neutral
 * encoding, so that the facade passes them unchanged (D-256: objects does
 * not interpret them).
 */

#pragma once

#include <stdint.h>

#include "objref.h"
#include "os_tipos.h"

#define FILES_BLOQUE 4096u
#define FILES_NADA 0xFFFFFFFFu

#ifndef FILES_MAX_ARCHIVOS
#define FILES_MAX_ARCHIVOS 64u
#endif
#ifndef FILES_MAX_ABIERTOS
#define FILES_MAX_ABIERTOS 256u
#endif
#define FILES_NOMBRE_MAX 260u

/* Actions (flags): bits 7-4 if the file does not exist, bits 3-0 if it does. */
#define FILES_SI_NUEVO_FALLA 0x00u
#define FILES_SI_NUEVO_CREA 0x10u
#define FILES_SI_EXISTE_FALLA 0x00u
#define FILES_SI_EXISTE_ABRE 0x01u
#define FILES_SI_EXISTE_REEMPLAZA 0x02u

/* Modes: access in bits 2-0, sharing in bits 6-4. Bits 3, 7 (no inheritance),
 * 8, 9, 12, 13 (errors to the caller), 14, 16 and 18 are accepted without
 * effect in RAM, as ArcaOS accepts them (docs/fuentes.md, «Errores de
 * DosOpen»); bit 15 (DASD) opens a volume, not a file: NOT_SUPPORTED. The map
 * rejects the other bits before the name (87); here they are INVALID_ARGUMENT. */
#define FILES_ACCESO_LECTURA 0x0u
#define FILES_ACCESO_ESCRITURA 0x1u
#define FILES_ACCESO_LECTURA_ESCRITURA 0x2u
#define FILES_NIEGA_TODO 0x10u
#define FILES_NIEGA_ESCRITURA 0x20u
#define FILES_NIEGA_LECTURA 0x30u
#define FILES_NIEGA_NADA 0x40u
#define FILES_MODO_SIN_EFECTO 0x57388u
#define FILES_MODO_DASD 0x8000u
#define FILES_MODO_ACEPTADOS (0x7u | 0x70u | FILES_MODO_SIN_EFECTO | FILES_MODO_DASD)

/* Results of an open (pulAction). */
#define FILES_EXISTIA 1u
#define FILES_CREADO 2u
#define FILES_REEMPLAZADO 3u

/* io.query: class 1 file (idl/core/io.toml). */
#define FILES_CLASE_ARCHIVO 1u

struct files_archivo {
    int usado;
    uint32_t largo;               /* bytes of nombre */
    char nombre[FILES_NOMBRE_MAX];
    uint64_t tam;
    uint32_t primero;             /* first block, or FILES_NADA */
    uint32_t bloques;             /* blocks in the chain */
};

struct files_abierto {
    int usado;
    uint32_t archivo;
    uint32_t acceso;              /* FILES_ACCESO_* */
    uint32_t compartir;           /* FILES_NIEGA_* */
    uint64_t pos;
};

struct files_fs {
    struct files_archivo arch[FILES_MAX_ARCHIVOS];
    struct files_abierto ab[FILES_MAX_ABIERTOS];
    struct objref_ent ent[FILES_MAX_ABIERTOS];
    struct objref_tabla refs;
    uint8_t *datos;               /* nbloques × FILES_BLOQUE */
    uint32_t *sig;                /* next block of every block */
    uint32_t nbloques, libre;     /* free list */
    uint64_t limite, usado, reservado;
    uint64_t *reserva;            /* max_pids × max_ranuras, bytes reserved per (PID index, slot) */
    uint32_t max_pids, max_ranuras;
};

/* Blocks the pool needs for a limit: the limit plus one partial block per file. */
#define FILES_BLOQUES(limite) ((uint32_t)(((limite) + FILES_BLOQUE - 1) / FILES_BLOQUE) + FILES_MAX_ARCHIVOS)

/*
 * datos: FILES_BLOQUES(limite) × FILES_BLOQUE bytes; sig: FILES_BLOQUES(limite)
 * words; vigente: max_pids words (lib/objref); reserva: max_pids × max_ranuras.
 */
void files_init(struct files_fs *fs, uint64_t limite, uint8_t *datos, uint32_t *sig, uint32_t *vigente,
                uint64_t *reserva, uint32_t max_pids, uint32_t max_ranuras);

/*
 * objref.open (D-256): opens nombre for (proc, h) and registers the reference.
 * Returns OS_OK with *obj, *derechos and *accion, or: OS_INVALID_ARGUMENT
 * (invalid flags, modes or name), OS_NOT_SUPPORTED (DASD), OS_ACCESS_DENIED (create or replace with
 * cbfile != 0 and read-only access), OS_NOT_FOUND (missing file without
 * create), OS_ALREADY_EXISTS (existing file with «fail if exists»), OS_BUSY
 * (sharing, D-254, 2), OS_NO_MEMORY (no space for cbfile or no free file
 * entry) or OS_QUOTA_EXCEEDED (no free open object). A failed open leaves no
 * object and no reference.
 */
enum os_status files_abrir(struct files_fs *fs, os_procid_t proc, os_handle_t h, const char *nombre, uint32_t largo,
                           uint32_t flags, uint32_t modo, uint64_t cbfile, os_objid_t *obj, uint32_t *derechos,
                           uint32_t *accion);

/* objref.drop: closes the open object of (proc, h), if any. */
void files_cerrar(struct files_fs *fs, os_procid_t proc, os_handle_t h);

/* objref.drop_all and proclife.exit: closes the objects of proc and frees its reservations. */
void files_cerrar_proceso(struct files_fs *fs, os_procid_t proc);

/* xfer.drain: frees the reservation of (PID index, slot). */
void files_drenar(struct files_fs *fs, uint32_t pid, uint32_t ranura);

/*
 * io.write, one chunk (D-255): n bytes of a call of total bytes, at offset
 * desde of it, from the slot of the caller. With desde 0 it reserves the
 * growth of the whole call, or answers OK with 0 bytes and no change if it
 * does not fit (D-255, 1). Writes the chunk at the position of the handle,
 * which advances. OS_IO_ERROR if a later chunk needs more growth than the
 * reservation and the free space hold (D-255, 5).
 */
enum os_status files_escribir(struct files_fs *fs, uint32_t pid, uint32_t ranura, os_handle_t h, const uint8_t *buf,
                              uint32_t n, uint64_t total, uint64_t desde, uint64_t *escritos);

/* io.read: at most cap bytes from the position; 0 at the end of the file. */
enum os_status files_leer(struct files_fs *fs, uint32_t pid, os_handle_t h, uint8_t *buf, uint32_t cap, uint64_t *n);

/*
 * io.seek: whence 0 start, 1 current, 2 end. OS_INVALID_ARGUMENT if the
 * result is negative, OS_INVALID_REQUEST if whence is invalid (refinement of
 * D-128 of 11 November 2026). The position may pass the end.
 */
enum os_status files_mover(struct files_fs *fs, uint32_t pid, os_handle_t h, int64_t off, uint32_t whence,
                           int64_t *pos);

/* io.query and io.flush: the right and nothing else (no cache in RAM). */
enum os_status files_consultar(const struct files_fs *fs, uint32_t pid, os_handle_t h, uint32_t *clase,
                               uint32_t *flags);
enum os_status files_vaciar(const struct files_fs *fs, uint32_t pid, os_handle_t h);

/* Bytes of the limit that are free: limit minus data minus reservations. */
uint64_t files_libre(const struct files_fs *fs);
