/*
 * The FAT16 volume of the host tests of directories and of file management
 * (Spec H10, H10b; Spec SG, R2): the template of test/fixtures/h9/plantilla/ in
 * RAM, as in test_fat16_escritura.c, whose n-th write or read can fail, with a tree
 * added by hand from the rules of the FAT specification (misc/fatspec.pdf,
 * p. 23 and 25), mounted in an LFS:
 *
 *   SUB      directory, clusters 17 -> 18 (128 entries)
 *     .      cluster 17
 *     ..     cluster 0 (the parent is the root)
 *     A.TXT  5 bytes «hola\n», cluster 19
 *     INNER  directory, cluster 20
 *       .    cluster 20
 *       ..   cluster 17
 *
 * Included by one .c per program: every name is static.
 */

#pragma once

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bloques.h"
#include "comprobador.h"
#include "fat16.h"
#include "files.h"
#include "particion.h"
#include "prueba.h"
#include "ram.h"

#ifndef PLANTILLA
#define PLANTILLA "test/fixtures/h9/plantilla"
#endif

#define DISK_SECTORS 257040u
#define BOOT 63u
#define FAT1 64u
#define FAT2 315u
#define ROOT_LBA 566u
#define DATA 598u
#define CLUSTER_BYTES 2048u
#define ENTRIES_PER_CLUSTER 64u

#define PIDS 4u
#define SLOTS 2u
#define R GEN_OBJREF_MODE_READ
#define W GEN_OBJREF_MODE_WRITE
#define RW (GEN_OBJREF_MODE_READ | GEN_OBJREF_MODE_WRITE)
#define DW GEN_OBJREF_MODE_DENY_WRITE
#define OPEN GEN_OBJREF_OPEN_EXISTING
#define CREATE GEN_OBJREF_OPEN_CREATE
#define REPLACE GEN_OBJREF_OPEN_REPLACE

static const os_procid_t P1 = { 0x100000001ull };
static const os_procid_t P2 = { 0x100000002ull };

/* ---- disk in RAM; the n-th write or read can fail */

struct ram_disk {
    uint8_t *d;
    unsigned writes;
    unsigned fail_n;   /* the fail_n-th write fails (1 is the first); 0: none */
    int done;          /* 1: the write that fails was done all the same */
    unsigned reads;
    unsigned fail_read;   /* the fail_read-th read fails; 0: none */
};

static struct ram_disk disk;
static uint8_t *template_bytes;

static inline void disk_info(void *ctx, struct blq_info *info)
{
    (void)ctx;
    info->sectores = DISK_SECTORS;
    info->bytes = BLQ_SECTOR;
}

static enum blq_resultado disk_read(void *ctx, uint64_t lba, uint32_t n, uint8_t *buf, struct blq_diagnostico *diag)
{
    struct ram_disk *r = ctx;
    enum blq_resultado res = blq_rango(DISK_SECTORS, BLQ_OP_LEER, lba, n, diag);

    r->reads++;
    if (r->fail_read != 0 && r->reads == r->fail_read) {
        blq_diagnosticar(diag, BLQ_ERROR_DISPOSITIVO, BLQ_OP_LEER, lba, n, BLQ_FASE_DISPOSITIVO, 0x51, 0x10, 1);
        return BLQ_ERROR_DISPOSITIVO;
    }
    if (res == BLQ_OK)
        memcpy(buf, r->d + lba * BLQ_SECTOR, (size_t)n * BLQ_SECTOR);
    return res;
}

static enum blq_resultado disk_write(void *ctx, uint64_t lba, uint32_t n, const uint8_t *buf,
                                     struct blq_diagnostico *diag)
{
    struct ram_disk *r = ctx;
    enum blq_resultado res;

    r->writes++;
    if (r->fail_n != 0 && r->writes == r->fail_n) {
        if (r->done && blq_rango(DISK_SECTORS, BLQ_OP_ESCRIBIR, lba, n, diag) == BLQ_OK)
            memcpy(r->d + lba * BLQ_SECTOR, buf, (size_t)n * BLQ_SECTOR);
        blq_diagnosticar(diag, BLQ_ERROR_DISPOSITIVO, BLQ_OP_ESCRIBIR, lba, n, BLQ_FASE_DISPOSITIVO, 0x51, 0x10, 1);
        return BLQ_ERROR_DISPOSITIVO;
    }
    res = blq_rango(DISK_SECTORS, BLQ_OP_ESCRIBIR, lba, n, diag);
    if (res == BLQ_OK)
        memcpy(r->d + lba * BLQ_SECTOR, buf, (size_t)n * BLQ_SECTOR);
    return res;
}

static enum blq_resultado disk_flush(void *ctx, struct blq_diagnostico *diag)
{
    (void)ctx;
    (void)diag;
    return BLQ_OK;
}

static const struct blq_dispositivo device = {&disk, disk_info, disk_read, disk_write, disk_flush};

