/*
 * PFS of a FAT16 volume (Spec H9, section «H9b», «Model»,
 * 2; D-318, D-321, D-330, D-332; since «H9c», R2, writing: D-333, D-334).
 * Standalone C, without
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
 * that, files_fat16_pfs gives the PFS of pfs.h in one of two mutually
 * exclusive modes (D-334, 12): read-only, which refuses every operation that
 * could modify the volume, or read/write. Between requests the PFS keeps
 * the free space and a few sectors (below; D-351, which replaces D-332, 6), and
 * what buscar or crear found for each identity that the LFS uses (first
 * cluster, size, attributes and the place of the entry), so that tam needs no
 * read.
 *
 * Subdirectories (Spec H10, H10b; D-339, 1, 5 and 7; D-344, 3 and 8): an
 * existing subdirectory is read and written along its cluster chain in FAT1,
 * like the data of a file. The identity of an entry is the first cluster of
 * its directory (0 for the root, which no subdirectory has) in the high 16
 * bits and the index of the entry in the low 16 (a directory has at most
 * 65 536 entries, p. 25); the LFS never interprets it. It is valid while the
 * LFS has a use of it (pfs.h): the PFS counts the uses of each identity in a
 * table of FAT16_IDS_MAX entries and forgets the identity with the last one;
 * a lookup with the table full answers QUOTA_EXCEEDED. A full subdirectory
 * grows by one cluster of zeros for a new entry (Spec SG, R4; D-352, 9), up to
 * 65 536 entries; the root cannot (DIRECTORY_FULL). The end mark of BUG-021 applies to every directory, across
 * the clusters of a subdirectory (D-339, 7).
 *
 * Writing (D-333, 1 to 3; D-334): a request that allocates clusters writes
 * in the order data -> FAT1 -> the other FATs -> directory entry; a release
 * (truncar, quitar) writes the directory entry first, then FAT1, then the
 * other FATs (D-334, 15), so a failure may leave lost clusters but never an
 * entry whose chain reaches a free cluster. Each sector goes through the
 * durable escribir of the view, and the request answers once they are
 * written (D-323). The whole
 * chain of the file, in every FAT copy, is checked before anything is
 * written; a chain that does not match the size of the file is CORRUPT for
 * writing (the read tolerance of H9b stays for reading). Allocation is first
 * fit from cluster 2. Every region of a file that no write covered, and the
 * rest of every sector written after the file size, is written as zeros
 * (D-334, 7). «EA DATA. SF» and word 0x14 are never written (D-330); a file
 * whose word 0x14 is not 0 is not replaced (ACCESS_DENIED, D-334, 6). A
 * failure of the view stops the request where it happened; no step is
 * undone (D-323, D-333, 1).
 *
 * Directories (Spec SG, R4; 4.6): a new one is written before its entry, in the
 * order cluster -> FAT1 -> the other FATs -> entry; a removed one, and the cluster
 * that a full one takes, follow the orders above. The parent of an identity is
 * found through the «..» of the directory that holds it.
 *
 * Free space (Spec SC, 4.1 and 4.2; D-351, 1 and 2): the PFS keeps the number of
 * free clusters of FAT1 and a hint, a cluster below which FAT1 has none
 * free. Both are unknown after the mount; the first request that needs them
 * reads FAT1 once. A request that changes FAT1 makes them unknown before its
 * first write there, and known again only if all of it succeeds, so that no
 * partial result is ever counted. The search starts at the hint and finds the
 * same cluster as one from cluster 2. files is the only writer of a mounted
 * volume: a change made behind the PFS is not seen (D-351, 4).
 *
 * Read cache (Spec SC, 4.3; D-351, 3 and 5): copies of the last sectors used of
 * the FATs and of the directories, and of the last data sector that leer read.
 * Every read and every write after the mount go through one function each. A
 * write reaches the disk first, and only after BLQ_OK its copy takes the new
 * bytes, so no copy holds a byte that is not on the disk. A write that fails
 * forgets every copy; a read that fails adds none. The checks of the chains are
 * made on every request, over the copies: damage that appears on a mounted disk
 * is seen when the sector is read again.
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

/* Mount modes of files_fat16_pfs (D-334, 12). */
enum fat16_modo {
    FAT16_MODO_LECTURA = 1,     /* read-only: every change of the volume is refused */
    FAT16_MODO_ESCRITURA = 2,   /* read/write */
};

