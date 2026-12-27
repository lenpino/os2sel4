/*
 * Host tests of directories in lib/files (Spec H10, H10b; D-339, 1, 5 and 7;
 * D-344, 3, 4 and 8): the walk of the LFS through existing subdirectories of
 * a FAT16 volume, files created and written inside them, the end mark of
 * BUG-021 across the clusters of a subdirectory, a full subdirectory, the
 * enumeration (files_list) of FAT, ram and bootfs, and the release of the
 * identities of the PFS on every path, failures included.
 *
 * The disk is the template of test/fixtures/h9/plantilla/ in RAM, as in
 * test_fat16_escritura.c, with a tree added by hand from the rules of the
 * FAT specification (misc/fatspec.pdf, p. 23 and 25):
 *
 *   SUB      directory, clusters 17 -> 18 (128 entries)
 *     .      cluster 17
 *     ..     cluster 0 (the parent is the root)
 *     A.TXT  5 bytes «hola\n», cluster 19
 *     INNER  directory, cluster 20
 *       .    cluster 20
 *       ..   cluster 17
 *
 * After every scenario that writes, the volume goes through the host checker
 * of test/comprobador/, which follows subdirectories on its own.
 */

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

int prueba_fallas;
int prueba_checks;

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

/* ---- disk in RAM; the n-th write can fail */

struct ram_disk {
    uint8_t *d;
    unsigned writes;
    unsigned fail_n;   /* the fail_n-th write fails (1 is the first); 0: none */
};

static struct ram_disk disk;
static uint8_t *template_bytes;

static void disk_info(void *ctx, struct blq_info *info)
{
    (void)ctx;
    info->sectores = DISK_SECTORS;
    info->bytes = BLQ_SECTOR;
}

static enum blq_resultado disk_read(void *ctx, uint64_t lba, uint32_t n, uint8_t *buf, struct blq_diagnostico *diag)
{
    struct ram_disk *r = ctx;
    enum blq_resultado res = blq_rango(DISK_SECTORS, BLQ_OP_LEER, lba, n, diag);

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

static void read_template(void)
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

static void put16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *p, uint32_t v)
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

static void fat_both(uint32_t c, uint32_t v)
{
    uint64_t off = (uint64_t)c * 2u;

    put16(disk.d + (FAT1 + off / BLQ_SECTOR) * BLQ_SECTOR + off % BLQ_SECTOR, v);
    put16(disk.d + (FAT2 + off / BLQ_SECTOR) * BLQ_SECTOR + off % BLQ_SECTOR, v);
}

/* A short entry: 11 name bytes, attributes, first cluster and size; write date 0x5A91, time 0x6000. */
static void put_entry(uint8_t *d, const char *name11, uint32_t attr, uint32_t first, uint32_t size)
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

