/*
 * The disks of sut.h: memory, the template and the log of the writes. What a request
 * does to the memory, the server's side (sut.c) calls when it ends.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

#include "device.h"

struct disk disks[DISKS];
static uint8_t *template_bytes;

static uint8_t *sectors_new(void)
{
    uint8_t *p = mmap(0, (size_t)DISK_SECTORS * BLQ_SECTOR, PROT_READ | PROT_WRITE,
                      MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);

    if (p == MAP_FAILED)
        abort();
    return p;
}

void device_init(void)
{
    char path[1024], line[256];
    unsigned long long a, n;
    FILE *idx, *bin;
    unsigned k;

    template_bytes = sectors_new();
    snprintf(path, sizeof path, "%s/indice.txt", PLANTILLA);
    idx = fopen(path, "r");
    snprintf(path, sizeof path, "%s/sectores.bin", PLANTILLA);
    bin = fopen(path, "rb");
    if (idx == 0 || bin == 0) {
        printf("no template in %s\n", PLANTILLA);
        exit(2);
    }
    for (k = 0; k < DISKS; k++)
        disks[k].d = sectors_new();
    while (fgets(line, sizeof line, idx) != 0) {
        if (line[0] == '#' || sscanf(line, "%llu %llu", &a, &n) != 2)
            continue;
        if (a + n > DISK_SECTORS || fread(template_bytes + a * BLQ_SECTOR, BLQ_SECTOR, n, bin) != n)
            exit(2);
        for (k = 0; k < DISKS; k++)
            memcpy(disks[k].d + a * BLQ_SECTOR, template_bytes + a * BLQ_SECTOR, n * BLQ_SECTOR);
    }
    fclose(idx);
    fclose(bin);
}

static void add(struct disk *k, const void *p, uint64_t n)
{
    const uint8_t *b = p;

    while (n--)
        k->log = (k->log ^ *b++) * 16777619u;
}

enum blq_resultado device_do(struct disk *k, unsigned n, enum blq_operacion op, uint64_t lba, uint32_t count,
                             uint8_t *into, const uint8_t *from, struct blq_diagnostico *diag)
{
    int fails = k->fail_n != 0 && n == k->fail_n;
    uint64_t head[3] = { (uint64_t)op, lba, count };
    uint32_t i;

    if (op != BLQ_OP_VACIAR && blq_rango(DISK_SECTORS, op, lba, count, diag) != BLQ_OK)
        abort();   /* the partition checks it before */
    if (op != BLQ_OP_LEER) {
        add(k, head, sizeof head);
        if (op == BLQ_OP_ESCRIBIR)
            add(k, from, (uint64_t)count * BLQ_SECTOR);
        k->writes += op == BLQ_OP_ESCRIBIR;
        k->flushes += op == BLQ_OP_VACIAR;
    }
    if (op == BLQ_OP_LEER && !fails)
        memcpy(into, k->d + lba * BLQ_SECTOR, (size_t)count * BLQ_SECTOR);
    if (op == BLQ_OP_ESCRIBIR && (!fails || k->fail_done)) {
        memcpy(k->d + lba * BLQ_SECTOR, from, (size_t)count * BLQ_SECTOR);
        for (i = 0; i < count; i++)
            k->dirty[(lba + i) / 8u] |= (uint8_t)(1u << ((lba + i) % 8u));
    }
    if (!fails)
        return BLQ_OK;
    blq_diagnosticar(diag, BLQ_ERROR_DISPOSITIVO, op, lba, count, BLQ_FASE_DISPOSITIVO, 0x51, 0x10, 1);
    return BLQ_ERROR_DISPOSITIVO;
}

void disk_reset(void)
{
    unsigned k;

    for (k = 0; k < DISKS; k++) {
        disks[k].count = disks[k].writes = disks[k].flushes = 0;
        disks[k].fail_n = 0;
        disks[k].log = 2166136261u;
    }
}

uint32_t disk_changes(unsigned d)
{
    uint32_t h = 2166136261u, s, i;
    const struct disk *k = &disks[d];

    for (s = 0; s < DISK_SECTORS; s++) {
        const uint8_t *p = k->d + (uint64_t)s * BLQ_SECTOR;

        if (!(k->dirty[s / 8u] & (1u << (s % 8u))) || memcmp(p, template_bytes + (uint64_t)s * BLQ_SECTOR, BLQ_SECTOR) == 0)
            continue;
        h = (h ^ s) * 16777619u;
        for (i = 0; i < BLQ_SECTOR; i++)
            h = (h ^ p[i]) * 16777619u;
    }
    return h;
}