static inline void read_template(void)
{
    char path[1024], line[256];
    unsigned long long total = 0, a, n;
    FILE *idx, *bin;

    template_bytes = ASIGNADO((uint8_t *)calloc(DISK_SECTORS, BLQ_SECTOR));
    snprintf(path, sizeof path, "%s/indice.txt", PLANTILLA);
    idx = fopen(path, "r");
    snprintf(path, sizeof path, "%s/sectores.bin", PLANTILLA);
    bin = fopen(path, "rb");
    if (idx == NULL || bin == NULL) {
        fprintf(stderr, "no se pudo abrir la plantilla en %s\n", PLANTILLA);
        exit(2);
    }
    while (fgets(line, sizeof line, idx) != NULL) {
        if (line[0] == '#' || sscanf(line, "sectores %llu", &total) == 1)
            continue;
        if (sscanf(line, "%llu %llu", &a, &n) == 2 &&
            (total != DISK_SECTORS || a + n > DISK_SECTORS ||
             fread(template_bytes + a * BLQ_SECTOR, BLQ_SECTOR, n, bin) != n)) {
            fprintf(stderr, "plantilla inválida\n");
            exit(2);
        }
    }
    fclose(idx);
    fclose(bin);
}

/* ---- the volume and its tree */

static struct blq_particion part;
static struct blq_mbr_entrada mbr;
static struct blq_diagnostico diag;
static struct files_fat16 fat;
static uint32_t current[PIDS];
static struct files_reserva reservations[PIDS * SLOTS];
static struct files_fs fs;
static struct files_pfs pfs;
static uint32_t vol;
static struct comp_informe report;

static inline void put16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static inline void put32(uint8_t *p, uint32_t v)
{
    put16(p, v);
    put16(p + 2, v >> 16);
}

static uint8_t *cluster(uint32_t c)
{
    return disk.d + ((uint64_t)DATA + (uint64_t)(c - 2u) * 4u) * BLQ_SECTOR;
}

static uint8_t *root_entry(uint32_t e)
{
    return disk.d + (uint64_t)ROOT_LBA * BLQ_SECTOR + e * 32u;
}

/* Entry e of the directory SUB (clusters 17 and 18). */
static uint8_t *sub_entry(uint32_t e)
{
    return cluster(e < ENTRIES_PER_CLUSTER ? 17u : 18u) + (e % ENTRIES_PER_CLUSTER) * 32u;
}

static inline void fat_both(uint32_t c, uint32_t v)
{
    uint64_t off = (uint64_t)c * 2u;

    put16(disk.d + (FAT1 + off / BLQ_SECTOR) * BLQ_SECTOR + off % BLQ_SECTOR, v);
    put16(disk.d + (FAT2 + off / BLQ_SECTOR) * BLQ_SECTOR + off % BLQ_SECTOR, v);
}

/* A short entry: 11 name bytes, attributes, first cluster and size; write date 0x5A91, time 0x6000. */
static inline void put_entry(uint8_t *d, const char *name11, uint32_t attr, uint32_t first, uint32_t size)
{
    memset(d, 0, 32);
    memcpy(d, name11, 11);
    d[11] = (uint8_t)attr;
    put16(d + 22, 0x6000u);
    put16(d + 24, 0x5A91u);
    put16(d + 26, first);
    put32(d + 28, size);
}

/* The first entry of the root with 0 in byte 0. */
static uint32_t first_free_root_entry(void)
{
    uint32_t e;

    for (e = 0; e < 512 && root_entry(e)[0] != 0; e++)
        ;
    return e;
}

/*
 * How the device fails (Spec SG, R3): the n-th write is not done, the n-th write is done
 * but its answer is an error, or the n-th read fails.
 */
enum fault { WRITE_LOST, WRITE_DONE, READ_FAILS, FAULTS };

static inline void set_fault(enum fault how, unsigned n)
{
    disk.writes = disk.reads = 0;
    disk.fail_n = how == READ_FAILS ? 0 : n;
    disk.done = how == WRITE_DONE;
    disk.fail_read = how == READ_FAILS ? n : 0;
}

/* The tree of the header, on a fresh copy of the template. */
static inline void build_tree(void)
{
    uint32_t e;

    if (disk.d == NULL)
        disk.d = ASIGNADO((uint8_t *)malloc((size_t)DISK_SECTORS * BLQ_SECTOR));
    memcpy(disk.d, template_bytes, (size_t)DISK_SECTORS * BLQ_SECTOR);
    set_fault(WRITE_LOST, 0);
    e = first_free_root_entry();
    put_entry(root_entry(e), "SUB        ", 0x10, 17, 0);
    fat_both(17, 18);
    fat_both(18, 0xFFFF);
    fat_both(19, 0xFFFF);
    fat_both(20, 0xFFFF);
    memset(cluster(17), 0, 2u * CLUSTER_BYTES);   /* 17 and 18 */
    memset(cluster(19), 0, CLUSTER_BYTES);
    memset(cluster(20), 0, CLUSTER_BYTES);
    put_entry(sub_entry(0), ".          ", 0x10, 17, 0);
    put_entry(sub_entry(1), "..         ", 0x10, 0, 0);
    put_entry(sub_entry(2), "A       TXT", 0x20, 19, 5);
    put_entry(sub_entry(3), "INNER      ", 0x10, 20, 0);
    memcpy(cluster(19), "hola\n", 5);
    put_entry(cluster(20), ".          ", 0x10, 20, 0);
    put_entry(cluster(20) + 32, "..         ", 0x10, 17, 0);
}