/* The tree of the header, on a fresh copy of the template. */
static void build_tree(void)
{
    uint32_t e;

    if (disk.d == NULL)
        disk.d = ASIGNADO((uint8_t *)malloc((size_t)DISK_SECTORS * BLQ_SECTOR));
    memcpy(disk.d, template_bytes, (size_t)DISK_SECTORS * BLQ_SECTOR);
    disk.writes = 0;
    disk.fail_n = 0;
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
static void forget_copies(void)
{
    uint32_t i;

    for (i = 0; i < FAT16_CACHE_SECTORS; i++)
        fat.cache[i].lba = fat.cache[i].used = 0;
    fat.last_data.lba = 0;
}

static void mount_disk(void)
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

static void prepare(void)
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
static uint32_t uses_total(void)
{
    uint32_t k, n = 0;

    for (k = 0; k < FAT16_IDS_MAX; k++)
        n += fat.ent[k].uses;
    return n;
}

/* Uses of the identity of the file that the hold or open of path reaches, through a hold of P2. */
static uint32_t identity_of(const char *path)
{
    uint32_t ret = 0;
    uint64_t file = 0, size = 0;

    CHECK_EQ(files_retener(&fs, P2, path, (uint32_t)strlen(path), R, &ret, &file, &size), OS_OK);
    files_fin_proceso(&fs, P2);
    return (uint32_t)file;
}

static uint32_t uses_of(uint32_t id)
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

static enum os_status open_p(os_procid_t p, uint32_t h, const char *path, uint32_t disp, uint32_t mode, uint64_t cb)
{
    os_objid_t obj;
    uint32_t rights, action;

    return files_abrir(&fs, p, hd(h), path, (uint32_t)strlen(path), disp, mode, cb, &obj, &rights, &action);
}

static enum os_status open_h(uint32_t h, const char *path, uint32_t disp, uint32_t mode)
{
    return open_p(P1, h, path, disp, mode, 0);
}

static enum os_status exists(const char *path, uint32_t *dir)
{
    return files_existe(&fs, path, (uint32_t)strlen(path), dir);
}

static enum os_status hold(os_procid_t p, const char *path, uint32_t mode)
{
    uint32_t ret = 0;
    uint64_t file = 0, size = 0;

    return files_retener(&fs, p, path, (uint32_t)strlen(path), mode, &ret, &file, &size);
}

static enum os_status write_all(uint32_t h, const char *text)
{
    uint64_t n = 0;
    uint32_t len = (uint32_t)strlen(text);
    enum os_status st = files_escribir(&fs, os_procid_index(P1), 0, hd(h), (const uint8_t *)text, len, len, 0, &n);

    CHECK_EQ(n, st == OS_OK ? len : n);
    return st;
}

static uint64_t read_all(uint32_t h, uint8_t *buf, uint32_t cap)
{
    uint64_t n = 0;
    int64_t pos = 0;

    CHECK_EQ(files_mover(&fs, os_procid_index(P1), hd(h), 0, 0, &pos), OS_OK);
    CHECK_EQ(files_leer(&fs, os_procid_index(P1), hd(h), buf, cap, &n), OS_OK);
    return n;
}

/* The entries of the directory path, one per call of files_list, as «name:attr» separated by spaces. */
static enum os_status list_all(const struct files_fs *f, const char *path, char *out, size_t cap)
{
    struct files_entry e;
    uint32_t cursor = 0, end = 0, guard = 0;
    size_t len = 0;
    enum os_status st;

    out[0] = 0;
    for (;;) {
        st = files_list(f, path, (uint32_t)strlen(path), &cursor, &e, &end);
        if (st != OS_OK || end || ++guard > 1000)
            return st;
        len += (size_t)snprintf(out + len, cap - len, "%s%.*s:%02x", len ? " " : "", (int)e.name_len, e.name,
                                (unsigned)e.attr);
        if (len >= cap)
            return OS_INTERNAL;
    }
}

/* ---- the walk (D-344, 3) */

static void walk(void)
{
    uint32_t d = 9;
    uint8_t buf[64];

    prepare();
    CHECK_EQ(exists("/disk", &d), OS_OK);
    CHECK_EQ(d, 1);
    CHECK_EQ(exists("/disk/SUB", &d), OS_OK);
    CHECK_EQ(d, 1);
    CHECK_EQ(exists("/disk/sub/a.txt", &d), OS_OK);   /* the case of FAT names (D-282) */
    CHECK_EQ(d, 0);
    CHECK_EQ(exists("/disk/SUB/INNER", &d), OS_OK);
    CHECK_EQ(d, 1);
    /* «.» and «..» are resolved by the facade before (D-344, 2): here they are
     * names, which the 8.3 check of the FAT PFS refuses. */
    CHECK_EQ(exists("/disk/SUB/INNER/..", &d), OS_INVALID_NAME);
    CHECK_EQ(exists("/disk/SUB/./A.TXT", &d), OS_INVALID_NAME);
    CHECK_EQ(exists("/disk/SUB/NADA.TXT", &d), OS_NOT_FOUND);
    CHECK_EQ(exists("/disk/NADA/A.TXT", &d), OS_PATH_NOT_FOUND);
    CHECK_EQ(exists("/disk/SUB/A.TXT/X", &d), OS_PATH_NOT_FOUND);   /* a file is no directory */
    CHECK_EQ(exists("/disk/SUB/NADA/X", &d), OS_PATH_NOT_FOUND);
    CHECK_EQ(exists("/disk/SUB//A.TXT", &d), OS_INVALID_ARGUMENT);
    CHECK_EQ(exists("/disk/SUB/", &d), OS_INVALID_ARGUMENT);
    CHECK_EQ(exists("/disk/SUB/NOMBRELARGO.TXT", &d), OS_NAME_RANGE);
    CHECK_EQ(exists("/disk/NOMBRELARGO/A.TXT", &d), OS_NAME_RANGE);
    CHECK_EQ(exists("/disk/SU*B/A.TXT", &d), OS_INVALID_NAME);
    /* A directory is not opened nor held (D-334, 5). */
    CHECK_EQ(open_h(1, "/disk/SUB", OPEN, R), OS_ACCESS_DENIED);
    CHECK_EQ(open_h(1, "/disk/SUB/INNER", OPEN | CREATE, RW), OS_ACCESS_DENIED);
    CHECK_EQ(open_h(1, "/disk", OPEN, R), OS_INVALID_ARGUMENT);
    CHECK_EQ(hold(P1, "/disk/SUB", R), OS_ACCESS_DENIED);
    /* A file of a subdirectory is read. */
    CHECK_EQ(open_h(1, "/disk/SUB/A.TXT", OPEN, R), OS_OK);
    CHECK_EQ(read_all(1, buf, sizeof buf), 5);
    CHECK(memcmp(buf, "hola\n", 5) == 0);
    files_cerrar(&fs, P1, hd(1));
    CHECK_EQ(uses_total(), 0);
    CHECK_EQ(disk.writes, 0);
}

/* ---- files created and written in subdirectories (D-339, 1) */

static void create_in_subdirectory(void)
{
    uint8_t buf[64];
    uint32_t d = 9;

    prepare();
    CHECK_EQ(open_h(1, "/disk/SUB/NUEVO.TXT", CREATE, RW), OS_OK);
    CHECK_EQ(write_all(1, "en SUB"), OS_OK);
    CHECK_EQ(open_h(2, "/disk/SUB/INNER/HONDO.TXT", CREATE, RW), OS_OK);
    CHECK_EQ(write_all(2, "en INNER"), OS_OK);
    files_cerrar(&fs, P1, hd(1));
    files_cerrar(&fs, P1, hd(2));
    CHECK_EQ(uses_total(), 0);
    /* The entry is the first free one, 4, in upper case; 5 is the end. */
    CHECK(memcmp(sub_entry(4), "NUEVO   TXT", 11) == 0);
    CHECK_EQ(sub_entry(5)[0], 0);
    CHECK(memcmp(cluster(20) + 64, "HONDO   TXT", 11) == 0);
    CONSISTENT();
    /* Read again from a fresh mount, as after a reboot. */
    mount_disk();
    CHECK_EQ(exists("/disk/SUB/NUEVO.TXT", &d), OS_OK);
    CHECK_EQ(open_h(1, "/disk/SUB/INNER/HONDO.TXT", OPEN, R), OS_OK);
    CHECK_EQ(read_all(1, buf, sizeof buf), 8);
    CHECK(memcmp(buf, "en INNER", 8) == 0);
    files_cerrar(&fs, P1, hd(1));
    /* A replace inside a subdirectory. */
    CHECK_EQ(open_h(1, "/disk/SUB/NUEVO.TXT", REPLACE, RW), OS_OK);
    CHECK_EQ(write_all(1, "otra vez"), OS_OK);
    CHECK_EQ(read_all(1, buf, sizeof buf), 8);
    files_cerrar(&fs, P1, hd(1));
    CHECK_EQ(uses_total(), 0);
    CONSISTENT();
}

/*
 * The end mark across the clusters of a subdirectory (BUG-021; D-339, 7):
 * entries 4 to 63 of SUB are taken, so a new file takes entry 64, the first
 * of cluster 18, and the end mark goes to entry 65. A residual entry after
 * the end stays free. With entries up to 62 taken, the file takes 63, the
 * last of cluster 17, and the end mark goes to 64, in the next cluster.
 */
static void end_mark_across_clusters(void)
{
    char name[12];
    uint32_t e;

    prepare();
    for (e = 4; e < 64; e++) {
        snprintf(name, sizeof name, "F%-7uTXT", e);
        put_entry(sub_entry(e), name, 0x20, 0, 0);
    }
    put_entry(sub_entry(65), "RESIDUO TXT", 0x20, 0, 0);   /* past the end: free */
    sub_entry(64)[0] = 0;
    CHECK_EQ(open_h(1, "/disk/SUB/X64.TXT", CREATE, RW), OS_OK);
    files_cerrar(&fs, P1, hd(1));
    CHECK(memcmp(sub_entry(64), "X64     TXT", 11) == 0);
    CHECK_EQ(sub_entry(65)[0], 0);
    CONSISTENT();

    prepare();
    for (e = 4; e < 63; e++) {
        snprintf(name, sizeof name, "F%-7uTXT", e);
        put_entry(sub_entry(e), name, 0x20, 0, 0);
    }
    put_entry(sub_entry(64), "RESIDUO TXT", 0x20, 0, 0);
    sub_entry(63)[0] = 0;
    CHECK_EQ(open_h(1, "/disk/SUB/X63.TXT", CREATE, RW), OS_OK);
    files_cerrar(&fs, P1, hd(1));
    CHECK(memcmp(sub_entry(63), "X63     TXT", 11) == 0);
    CHECK_EQ(sub_entry(64)[0], 0);
    CONSISTENT();

    /* The end mark fails: nothing changes, the open fails, and no use is left. */
    prepare();
    for (e = 4; e < 64; e++) {
        snprintf(name, sizeof name, "F%-7uTXT", e);
        put_entry(sub_entry(e), name, 0x20, 0, 0);
    }
    put_entry(sub_entry(65), "RESIDUO TXT", 0x20, 0, 0);
    disk.fail_n = 1;
    CHECK_EQ(open_h(1, "/disk/SUB/X64.TXT", CREATE, RW), OS_IO_ERROR);
    CHECK_EQ(sub_entry(64)[0], 0);
    CHECK(memcmp(sub_entry(65), "RESIDUO TXT", 11) == 0);
    CHECK_EQ(uses_total(), 0);
}

/* A full subdirectory is not extended (D-339, 5): DIRECTORY_FULL, nothing written. */
static void full_subdirectory(void)
{
    char name[12];
    uint32_t e;

    prepare();
    for (e = 4; e < 2u * ENTRIES_PER_CLUSTER; e++) {
        snprintf(name, sizeof name, "F%-7uTXT", e);
        put_entry(sub_entry(e), name, 0x20, 0, 0);
    }
    disk.writes = 0;
    CHECK_EQ(open_h(1, "/disk/SUB/OTRO.TXT", CREATE, RW), OS_DIRECTORY_FULL);
    CHECK_EQ(disk.writes, 0);
    CHECK_EQ(uses_total(), 0);
    /* A free entry (0xE5) in the middle is taken. */
    sub_entry(70)[0] = 0xE5;
    forget_copies();
    CHECK_EQ(open_h(1, "/disk/SUB/OTRO.TXT", CREATE, RW), OS_OK);
    files_cerrar(&fs, P1, hd(1));
    CHECK(memcmp(sub_entry(70), "OTRO    TXT", 11) == 0);
    CONSISTENT();
}

/* ---- identities (D-344, 8) */

static void identities_shared(void)
{
    uint32_t id;

    prepare();
    id = identity_of("/disk/SUB/A.TXT");
    CHECK_EQ(id >> 16, 17);   /* the first cluster of SUB, and entry 2 */
    CHECK_EQ(id & 0xFFFFu, 2);
    CHECK_EQ(identity_of("/disk/sub/A.txt"), id);   /* another spelling, the same entry */
    CHECK_EQ(uses_total(), 0);
    /* Two opens and a hold: three users of one identity. */
    CHECK_EQ(open_h(1, "/disk/SUB/A.TXT", OPEN, R | DW), OS_OK);
    CHECK_EQ(open_h(2, "/disk/sub/a.txt", OPEN, R), OS_OK);
    CHECK_EQ(hold(P1, "/disk/Sub/A.Txt", R), OS_OK);
    CHECK_EQ(uses_of(id), 3);
    /* The sharing follows the identity, whatever the spelling of the path. */
    CHECK_EQ(open_h(3, "/disk/SUB/A.TXT", OPEN, RW), OS_BUSY);
    CHECK_EQ(hold(P2, "/disk/sub/a.txt", W), OS_BUSY);
    CHECK_EQ(uses_of(id), 3);
    /* A second reference to an open object adds no use; the last reference releases it. */
    {
        os_objid_t obj;
        uint32_t rights, action;

        CHECK_EQ(files_abrir(&fs, P1, hd(4), "/disk/SUB/A.TXT", 15, OPEN, R, 0, &obj, &rights, &action), OS_OK);
        CHECK_EQ(uses_of(id), 4);
        CHECK_EQ(files_agregar(&fs, P2, hd(1), obj, rights), OS_OK);
        CHECK_EQ(uses_of(id), 4);
        files_cerrar(&fs, P1, hd(4));
        CHECK_EQ(uses_of(id), 4);
        files_cerrar(&fs, P2, hd(1));
        CHECK_EQ(uses_of(id), 3);
    }
    files_cerrar(&fs, P1, hd(1));
    CHECK_EQ(uses_of(id), 2);
    files_cerrar_proceso(&fs, P1);   /* the opens; the hold stays */
    CHECK_EQ(uses_of(id), 1);
    files_fin_proceso(&fs, P1);
    CHECK_EQ(uses_total(), 0);
}

/* Every failure of an open or a hold returns the uses it took. */
static void failure_paths_release(void)
{
    uint32_t k;

    prepare();
    CHECK_EQ(open_h(1, "/disk/SUB/A.TXT", OPEN, R | DW), OS_OK);
    CHECK_EQ(uses_total(), 1);
    CHECK_EQ(open_h(2, "/disk/SUB/A.TXT", CREATE, RW), OS_ALREADY_EXISTS);
    CHECK_EQ(open_h(2, "/disk/SUB/A.TXT", OPEN, RW), OS_BUSY);
    CHECK_EQ(open_h(2, "/disk/SUB/INNER", OPEN, R), OS_ACCESS_DENIED);
    CHECK_EQ(open_h(2, "/disk/SUB/NADA.TXT", OPEN, R), OS_NOT_FOUND);
    CHECK_EQ(open_h(2, "/disk/SUB/A.TXT/X", OPEN, R), OS_PATH_NOT_FOUND);
    CHECK_EQ(open_h(2, "/disk/SUB/INNER/NADA/X", CREATE, RW), OS_PATH_NOT_FOUND);
    CHECK_EQ(open_p(P1, 2, "/disk/SUB/INNER/N.TXT", CREATE, RW, 1ull << 40), OS_NO_MEMORY);
    CHECK_EQ(open_p(P1, 2, "/disk/SUB/INNER/N.TXT", CREATE, RW, 4000000000ull), OS_NO_MEMORY);
    CHECK_EQ(hold(P1, "/disk/SUB/A.TXT", RW), OS_BUSY);
    CHECK_EQ(hold(P1, "/disk/SUB/INNER", R), OS_ACCESS_DENIED);
    CHECK_EQ(hold(P1, "/disk/SUB/NADA", R), OS_NOT_FOUND);
    CHECK_EQ(hold(P1, "/disk/NADA/A.TXT", R), OS_PATH_NOT_FOUND);
    CHECK_EQ(uses_total(), 1);
    /* objref refuses the reference: a PID index out of the table. */
    {
        os_procid_t lejos = { 0x100000000ull | PIDS };

        CHECK(open_p(lejos, 2, "/disk/SUB/INNER/N.TXT", CREATE, RW, 0) != OS_OK);
        CHECK(open_p(lejos, 2, "/disk/SUB/A.TXT", OPEN, R, 0) != OS_OK);
    }
    CHECK_EQ(uses_total(), 1);
    /* A failed growth undoes the creation, and returns the use. */
    disk.writes = 0;
    disk.fail_n = 3;
    CHECK(open_p(P1, 2, "/disk/SUB/INNER/C.TXT", CREATE, RW, 100) != OS_OK);
    disk.fail_n = 0;
    CHECK_EQ(uses_total(), 1);
    /* A failed truncation of a replace returns the use. */
    CHECK_EQ(open_h(2, "/disk/SUB/R.TXT", CREATE, RW), OS_OK);
    CHECK_EQ(write_all(2, "datos"), OS_OK);
    files_cerrar(&fs, P1, hd(2));
    disk.writes = 0;
    disk.fail_n = 1;
    CHECK(open_h(2, "/disk/SUB/R.TXT", REPLACE, RW) != OS_OK);
    disk.fail_n = 0;
    CHECK_EQ(uses_total(), 1);
    /* No free open object: A.TXT holds one, P2 takes the others. */
    for (k = 0; k < FILES_MAX_ABIERTOS - 1u; k++)
        CHECK_EQ(open_p(P2, k, "/disk/H9A.TXT", OPEN, R, 0), OS_OK);
    CHECK_EQ(uses_total(), FILES_MAX_ABIERTOS);
    CHECK_EQ(open_p(P1, 5, "/disk/SUB/A.TXT", OPEN, R, 0), OS_QUOTA_EXCEEDED);
    CHECK_EQ(open_p(P1, 5, "/disk/SUB/INNER/Q.TXT", CREATE, RW, 0), OS_QUOTA_EXCEEDED);
    CHECK_EQ(uses_total(), FILES_MAX_ABIERTOS);
    files_cerrar_proceso(&fs, P2);
    files_cerrar_proceso(&fs, P1);
    CHECK_EQ(uses_total(), 0);
    /* No free hold. */
    for (k = 0; k < FILES_MAX_RETENCIONES; k++)
        CHECK_EQ(hold(P2, "/disk/H9A.TXT", R), OS_OK);
    CHECK_EQ(hold(P1, "/disk/SUB/A.TXT", R), OS_QUOTA_EXCEEDED);
    files_fin_proceso(&fs, P2);
    CHECK_EQ(uses_total(), 0);
    CONSISTENT();
}

/* The table of identities of the PFS full: QUOTA_EXCEEDED, nothing written, nothing taken. */
static void identity_table_full(void)
{
    uint32_t k, id = 0, attr = 0;

    prepare();
    for (k = 0; k < FAT16_IDS_MAX; k++) {
        fat.ent[k].uses = 1;
        fat.ent[k].id = 0xFFF00000u + k;   /* identities that no directory gives */
    }
    disk.writes = 0;
    CHECK_EQ(pfs.buscar(pfs.ctx, FILES_ROOT, "H9A.TXT", 7, &id, &attr), OS_QUOTA_EXCEEDED);
    CHECK_EQ(pfs.crear(pfs.ctx, FILES_ROOT, "Z.TXT", 5, &id), OS_QUOTA_EXCEEDED);
    CHECK_EQ(disk.writes, 0);
    CHECK_EQ(exists("/disk/SUB/A.TXT", &k), OS_QUOTA_EXCEEDED);
    for (k = 0; k < FAT16_IDS_MAX; k++)
        CHECK_EQ(fat.ent[k].uses, 1);
    /* One free element: the walk of SUB/A.TXT needs two at once. */
    fat.ent[7].uses = 0;
    CHECK_EQ(exists("/disk/SUB/A.TXT", &k), OS_QUOTA_EXCEEDED);
    CHECK_EQ(fat.ent[7].uses, 0);
    CHECK_EQ(exists("/disk/SUB", &k), OS_OK);
    CHECK_EQ(fat.ent[7].uses, 0);
}

/* ---- enumeration (D-344, 4) */

static void enumeration(void)
{
    char out[4096];
    struct files_entry e;
    uint32_t c1 = 0, c2 = 0, end = 0;

    prepare();
    CHECK_EQ(list_all(&fs, "/disk/SUB", out, sizeof out), OS_OK);
    CHECK(strcmp(out, ".:10 ..:10 A.TXT:20 INNER:10") == 0);
    CHECK_EQ(list_all(&fs, "/disk/SUB/INNER", out, sizeof out), OS_OK);
    CHECK(strcmp(out, ".:10 ..:10") == 0);
    CHECK_EQ(list_all(&fs, "/disk", out, sizeof out), OS_OK);
    CHECK(strstr(out, "EA DATA. SF:27") != NULL);   /* observed: H10 R1, FIND.TXT */
    CHECK(strstr(out, "SUB:10") != NULL);
    CHECK_EQ(list_all(&fs, "/disk/SUB/A.TXT", out, sizeof out), OS_PATH_NOT_FOUND);
    CHECK_EQ(list_all(&fs, "/disk/NADA", out, sizeof out), OS_PATH_NOT_FOUND);
    CHECK_EQ(list_all(&fs, "/disk/NADA/X", out, sizeof out), OS_PATH_NOT_FOUND);
    /* The fields of an entry. */
    c1 = 2;
    CHECK_EQ(files_list(&fs, "/disk/SUB", 9, &c1, &e, &end), OS_OK);
    CHECK_EQ(end, 0);
    CHECK_EQ(c1, 3);
    CHECK_EQ(e.size, 5);
    CHECK_EQ(e.allocated, CLUSTER_BYTES);
    CHECK_EQ(e.date, 0x5A91u);
    CHECK_EQ(e.time, 0x6000u);
    CHECK_EQ(files_list(&fs, "/disk/SUB", 9, &c1, &e, &end), OS_OK);
    CHECK_EQ(e.size, 0);
    CHECK_EQ(e.allocated, 0);
    /* Two searches at once: each cursor is the whole state. */
    c1 = c2 = 0;
    CHECK_EQ(files_list(&fs, "/disk/SUB", 9, &c1, &e, &end), OS_OK);
    CHECK_EQ(files_list(&fs, "/disk/SUB/INNER", 15, &c2, &e, &end), OS_OK);
    CHECK_EQ(files_list(&fs, "/disk/SUB", 9, &c1, &e, &end), OS_OK);
    CHECK(e.name_len == 2 && memcmp(e.name, "..", 2) == 0);
    CHECK_EQ(files_list(&fs, "/disk/SUB/INNER", 15, &c2, &e, &end), OS_OK);
    CHECK(e.name_len == 2 && memcmp(e.name, "..", 2) == 0);
    CHECK_EQ(files_list(&fs, "/disk/SUB/INNER", 15, &c2, &e, &end), OS_OK);
    CHECK_EQ(end, 1);
    CHECK_EQ(uses_total(), 0);
    /* A cursor past the directory, or past the clusters of SUB. */
    c1 = 500;
    CHECK_EQ(files_list(&fs, "/disk/SUB", 9, &c1, &e, &end), OS_OK);
    CHECK_EQ(end, 1);
    c1 = 70000;
    CHECK_EQ(files_list(&fs, "/disk/SUB", 9, &c1, &e, &end), OS_OK);
    CHECK_EQ(end, 1);
    CHECK_EQ(uses_total(), 0);
    CHECK_EQ(disk.writes, 0);
}

/*
 * A directory modified during a search (documented result): an entry created
 * after the cursor is seen; an entry created before it, or one removed before
 * it, is not seen and does not move the search; an entry removed after the
 * cursor is not seen.
 */
static void modified_during_search(void)
{
    struct files_entry e;
    uint32_t c = 0, end = 0, n = 0;

    prepare();
    CHECK_EQ(files_list(&fs, "/disk/SUB", 9, &c, &e, &end), OS_OK);   /* «.» */
    CHECK_EQ(files_list(&fs, "/disk/SUB", 9, &c, &e, &end), OS_OK);   /* «..» */
    CHECK_EQ(open_h(1, "/disk/SUB/NUEVO.TXT", CREATE, RW), OS_OK);    /* entry 4, after the cursor */
    files_cerrar(&fs, P1, hd(1));
    sub_entry(3)[0] = 0xE5;                                           /* INNER removed, after the cursor */
    forget_copies();
    while (files_list(&fs, "/disk/SUB", 9, &c, &e, &end) == OS_OK && !end) {
        n++;
        CHECK(e.name_len != 5 || memcmp(e.name, "INNER", 5) != 0);
    }
    CHECK_EQ(n, 2);   /* A.TXT and NUEVO.TXT */
}

/* ---- ram and bootfs */

static void enumeration_ram(void)
{
    static struct files_ram r;
    static struct files_fs f2;
    static uint8_t blocks[FILES_BLOQUES(65536u) * FILES_BLOQUE];
    static uint32_t next[FILES_BLOQUES(65536u)];
    struct files_pfs rp;
    char out[512];
    uint32_t v = 0;
    os_objid_t obj;
    uint32_t rights, action;

    files_init(&f2, current, reservations, PIDS, SLOTS);
    files_ram_init(&r, 65536u, blocks, next);
    files_ram_pfs(&r, &rp);
    CHECK_EQ(files_montar(&f2, "ram", 3, &rp, &v), OS_OK);
    CHECK_EQ(list_all(&f2, "/ram", out, sizeof out), OS_OK);
    CHECK(strcmp(out, "") == 0);
    CHECK_EQ(files_abrir(&f2, P1, hd(1), "/ram/Uno.Txt", 12, CREATE, RW, 0, &obj, &rights, &action), OS_OK);
    CHECK_EQ(files_abrir(&f2, P1, hd(2), "/ram/DOS", 8, CREATE, RW, 0, &obj, &rights, &action), OS_OK);
    CHECK_EQ(list_all(&f2, "/ram", out, sizeof out), OS_OK);
    CHECK(strcmp(out, "Uno.Txt:20 DOS:20") == 0);   /* the name as written (D-282) */
    CHECK_EQ(list_all(&f2, "/ram/DOS", out, sizeof out), OS_PATH_NOT_FOUND);
    files_cerrar_proceso(&f2, P1);
}

int main(void)
{
    read_template();
    PRUEBA(walk);
    PRUEBA(create_in_subdirectory);
    PRUEBA(end_mark_across_clusters);
    PRUEBA(full_subdirectory);
    PRUEBA(identities_shared);
    PRUEBA(failure_paths_release);
    PRUEBA(identity_table_full);
    PRUEBA(enumeration);
    PRUEBA(modified_during_search);
    PRUEBA(enumeration_ram);
    free(template_bytes);
    free(disk.d);
    return PRUEBA_FIN();
}
