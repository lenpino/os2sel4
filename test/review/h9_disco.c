/* Directed host checks for the H9a ATA diagnostic and the H9b FAT mount. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "ata_pio.h"
#include "fat16.h"

struct ata_sim {
    uint8_t final;
    int issued;
    unsigned error_reads;
};

static uint8_t in8(void *ctx, uint16_t port)
{
    struct ata_sim *sim = ctx;

    if (port == ATA_ERROR) {
        sim->error_reads++;
        return ATA_ABRT;
    }
    return ATA_DRDY | (sim->issued ? sim->final : 0);
}

static void out8(void *ctx, uint16_t port, uint8_t value)
{
    struct ata_sim *sim = ctx;

    if (port == ATA_COMANDO && value == ATA_CMD_VACIAR)
        sim->issued = 1;
}

static int check_ata(uint8_t final, unsigned expected_reads)
{
    struct ata_sim sim = {.final = final};
    struct ata_disco disk = {
        .io = {.ctx = &sim, .in8 = in8, .out8 = out8},
        .limite = {1, 1, 1, 1},
    };
    struct blq_diagnostico diag = {0};
    enum blq_resultado result = ata_comando(&disk, ATA_CMD_VACIAR, BLQ_OP_VACIAR, &diag);

    printf("ATA status=%#x result=%d error_reads=%u hay_error=%u error=%#x\n",
           diag.estado, result, sim.error_reads, diag.hay_error, diag.error);
    return result == BLQ_ERROR_DISPOSITIVO && diag.estado == (ATA_DRDY | final) &&
           sim.error_reads == expected_reads && diag.hay_error == expected_reads;
}

struct partition_sim {
    uint8_t boot[BLQ_SECTOR];
    uint32_t sectors;
};

static void partition_info(void *ctx, struct blq_info *info)
{
    const struct partition_sim *sim = ctx;

    *info = (struct blq_info){.sectores = sim->sectors, .bytes = BLQ_SECTOR};
}

static enum blq_resultado partition_read(void *ctx, uint64_t lba, uint32_t count,
                                         uint8_t *buf, struct blq_diagnostico *diag)
{
    const struct partition_sim *sim = ctx;

    if (lba != 0 || count != 1)
        return BLQ_FUERA_DE_RANGO;
    (void)diag;
    memcpy(buf, sim->boot, BLQ_SECTOR);
    return BLQ_OK;
}

static void put_le(uint8_t *field, uint32_t value, unsigned bytes)
{
    for (unsigned i = 0; i < bytes; i++)
        field[i] = (uint8_t)(value >> (8 * i));
}

static int check_fat(int fat32, enum fat16_montaje expected)
{
    struct partition_sim sim = {.sectors = fat32 ? 70000 : 60000};
    struct blq_dispositivo partition = {.ctx = &sim, .info = partition_info, .leer = partition_read};
    struct files_fat16 fat;
    struct blq_diagnostico diag;
    uint8_t *boot = sim.boot;

    boot[0] = 0xEB;
    boot[2] = 0x90;
    put_le(boot + 11, BLQ_SECTOR, 2);
    boot[13] = 1;
    put_le(boot + 14, fat32 ? 32 : 1, 2);
    boot[16] = 2;
    boot[21] = 0xF8;
    if (fat32) {
        put_le(boot + 32, sim.sectors, 4);
        put_le(boot + 36, 600, 4);   /* BPB_FATSz32 */
        put_le(boot + 44, 2, 4);     /* BPB_RootClus */
        put_le(boot + 48, 1, 2);     /* BPB_FSInfo */
        put_le(boot + 50, 6, 2);     /* BPB_BkBootSec */
    } else {
        put_le(boot + 17, 512, 2);   /* BPB_RootEntCnt */
        put_le(boot + 19, sim.sectors, 2);
        put_le(boot + 22, 240, 2);   /* BPB_FATSz16 */
    }
    boot[510] = 0x55;
    boot[511] = 0xAA;

    enum fat16_montaje result = files_fat16_montar(&fat, &partition, &diag);
    printf("FAT%d mount=%d expected=%d\n", fat32 ? 32 : 16, result, expected);
    return result == expected;
}

int main(void)
{
    int err_control = check_ata(ATA_ERR, 1);
    int df_only = check_ata(ATA_DF, 0);
    int fat16 = check_fat(0, FAT16_OK);
    int fat32 = check_fat(1, FAT16_ES_FAT32);

    return !(err_control && df_only && fat16 && fat32);
}
