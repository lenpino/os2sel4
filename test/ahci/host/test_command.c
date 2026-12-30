/*
 * Host tests of the commands of the AHCI probe (Spec SB, 4.3 and 4.4): the
 * fields of the FIS, the header and the descriptors; the limits; the range of
 * the writes, and the pattern of scripts/h9_imagen.py.
 */

#include "ahci.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

#define TABLE 0x123456780ull
#define BUFFER 0x1FFFFF000ull
#define ROOM 8u

static struct ahci_header h;
static uint32_t fis[5];
static struct ahci_prd prds[ROOM + 1];

static int build(struct ahci_request q)
{
    prds[ROOM] = (struct ahci_prd){1, 2, 3, 4};
    return ahci_build(&q, &h, fis, prds, ROOM, TABLE);
}

static void read_command(void)
{
    CHECK_EQ(build((struct ahci_request){ATA_READ_DMA_EXT, 0, 0x0000A1B2C3D4E5F6ull & 0xFFFFFFFFFFFFull, 9, BUFFER, 4096, 0}), 0);
    CHECK_EQ(fis[0], 0x00258027u);
    CHECK_EQ(fis[1], 0x40D4E5F6u);
    CHECK_EQ(fis[2], 0x00A1B2C3u);
    CHECK_EQ(fis[3], 9);
    CHECK_EQ(fis[4], 0);
    CHECK_EQ(h.dw0, 2u << 16 | 5u);
    CHECK_EQ(h.table, 0x23456780u);
    CHECK_EQ(h.table_hi, 1);
    CHECK_EQ(prds[0].addr, 0xFFFFF000u);
    CHECK_EQ(prds[0].addr_hi, 1);
    CHECK_EQ(prds[0].count, 4095);
    CHECK_EQ(prds[1].addr, 0);        /* the second one crosses the 32 bits */
    CHECK_EQ(prds[1].addr_hi, 2);
    CHECK_EQ(prds[1].count, 511);
}

static void write_and_flush(void)
{
    CHECK_EQ(build((struct ahci_request){ATA_WRITE_DMA_EXT, 1, 16384, 128, BUFFER, 65536, 0}), 0);
    CHECK_EQ(fis[0], 0x00358027u);
    CHECK_EQ(h.dw0, 1u << 16 | 1u << 6 | 5u);
    CHECK_EQ(prds[0].count, 65535);
    CHECK_EQ(build((struct ahci_request){.command = ATA_FLUSH_CACHE_EXT}), 0);
    CHECK_EQ(fis[0], 0x00EA8027u);
    CHECK_EQ(fis[1], 0);
    CHECK_EQ(fis[3], 0);
    CHECK_EQ(h.dw0, 5);
}

static void same_piece(void)
{
    unsigned i;

    CHECK_EQ(build((struct ahci_request){ATA_READ_DMA_EXT, 0, 0, 64, BUFFER, 4096, 1}), 0);
    CHECK_EQ(HEADER_PRDTL(h.dw0), 8);
    for (i = 0; i < 8; i++) {
        CHECK_EQ(prds[i].addr, 0xFFFFF000u);
        CHECK_EQ(prds[i].count, 4095);
    }
    CHECK_EQ(prds[ROOM].count, 4); /* nothing after the room */
}

static void not_valid(void)
{
    CHECK_EQ(build((struct ahci_request){ATA_READ_DMA_EXT, 0, 0, 65, BUFFER, 4096, 0}), -1);
    CHECK_EQ(prds[ROOM].count, 4);
    CHECK_EQ(build((struct ahci_request){ATA_READ_DMA_EXT, 0, 0, 0x10000, BUFFER, PRD_MAX_BYTES, 0}), -1);
    CHECK_EQ(build((struct ahci_request){ATA_READ_DMA_EXT, 0, 1ull << 48, 1, BUFFER, 4096, 0}), -1);
    CHECK_EQ(build((struct ahci_request){ATA_READ_DMA_EXT, 0, 0, 1, BUFFER, 0, 0}), -1);
    CHECK_EQ(build((struct ahci_request){ATA_READ_DMA_EXT, 0, 0, 1, BUFFER, 511, 0}), -1);
    CHECK_EQ(build((struct ahci_request){ATA_READ_DMA_EXT, 0, 0, 1, BUFFER, PRD_MAX_BYTES + 2, 0}), -1);
}

static void range(void)
{
    const uint32_t end = LBA_WRITE + N_WRITE;

    CHECK_EQ(write_allowed(LBA_WRITE, 1), 1);
    CHECK_EQ(write_allowed(LBA_WRITE, N_WRITE), 1);
    CHECK_EQ(write_allowed(end - 1, 1), 1);
    CHECK_EQ(write_allowed(LBA_WRITE - 1, 1), 0);
    CHECK_EQ(write_allowed(LBA_WRITE - 1, 2), 0);
    CHECK_EQ(write_allowed(end, 1), 0);
    CHECK_EQ(write_allowed(end - 1, 2), 0);
    CHECK_EQ(write_allowed(LBA_WRITE, 0xFFFFFFFFu), 0);
    CHECK_EQ(write_allowed(LBA_WRITE, 0), 0);
    CHECK_EQ(write_allowed((1ull << 32) + LBA_WRITE, 1), 0);
}

static void pattern_bytes(void)
{
    CHECK_EQ(pattern(0x01020304u, 0, 2), 'O');
    CHECK_EQ(pattern(0x01020304u, 8, 2), '9');
    CHECK_EQ(pattern(0x01020304u, 9, 2), 2);
    CHECK_EQ(pattern(0x01020304u, 10, 2), 4);
    CHECK_EQ(pattern(0x01020304u, 13, 2), 1);
    CHECK_EQ(pattern(1024, 14, 1), (14 * 7 + 1024 * 13 + 101) & 0xFF);
    CHECK_EQ(pattern(1024, 511, 1), (511 * 7 + 1024 * 13 + 101) & 0xFF);
}

int main(void)
{
    PRUEBA(read_command);
    PRUEBA(write_and_flush);
    PRUEBA(same_piece);
    PRUEBA(not_valid);
    PRUEBA(range);
    PRUEBA(pattern_bytes);
    return PRUEBA_FIN();
}
