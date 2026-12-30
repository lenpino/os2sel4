/* Construction of the commands of the AHCI probe (Spec SB, 4.3). See ahci.h. */

#include "ahci.h"

int ahci_build(const struct ahci_request *r, struct ahci_header *h, uint32_t *fis, struct ahci_prd *prds,
               uint32_t prds_room, uint64_t table)
{
    uint64_t left = (uint64_t)r->sectors * SECTOR_BYTES, at = r->buffer;
    uint32_t n = 0;

    /* 16 bits of sector count, 48 of address, and an even piece. */
    if (r->sectors > 0xFFFFu || r->lba >> 48 != 0 ||
        (left != 0 && (r->piece == 0 || r->piece % 2 != 0 || r->piece > PRD_MAX_BYTES)))
        return -1;
    for (; left != 0; n++) {
        uint32_t len = left < r->piece ? (uint32_t)left : r->piece;

        if (n == prds_room || n == 0xFFFFu)
            return -1;
        prds[n].addr = (uint32_t)at;
        prds[n].addr_hi = (uint32_t)(at >> 32);
        prds[n].reserved = 0;
        prds[n].count = len - 1u;
        left -= len;
        if (!r->same_piece)
            at += len;
    }
    fis[0] = FIS_H2D | FIS_C << 8 | (uint32_t)r->command << 16;
    fis[1] = (uint32_t)(r->lba & 0xFFFFFFu) | (r->sectors != 0 ? ATA_DEVICE_LBA << 24 : 0);
    fis[2] = (uint32_t)(r->lba >> 24);
    fis[3] = r->sectors;
    fis[4] = 0;
    h->dw0 = n << 16 | (r->write ? HEADER_WRITE : 0) | FIS_H2D_DWORDS;
    h->bytes = 0;
    h->table = (uint32_t)table;
    h->table_hi = (uint32_t)(table >> 32);
    return 0;
}

int write_allowed(uint64_t lba, uint32_t sectors)
{
    return sectors != 0 && lba >= LBA_WRITE && lba - LBA_WRITE < N_WRITE && sectors <= N_WRITE - (lba - LBA_WRITE);
}

uint8_t pattern(uint32_t lba, unsigned j, unsigned source)
{
    static const char tag[9] = {'O', 'S', '2', 'S', 'E', 'L', '4', 'H', '9'};

    if (j < sizeof tag)
        return (uint8_t)tag[j];
    if (j == 9)
        return (uint8_t)source;
    if (j < 14)
        return (uint8_t)(lba >> (8 * (j - 10)));
    return (uint8_t)(j * 7u + lba * 13u + source * 101u);
}
