/*
 * The partition of the disk, found through sector 0 (Spec H9, «H9a»,
 * «Modelo», 2, and «Reglas del MBR»; D-322, D-331, 5). Standalone C, without
 * seL4.
 *
 * blq_particion_abrir reads sector 0 through the block contract and accepts
 * only what H9 R1 observed in the images of ArcaOS. If it accepts it, the
 * partition is a view that fulfils the same contract: relative LBA, and
 * every access outside the partition is refused with BLQ_FUERA_DE_RANGO
 * before it reaches the device. Nothing here writes sector 0 to 62 (track 0,
 * D-322) and nothing knows FAT.
 */

#pragma once

#include <stdint.h>

#include "bloques.h"

/* Positions in sector 0 (docs/fuentes.md, «MBR»). */
#define BLQ_MBR_TABLA 446u        /* first of the four entries of 16 bytes */
#define BLQ_MBR_ENTRADA 16u
#define BLQ_MBR_FIRMA 510u        /* 0x55, 0xAA */
#define BLQ_MBR_TIPO_FAT16 0x06u  /* the only type accepted (D-331, 5) */
#define BLQ_PISTA0_ULTIMO 62u     /* last sector of track 0 (D-322) */

/* Outcome of blq_particion_abrir: one reason per rule of D-331 (5). */
enum blq_mbr {
    BLQ_MBR_OK = 0,
    BLQ_MBR_ERROR_DISPOSITIVO = 1, /* sector 0 could not be read; diag holds the device record */
    BLQ_MBR_FIRMA_INVALIDA = 2,    /* bytes 510 and 511 are not 0x55 0xAA (rule 1) */
    BLQ_MBR_ENTRADA0_VACIA = 3,    /* entry 0 is all zero (rule 2) */
    BLQ_MBR_TIPO = 4,              /* entry 0 is not of type 0x06 (rule 2) */
    BLQ_MBR_ENTRADAS_EXTRA = 5,    /* entry 1, 2 or 3 has a byte other than zero (rule 2) */
    BLQ_MBR_PISTA0 = 6,            /* start at or below sector 62 (rule 3) */
    BLQ_MBR_SIN_SECTORES = 7,      /* number of sectors 0 (rule 4) */
    BLQ_MBR_FIN_FUERA = 8,         /* start + sectors beyond the disk (rule 4) */
};

/* Entry 0 as read, for the diagnostic (rule 5): the CHS fields and the
 * status byte (the active mark) are recorded, never validated. Valid when
 * sector 0 was read, whatever the outcome. */
struct blq_mbr_entrada {
    uint8_t estado;          /* byte 0: 0x80 active; ignored */
    uint8_t chs_inicio[3];   /* bytes 1 to 3, raw */
    uint8_t tipo;            /* byte 4 */
    uint8_t chs_fin[3];      /* bytes 5 to 7, raw */
    uint32_t lba_inicio;     /* bytes 8 to 11, little endian */
    uint32_t sectores;       /* bytes 12 to 15, little endian */
};

struct blq_particion {
    struct blq_dispositivo vista;    /* the view: vista.ctx points to this struct */
    const struct blq_dispositivo *disco;
    uint64_t inicio;                 /* absolute LBA of the first sector */
    uint64_t sectores;
};

/* Reads sector 0 of disco and applies the rules of D-331 (5). With BLQ_MBR_OK,
 * p->vista is the partition. With another outcome, p->vista is not usable;
 * with BLQ_MBR_ERROR_DISPOSITIVO, diag holds the record of the device
 * unchanged. entrada is filled whenever sector 0 was read. */
enum blq_mbr blq_particion_abrir(struct blq_particion *p, const struct blq_dispositivo *disco,
                                 struct blq_mbr_entrada *entrada, struct blq_diagnostico *diag);
