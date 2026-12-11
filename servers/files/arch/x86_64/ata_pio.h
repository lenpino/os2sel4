/*
 * ATA PIO backend of the block contract (Spec H9, «H9a», «Modelo», 3 to 5;
 * D-319, D-320, D-323, D-331). Primary channel, master device, LBA28, by
 * polling with nIEN = 1 on the alternate status, without IRQ (D-331, 1).
 *
 * The logic (ata_pio.c) is plain C without seL4: the four port accesses are
 * behind struct ata_puertos, so that the host tests (test/ata/) drive it with
 * a simulated device. The seL4 accesses are in ata_puertos.c.
 *
 * Every value of ATA used here (ports, status and error bits, commands,
 * IDENTIFY words) has its entry in docs/fuentes.md («ATA PIO»), which
 * separates what H9 R1 observed from what only ATA/ATAPI-6 (T13/1410D
 * revision 3b) supports (D-331, precision of 11 December 2026).
 */

#pragma once

#include <stdint.h>

#include "bloques.h"

/* Ports of the primary channel: a convention of the PC platform, observed
 * in A and B (H9 R1 and H9a R3) and not documented in the corpus. ATA/ATAPI-6
 * defines each register only by its CS and DA signals (docs/fuentes.md, «ATA
 * PIO»). Valid only for A and B (D-319): another configuration must verify
 * them again. */
#define ATA_DATOS 0x1F0u        /* 16-bit data */
#define ATA_ERROR 0x1F1u        /* read: error register */
#define ATA_CONTEO 0x1F2u       /* sector count */
#define ATA_LBA_BAJO 0x1F3u     /* LBA bits 0 to 7 */
#define ATA_LBA_MEDIO 0x1F4u    /* LBA bits 8 to 15 */
#define ATA_LBA_ALTO 0x1F5u     /* LBA bits 16 to 23 */
#define ATA_UNIDAD 0x1F6u       /* device: LBA bits 24 to 27, LBA mode, master */
#define ATA_COMANDO 0x1F7u      /* write: command; read: status */
#define ATA_CONTROL 0x3F6u      /* write: device control; read: alternate status */

/* Status bits. */
#define ATA_BSY 0x80u
#define ATA_DRDY 0x40u
#define ATA_DF 0x20u
#define ATA_DRQ 0x08u
#define ATA_ERR 0x01u

/* Error register: command aborted. */
#define ATA_ABRT 0x04u

/* Device control: nIEN, interrupt disabled. */
#define ATA_NIEN 0x02u

/* Device register: master, as H9 R1 used it (0xA0 for IDENTIFY; 0xE0 with
 * the LBA mode bit and LBA bits 24 to 27 for the data commands). */
#define ATA_UNIDAD_MAESTRO 0xA0u
#define ATA_UNIDAD_LBA 0xE0u

/* Commands. */
#define ATA_CMD_IDENTIFY 0xECu
#define ATA_CMD_LEER 0x20u      /* READ SECTORS */
#define ATA_CMD_ESCRIBIR 0x30u  /* WRITE SECTORS */
#define ATA_CMD_VACIAR 0xE7u    /* FLUSH CACHE */

/* IDENTIFY words. */
#define ATA_ID_SECTORES 60u     /* words 60 and 61: sectors addressable by LBA28 */
#define ATA_ID_COMANDOS 83u     /* bit 12: FLUSH CACHE supported */
#define ATA_ID_ACTIVOS 85u      /* bit 5: write cache enabled */
#define ATA_ID_FLUSH 0x1000u
#define ATA_ID_CACHE 0x0020u
#define ATA_ID_PALABRAS 256u

/* LBA28: words 60 and 61 give the number of addressable sectors, at most
 * 0FFFFFFFh (ATA/ATAPI-6, 8.15.29); a larger value is capped, so the last
 * valid LBA is at most 0FFFFFFEh. */
#define ATA_LBA28_SECTORES 0x0FFFFFFFu

/* A device command moves at most 255 sectors (instruction of R3, 1). */
#define ATA_MAX_SECTORES 255u

