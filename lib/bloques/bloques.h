/*
 * Block contract of the disk (Spec H9, section «H9a», «Modelo», 1; D-320,
 * D-331). Standalone C, without seL4.
 *
 * A device of sectors of 512 bytes, in the style of lib/files/pfs.h: a
 * context and four operations. It knows nothing of volumes, names, MBR or
 * FAT (D-320). The result is the contract's own (enum blq_resultado): it does
 * not use os_status and does not touch the IDL; its translation to
 * OS_IO_ERROR is decided in H9b. Every result other than BLQ_OK fills the
 * diagnostic record the caller passes, so that a layer above can forward it
 * unchanged.
 *
 * The contract does not limit n: splitting a request into device commands
 * is the backend's job (R3).
 */

#pragma once

#include <stdint.h>

#define BLQ_SECTOR 512u

enum blq_resultado {
    BLQ_OK = 0,
    BLQ_ERROR_DISPOSITIVO = 1, /* the device reported an error (for ATA, ERR or DF) */
    BLQ_LIMITE = 2,            /* the polling limit ran out (D-331, 2) */
    BLQ_FUERA_DE_RANGO = 3,    /* n = 0 or lba + n beyond the number of sectors */
};

enum blq_operacion {
    BLQ_OP_LEER = 1,
    BLQ_OP_ESCRIBIR = 2,
    BLQ_OP_VACIAR = 3,
};

/* Phase of the diagnostic record. The contract uses BLQ_FASE_RANGO for its own
 * range check; a backend uses values from BLQ_FASE_DISPOSITIVO on. */
#define BLQ_FASE_RANGO 1u
#define BLQ_FASE_DISPOSITIVO 0x100u

/* Diagnostic record of a result other than BLQ_OK. lba and n are those of
 * the request as the layer that produced the record saw it. */
struct blq_diagnostico {
    uint32_t resultado;  /* enum blq_resultado */
    uint32_t operacion;  /* enum blq_operacion */
    uint64_t lba;
    uint32_t n;
    uint32_t fase;       /* BLQ_FASE_* */
    uint32_t estado;     /* last status read from the device; 0 if none */
    uint32_t error;      /* error register; valid if hay_error */
    uint32_t hay_error;  /* 1 if error holds a value read from the device */
};

struct blq_info {
    uint64_t sectores;   /* number of sectors */
    uint32_t bytes;      /* bytes per sector: BLQ_SECTOR */
};

struct blq_dispositivo {
    void *ctx;
    void (*info)(void *ctx, struct blq_info *info);
    /* Reads n sectors from lba into buf (n * BLQ_SECTOR bytes). */
    enum blq_resultado (*leer)(void *ctx, uint64_t lba, uint32_t n, uint8_t *buf,
                               struct blq_diagnostico *diag);
    /* Writes n sectors from buf at lba. BLQ_OK only once the write is complete
     * and the data are on the medium (D-323, D-331 precision of 11 December
     * 2026): if the device keeps a write cache, the backend flushes it before
     * answering. Any failure, of the write or of that flush, is returned as
     * is, never as BLQ_OK. */
    enum blq_resultado (*escribir)(void *ctx, uint64_t lba, uint32_t n, const uint8_t *buf,
                                   struct blq_diagnostico *diag);
    /* Writes to the medium what the device keeps in its cache. It stays an
     * explicit operation; escribir does not depend on the caller calling it. */
    enum blq_resultado (*vaciar)(void *ctx, struct blq_diagnostico *diag);
};

/* BLQ_OK if n > 0 and lba + n <= sectores, without overflow; otherwise
 * BLQ_FUERA_DE_RANGO and diag filled (fase BLQ_FASE_RANGO, no device state). */
enum blq_resultado blq_rango(uint64_t sectores, uint32_t operacion, uint64_t lba, uint32_t n,
                             struct blq_diagnostico *diag);

/* Fills diag for a result other than BLQ_OK. */
void blq_diagnosticar(struct blq_diagnostico *diag, enum blq_resultado resultado, uint32_t operacion,
                      uint64_t lba, uint32_t n, uint32_t fase, uint32_t estado, uint32_t error,
                      uint32_t hay_error);