/*
 * Sectors of the FATs and of the directories in the read cache (Spec SC, 4.3 and
 * question 1). Writing checks the whole chain in the two FATs, two sectors for
 * each 512 KB of a file with clusters of 2 KB: 32 cover files of about 6 MB.
 * The only place of the capacity.
 */
#define FAT16_CACHE_SECTORS 32u

/* The copy of a sector that is on the disk; lba 0 (the boot sector) is none. */
struct fat16_copy {
    uint32_t lba;
    uint32_t used;             /* when it was last used, by files_fat16.now */
    uint8_t d[BLQ_SECTOR];
};

/* A sector of a FAT kept during one request; lba 0 (the boot sector) is none. */
struct fat16_sector_fat {
    uint32_t lba;
    uint32_t sucio;            /* 1: changed and not yet written */
    uint8_t d[BLQ_SECTOR];
};

/*
 * Identities in use at the same time (Spec H10, H10b): at least the open
 * objects and the holds of the LFS (files.h) plus those of a request (a
 * rename and its walk to the root, FILES_REQUEST_IDS); servers/files checks it.
 */
#define FAT16_IDS_MAX 640u

/* What buscar or crear found for an identity that the LFS uses (D-344, 8). */
struct fat16_entrada {
    uint32_t uses;      /* uses of the LFS; 0 is a free element */
    uint32_t id;        /* the identity: first cluster of its directory << 16 | index */
    uint32_t lba;       /* the sector of its directory entry */
    uint32_t offset;      /* the offset of the entry in that sector */
    uint32_t tam;       /* DIR_FileSize; 0 for a directory */
    uint16_t primero;   /* DIR_FstClusLO; DIR_FstClusHI is never read (D-330) */
    uint8_t attr;      /* DIR_Attr */
    uint8_t removed;    /* 1 once quitar removed it */
    uint8_t doubt;      /* 1 after a failed write of its entry: tam, primero and attr are read again before use */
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
    uint32_t fat_sectores;     /* BPB_FATSz16 */
    uint32_t num_fats;         /* BPB_NumFATs */
    uint32_t modo;             /* enum fat16_modo, set by files_fat16_pfs */
    /* The free space of FAT1 (D-351, 1); the other two mean nothing while free_known is 0. */
    uint32_t free_known;
    uint32_t free_clusters;    /* entries of FAT1 that are 0 */
    uint32_t hint;             /* FAT1 has no free cluster below it; clusters + 2 at most */
    /* The read cache (D-351, 3). */
    uint32_t now;                                   /* counts the uses of the copies */
    struct fat16_copy cache[FAT16_CACHE_SECTORS];   /* FATs and directories, least recently used out */
    struct fat16_copy last_data;                    /* the last data sector that leer read */
    struct fat16_entrada ent[FAT16_IDS_MAX];
    /* Buffers of the request in progress; nothing in them is used by a later request. */
    uint8_t sector[BLQ_SECTOR];
    uint8_t sector_fat[BLQ_SECTOR];
    struct fat16_sector_fat fat_a;   /* FAT1, while writing */
    struct fat16_sector_fat fat_b;   /* another FAT copy, while writing */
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

/* The PFS of a volume that files_fat16_montar accepted, in the mode modo
 * (enum fat16_modo; any other value is FAT16_MODO_LECTURA). */
void files_fat16_pfs(struct files_fat16 *f, uint32_t modo, struct files_pfs *pfs);
