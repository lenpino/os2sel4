/*
 * PFS of a FAT16 volume, read-only and without a cache (Spec H9, section
 * «H9b», «Model», 2; D-318, D-321, D-330, D-332). Standalone C, without
 * seL4: it reads the volume only through the block contract of lib/bloques,
 * over the view of the partition (D-331, precision of 11 December 2026), and
 * knows nothing of the MBR.
 *
 * Every rule cites its row in docs/fuentes.md: the Microsoft FAT
 * specification v1.03 («misc/fatspec.pdf», p. N; printed page = physical
 * page), the observation of the template (H9 R1, H9a R1) or the ArcaOS probe
 * of H9b R1. The rows are the ones after «Microsoft FAT specification, common
 * to every row below», plus «H9b R2: rules of lib/files/fat16.c».
 *
 * files_fat16_montar reads the boot sector and refuses the volume, with one
 * reason per rule, unless it is FAT16 with 512-byte sectors (D-321). After
 * that, files_fat16_pfs gives the PFS of pfs.h. Only the root directory is
 * read (D-318). The PFS keeps no data of the volume between requests: each
 * buscar reads the root directory again and each leer reads its sectors of
 * the FAT and of the data again (D-332, 6). It keeps only what buscar found
 * for each entry (first cluster and size), so that tam needs no read.
 */

#pragma once

#include <stdint.h>

#include "bloques.h"
#include "pfs.h"

/* Root entries the PFS can name (BPB_RootEntCnt): the value that the
 * specification gives for FAT16 «for maximum compatibility» (p. 10), and
 * that of the template. A larger root is refused with FAT16_RAIZ_GRANDE. */
#define FAT16_RAIZ_MAX 512u

/* Outcome of files_fat16_montar: one reason per rule. The checks that do not
 * depend on the FAT type come first, then the type rule (FAT16_ES_FAT12,
 * FAT16_ES_FAT32), then the checks of a FAT16 volume (FAT16_RAIZ,
 * FAT16_RAIZ_GRANDE, FAT16_FATSZ16, FAT16_FAT_CORTA); BUG-019. */
enum fat16_montaje {
    FAT16_OK = 0,
    FAT16_ERROR_DISPOSITIVO = 1, /* the boot sector could not be read; diag holds the record of the view */
    FAT16_FIRMA = 2,             /* bytes 510 and 511 are not 0x55 0xAA (p. 13) */
    FAT16_SALTO = 3,             /* BS_jmpBoot is neither EB ?? 90 nor E9 ?? ?? (p. 9) */
    FAT16_BYTES_SECTOR = 4,      /* BPB_BytsPerSec other than 512 (p. 9; D-321) */
    FAT16_SEC_POR_CLUSTER = 5,   /* BPB_SecPerClus not 1, 2, 4, ..., 128 (p. 9) */
    FAT16_RESERVADOS = 6,        /* BPB_RsvdSecCnt 0 (p. 9) */
    FAT16_NUM_FATS = 7,          /* BPB_NumFATs 0 (p. 10) */
    FAT16_RAIZ = 8,              /* BPB_RootEntCnt 0, or times 32 not a multiple of 512 (p. 10) */
    FAT16_RAIZ_GRANDE = 9,       /* BPB_RootEntCnt over FAT16_RAIZ_MAX */
    FAT16_TOTAL = 10,            /* BPB_TotSec16 and BPB_TotSec32 both 0 (p. 10) */
    FAT16_TOTAL_FUERA = 11,      /* more sectors than the partition holds (p. 13) */
    FAT16_TAM_FAT = 12,          /* BPB_FATSz16 and BPB_FATSz32 both 0 (p. 14) */
    FAT16_REGIONES = 13,         /* the reserved, FAT and root regions leave no data sector (p. 14) */
    FAT16_ES_FAT12 = 14,         /* CountofClusters < 4085 (p. 15; D-321) */
    FAT16_ES_FAT32 = 15,         /* CountofClusters >= 65525 (p. 15; D-321) */
    FAT16_FATSZ16 = 16,          /* a FAT16 volume with BPB_FATSz16 0 (p. 10 and 14) */
    FAT16_FAT_CORTA = 17,        /* the FAT has fewer entries than CountofClusters + 2 (p. 15) */
};

/* What buscar found in a root entry. */
struct fat16_entrada {
    uint32_t tam;       /* DIR_FileSize */
    uint16_t primero;   /* DIR_FstClusLO; DIR_FstClusHI is never read (D-330) */
    uint16_t visto;     /* 1 once buscar gave this entry as an id */
};

struct files_fat16 {
    const struct blq_dispositivo *vista;   /* the partition; sector 0 is the boot sector */
    /* The geometry, in sectors of the volume (p. 13 and 14). */
    uint32_t sec_por_cluster;
    uint32_t reservados;       /* BPB_RsvdSecCnt: the first sector of FAT1 */
    uint32_t raiz_entradas;    /* BPB_RootEntCnt */
    uint32_t raiz_inicio;      /* FirstRootDirSecNum */
    uint32_t raiz_sectores;    /* RootDirSectors */
    uint32_t datos_inicio;     /* FirstDataSector */
    uint32_t clusters;         /* CountofClusters */
    uint32_t total;            /* TotSec */
    struct fat16_entrada ent[FAT16_RAIZ_MAX];
    /* Buffers of the request in progress; nothing in them is used by a later request. */
    uint8_t sector[BLQ_SECTOR];
    uint8_t sector_fat[BLQ_SECTOR];
    /* The last failure of the view, kept for COM2 (D-332, 3); fallas counts them. */
    struct blq_diagnostico diag;
    uint32_t fallas;
};

/*
 * Reads sector 0 of vista (the boot sector of the volume) and applies the
 * rules of the BPB. FAT16_OK leaves f ready for files_fat16_pfs; with any
 * other outcome f is not usable. With FAT16_ERROR_DISPOSITIVO, diag holds the
 * record of the view unchanged. Nothing is written.
 */
enum fat16_montaje files_fat16_montar(struct files_fat16 *f, const struct blq_dispositivo *vista,
                                      struct blq_diagnostico *diag);

/* The PFS of a volume that files_fat16_montar accepted. */
void files_fat16_pfs(struct files_fat16 *f, struct files_pfs *pfs);