/*
 * Phases of a command and their polling limits (D-331, 2). A limit is the
 * maximum number of reads of the alternate status in that phase. H9 R1
 * measured about 4 to 5 µs per port access in A and B (R1 report, «Medicio-
 * nes»), so the equivalences below are approximate. They are provisional
 * limits against a device that does not answer, not a real-time guarantee.
 *
 *   PREVIA before writing the device register, BSY = 0 and DRQ = 0
 *          (ATA/ATAPI-6, 7.7.3).
 *   LISTO  after selecting the device and before writing the command
 *          register, BSY = 0, DRQ = 0 and DRDY = 1 (7.4.3).
 *          In PREVIA and LISTO the status may still carry ERR of the previous
 *          command (for example the aborted one of the controlled test): it
 *          stays set until a new command is written (7.15.6.7), so ERR and DF
 *          are not checked there.
 *   DATOS  before every sector, BSY = 0 and DRQ = 1; ERR or DF end the
 *          command with BLQ_ERROR_DISPOSITIVO.
 *   FIN    after the last sector, or after a command without data, BSY = 0
 *          and DRQ = 0; ERR or DF end it with BLQ_ERROR_DISPOSITIVO.
 *
 * After every data block, one read of the alternate status is discarded
 * before DATOS or FIN: the wait of one PIO transfer cycle of 9.5 (HPIOI1)
 * and 9.6 (HPIOO0).
 */
#define ATA_ETAPA_LISTO 0u
#define ATA_ETAPA_DATOS 1u
#define ATA_ETAPA_FIN 2u
#define ATA_ETAPA_PREVIA 3u
#define ATA_ETAPAS 4u

/* Reads of the alternate status that make the 400 ns pause after writing
 * the device or the command register; they come before the polling. */
#define ATA_LECTURAS_PAUSA 4u

/* Reads of the alternate status discarded after every data block. */
#define ATA_LECTURAS_BLOQUE 1u

#define ATA_LIMITE_PREVIA 100000u    /* about 0.4 to 0.5 s */
#define ATA_LIMITE_LISTO 100000u     /* about 0.4 to 0.5 s */
#define ATA_LIMITE_DATOS 1000000u    /* about 4 to 5 s */
#define ATA_LIMITE_FIN 1000000u      /* about 4 to 5 s: also FLUSH CACHE */

/* Phase of the diagnostic record (bloques.h): the command in bits 16 to 23
 * and the stage in the low bits, from BLQ_FASE_DISPOSITIVO on. For example,
 * 0x300101 is the stage DATOS of WRITE SECTORS. */
#define ATA_FASE(cmd, etapa) (BLQ_FASE_DISPOSITIVO | ((uint32_t)(cmd) << 16) | (uint32_t)(etapa))
#define ATA_FASE_COMANDO(fase) (((fase) >> 16) & 0xFFu)
#define ATA_FASE_ETAPA(fase) ((fase) & 0xFFu)

/* The four port accesses. A failure of the platform reads as 0xFF or 0xFFFF
 * (a floating bus): BSY stays set and the phase ends by its limit. */
struct ata_puertos {
    void *ctx;
    uint8_t (*in8)(void *ctx, uint16_t puerto);
    void (*out8)(void *ctx, uint16_t puerto, uint8_t v);
    uint16_t (*in16)(void *ctx, uint16_t puerto);
    void (*out16)(void *ctx, uint16_t puerto, uint16_t v);
};

struct ata_disco {
    struct ata_puertos io;
    struct blq_dispositivo dispositivo;  /* the contract; dispositivo.ctx points here */
    uint64_t sectores;                   /* words 60 and 61 of IDENTIFY, at most ATA_LBA28_SECTORES */
    uint16_t comandos;                   /* word 83, recorded */
    uint16_t activos;                    /* word 85 */
    uint32_t cache_activa;               /* 1 if word 85 announces the write cache */
    uint32_t limite[ATA_ETAPAS];         /* ATA_LIMITE_*; the host tests read them */
    /* FLUSH CACHE aborted on a device that does not announce the write
     * cache: accepted (D-331, 5) and recorded here. */
    uint32_t abrt_aceptados;
    struct blq_diagnostico ultimo_abrt;
};

/*
 * Sets nIEN, selects the master and runs IDENTIFY: id receives the 256
 * words. With BLQ_OK, d->dispositivo is the contract over the device. With
 * another result, diag holds the record (operation BLQ_OP_LEER, lba 0, n 1).
 */
enum blq_resultado ata_iniciar(struct ata_disco *d, const struct ata_puertos *io,
                               uint16_t id[ATA_ID_PALABRAS], struct blq_diagnostico *diag);

/*
 * A command without data transfer: selects the master, writes cmd and waits
 * for the end. FLUSH CACHE goes through it; the controlled test of ERR and
 * ABRT of h9a (D-331, precision of 11 December 2026) too. diag is filled
 * with operacion, lba 0 and n 0 for a result other than BLQ_OK.
 */
enum blq_resultado ata_comando(struct ata_disco *d, uint8_t cmd, uint32_t operacion,
                               struct blq_diagnostico *diag);
