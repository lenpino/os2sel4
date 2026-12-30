/*
 * AHCI facts and the address check of the AHCI probe (Spec SB, 4.2 and 4.4;
 * D-354). It is part of the probe, not of a driver (stage 2b has its own spec).
 * Every value has its row, with the page, in docs/fuentes.md, «AHCI probe».
 * Nothing here depends on the architecture.
 */

#pragma once

#include <stdint.h>

/* Global registers. */
#define HBA_CAP 0x00u
#define HBA_GHC 0x04u
#define HBA_IS 0x08u
#define HBA_PI 0x0Cu
#define HBA_VS 0x10u
#define HBA_CAP2 0x24u
#define HBA_BOHC 0x28u

#define CAP_S64A (1u << 31)
#define CAP_NCQ (1u << 30)
#define CAP_SSS (1u << 27)
#define CAP_SAM (1u << 18)
#define CAP_NCS(c) ((((c) >> 8) & 0x1Fu) + 1u)
#define CAP_NP(c) (((c) & 0x1Fu) + 1u)
#define GHC_AE (1u << 31)
#define GHC_IE (1u << 1)
#define GHC_HR (1u << 0)
#define CAP2_BOH (1u << 0)
#define BOHC_BOS (1u << 0)
#define BOHC_OOS (1u << 1)
#define BOHC_BB (1u << 4)

/* Port registers: port n at 100h + n * 80h. */
#define HBA_PORT(n) (0x100u + (n) * 0x80u)
#define PORTS_IN_4K 30u
#define PX_CLB 0x00u
#define PX_CLBU 0x04u
#define PX_FB 0x08u
#define PX_FBU 0x0Cu
#define PX_IS 0x10u
#define PX_IE 0x14u
#define PX_CMD 0x18u
#define PX_TFD 0x20u
#define PX_SIG 0x24u
#define PX_SSTS 0x28u
#define PX_SCTL 0x2Cu
#define PX_SERR 0x30u
#define PX_SACT 0x34u
#define PX_CI 0x38u

#define CMD_ST (1u << 0)
#define CMD_SUD (1u << 1)
#define CMD_FRE (1u << 4)
#define CMD_FR (1u << 14)
#define CMD_CR (1u << 15)
#define TFD_BSY 0x80u
#define TFD_DRQ 0x08u
#define TFD_ERR 0x01u
#define SSTS_DET(s) ((s) & 0xFu)
#define DET_READY 3u
#define SCTL_DET 0xFu
#define SCTL_DET_RESET 1u
/* Task file error, host bus fatal, host bus data and interface fatal. */
#define IS_FATAL (0xFu << 27)
#define IS_OVERFLOW (1u << 24)
#define IS_FAILED (IS_FATAL | IS_OVERFLOW)
/* The bits of PxIE are those of PxIS. The probe enables the end of a command
 * (register FIS from the device, or PIO Setup FIS) and the failures. */
#define IS_END 3u

#define SIG_ATA 0x00000101u
#define SIG_ATAPI 0xEB140101u

/* Memory of a port. */
#define LIST_SIZE 0x400u
#define LIST_ALIGN 0x400u
#define FIS_AREA_SIZE 0x100u
#define FIS_AREA_ALIGN 0x100u
#define TABLE_PRDT 0x80u
#define TABLE_ALIGN 0x80u
#define PRD_MAX_BYTES 0x400000u

#define HEADER_WRITE (1u << 6)
#define HEADER_CFL(dw0) ((dw0) & 0x1Fu)
#define HEADER_PRDTL(dw0) ((dw0) >> 16)

struct ahci_header {
    uint32_t dw0;      /* PRDTL in 31:16, W bit 6, length of the FIS in dwords in 4:0 */
    uint32_t bytes;    /* written by the controller: bytes transferred */
    uint32_t table;
    uint32_t table_hi;
    uint32_t reserved[4];
};

struct ahci_prd {
    uint32_t addr;
    uint32_t addr_hi;
    uint32_t reserved;
    uint32_t count;    /* bytes - 1 in 21:0, always odd; bit 31, interrupt */
};

_Static_assert(sizeof(struct ahci_header) == 32, "command header");
_Static_assert(sizeof(struct ahci_prd) == 16, "descriptor");

/* Register FIS from host to device: 5 dwords. */
#define FIS_H2D 0x27u
#define FIS_H2D_DWORDS 5u
#define FIS_C 0x80u

#define ATA_IDENTIFY 0xECu
#define ATA_READ_DMA_EXT 0x25u
#define ATA_WRITE_DMA_EXT 0x35u
#define ATA_FLUSH_CACHE_EXT 0xEAu
#define ATA_DEVICE_LBA 0x40u
#define ID_WORD_COMMANDS 83u
#define ID_EXT (1u << 10 | 1u << 13) /* 48-bit addresses, and FLUSH CACHE EXT */
#define SECTOR_BYTES 512u

/* ---- The only memory that the device may be given ---- */

/* The pool, in physical addresses. The structures that the controller reads
 * (list, FIS area and tables) and the data are apart, so that a descriptor
 * cannot point to the structures. */
struct dma_pool {
    uint64_t control, control_size;
    uint64_t data, data_size;
    int wide;          /* the controller accepts addresses above 4 GB (CAP.S64A) */
};

enum dma_result {
    DMA_OK = 0,
    DMA_LIST,          /* command list out of the pool or not aligned */
    DMA_FIS_AREA,      /* received FIS area, the same */
    DMA_TABLE,         /* command table, the same, or its descriptors do not fit */
    DMA_HEADER,        /* length of the command FIS */
    DMA_DESCRIPTOR,    /* a descriptor out of the data, odd, or too long */
    DMA_WIDE,          /* an address above 4 GB for a controller of 32 bits */
};

/* Checks everything that one command gives to the device: the two bases of
 * the port, the header, the table and its descriptors. prds is the view of the
 * descriptors of the probe, with room for prds_room of them. */
enum dma_result dma_check(const struct dma_pool *p, uint64_t list, uint64_t fis_area,
                          const struct ahci_header *h, const struct ahci_prd *prds, uint32_t prds_room);

/* ---- Commands ---- */

struct ahci_request {
    uint8_t command;
    int write;         /* data from memory to the device */
    uint64_t lba;
    uint32_t sectors;  /* 0 for a command without data or address */
    uint64_t buffer;   /* physical address of the data */
    uint32_t piece;    /* bytes of each descriptor, but for a shorter last one */
    int same_piece;    /* every descriptor points to buffer (Spec SB, 4.5) */
};

/* Writes the command FIS, the descriptors and the header of r. table is the
 * physical address of the command table, and fis and prds are its two parts.
 * Returns 0, or -1 if r is not valid or does not fit in prds_room. It checks no
 * address: that is dma_check(). */
int ahci_build(const struct ahci_request *r, struct ahci_header *h, uint32_t *fis, struct ahci_prd *prds,
               uint32_t prds_room, uint64_t table);

/* ---- The sectors of the disposable disk ---- */

/* The same values are in scripts/ahci_imagen.py. The host writes a pattern in
 * the first range. The probe writes only in the second one. */
#define LBA_HOST 1024u
#define N_HOST 8192u
#define LBA_WRITE 16384u
#define N_WRITE 24704u

/* 1 if every sector of [lba, lba + sectors) is in the range of the writes. */
int write_allowed(uint64_t lba, uint32_t sectors);

/* Byte j of the sector lba, as the source wrote it (0, the host). */
uint8_t pattern(uint32_t lba, unsigned j, unsigned source);