/*
 * Empties the read cache of the PFS (Spec SC, 4.3; D-351, 4): it does not see a
 * disk changed by the test, or a device that starts to fail, behind the
 * mounted volume while it holds a copy. As a new mount of the volume does.
 */
static inline void forget_copies(void)
{
    uint32_t i;

    for (i = 0; i < FAT16_CACHE_SECTORS; i++)
        fat.cache[i].lba = fat.cache[i].used = 0;
    fat.last_data.lba = 0;
}

static inline void mount_disk(void)
{
    if (blq_particion_abrir(&part, &device, &mbr, &diag) != BLQ_MBR_OK) {
        printf("la partición de la plantilla no se abrió\n");
        exit(2);
    }
    CHECK_EQ(files_fat16_montar(&fat, &part.vista, &diag), FAT16_OK);
    files_init(&fs, current, reservations, PIDS, SLOTS);
    files_fat16_pfs(&fat, FAT16_MODO_ESCRITURA, &pfs);
    CHECK_EQ(files_montar(&fs, "disk", 4, &pfs, &vol), OS_OK);
    disk.writes = 0;
}

static inline void prepare(void)
{
    build_tree();
    mount_disk();
}

/* The volume is consistent; the findings are printed otherwise. */
#define CONSISTENT()                                                    \
    do {                                                                \
        CHECK_EQ(comp_comprobar(disk.d + (uint64_t)BOOT * BLQ_SECTOR, DISK_SECTORS - BOOT, &report), 0); \
        if (report.total != 0)                                          \
            printf("%s", report.texto);                                 \
    } while (0)

/* Uses of identities that the FAT PFS counts (D-344, 8). */
static inline uint32_t uses_total(void)
{
    uint32_t k, n = 0;

    for (k = 0; k < FAT16_IDS_MAX; k++)
        n += fat.ent[k].uses;
    return n;
}

/* Uses of the identity of the file that the hold or open of path reaches, through a hold of P2. */
static inline uint32_t identity_of(const char *path)
{
    uint32_t ret = 0;
    uint64_t file = 0, size = 0;

    CHECK_EQ(files_retener(&fs, P2, path, (uint32_t)strlen(path), R, &ret, &file, &size), OS_OK);
    files_fin_proceso(&fs, P2);
    return (uint32_t)file;
}

static inline uint32_t uses_of(uint32_t id)
{
    uint32_t k;

    for (k = 0; k < FAT16_IDS_MAX; k++) {
        if (fat.ent[k].uses != 0 && fat.ent[k].id == id)
            return fat.ent[k].uses;
    }
    return 0;
}

static os_handle_t hd(uint32_t i)
{
    return os_handle_make(i, 1);
}

static inline enum os_status open_refusing(uint32_t h, const char *path, uint32_t disp, uint32_t mode, uint32_t refuse)
{
    os_objid_t obj;
    uint32_t rights, action;

    return files_abrir(&fs, P1, hd(h), path, (uint32_t)strlen(path), disp, mode, 0, refuse, &obj, &rights, &action);
}

static inline enum os_status open_p(os_procid_t p, uint32_t h, const char *path, uint32_t disp, uint32_t mode, uint64_t cb)
{
    os_objid_t obj;
    uint32_t rights, action;

    return files_abrir(&fs, p, hd(h), path, (uint32_t)strlen(path), disp, mode, cb, 0, &obj, &rights, &action);
}

static inline enum os_status open_h(uint32_t h, const char *path, uint32_t disp, uint32_t mode)
{
    return open_p(P1, h, path, disp, mode, 0);
}

static inline enum os_status exists(const char *path, uint32_t *dir)
{
    return files_existe(&fs, path, (uint32_t)strlen(path), dir);
}

static inline enum os_status hold(os_procid_t p, const char *path, uint32_t mode)
{
    uint32_t ret = 0;
    uint64_t file = 0, size = 0;

    return files_retener(&fs, p, path, (uint32_t)strlen(path), mode, &ret, &file, &size);
}

static inline enum os_status write_all(uint32_t h, const char *text)
{
    uint64_t n = 0;
    uint32_t len = (uint32_t)strlen(text);
    enum os_status st = files_escribir(&fs, os_procid_index(P1), 0, hd(h), (const uint8_t *)text, len, len, 0, &n);

    CHECK_EQ(n, st == OS_OK ? len : n);
    return st;
}
