/*
 * The writes of the FAT16 PFS do not change (Spec SC, section 7, «Same
 * bytes»; D-351). Long pseudorandom sequences of creations, growths, writes,
 * reads, truncations, removals and counts of the free space, over the H9
 * template with a subdirectory, through the interface of pfs.h only. Each
 * scenario gives three SHA-256:
 *   writes   the sector, the outcome and the 512 bytes of every write, in order;
 *   image    every sector of the disk that differs from the template;
 *   answers  the status and the results of every request, the data read and
 *            the free space among them.
 * The expected values are those of lib/files/fat16.c of commit e546614, the
 * last one before the free count, the hint and the cache. That version keeps
 * nothing between requests, so its answers are the reference. To repeat it:
 * put fat16.c and fat16.h of that commit in a directory and run
 *   make -C test/files same_writes FAT16_DIR=<directory>
 * A change of any value is a change of the bytes, of their order or of an
 * answer, and is not to be corrected here without a decision.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bloques.h"
#include "fat16.h"
#include "h9bsha.h"
#include "particion.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

#ifndef PLANTILLA
#define PLANTILLA "test/fixtures/h9/plantilla"
#endif

#define DISK 257040u
#define FAT1 64u
#define FAT2 315u
#define ROOT 566u
#define DATA 598u
#define CLUSTERS 64110u
#define CLUSTER_BYTES 2048u
#define NAMES 24u
#define SIZE_MAX_FILE 40000u

static uint8_t *template_disk, *disk;
static h9b_sha256 writes_sha, answers_sha;
static unsigned writes, fail_every;

static void disk_info(void *ctx, struct blq_info *info)
{
    (void)ctx;
    info->sectores = DISK;
    info->bytes = BLQ_SECTOR;
}

static enum blq_resultado disk_read(void *ctx, uint64_t lba, uint32_t n, uint8_t *buf, struct blq_diagnostico *diag)
{
    enum blq_resultado r = blq_rango(DISK, BLQ_OP_LEER, lba, n, diag);

    (void)ctx;
    if (r == BLQ_OK)
        memcpy(buf, disk + lba * BLQ_SECTOR, (size_t)n * BLQ_SECTOR);
    return r;
}

/* Every fail_every-th write fails, writing nothing (0: none). */
static enum blq_resultado disk_write(void *ctx, uint64_t lba, uint32_t n, const uint8_t *buf,
                                     struct blq_diagnostico *diag)
{
    enum blq_resultado r = blq_rango(DISK, BLQ_OP_ESCRIBIR, lba, n, diag);
    uint32_t record[3];

    (void)ctx;
    writes++;
    if (r == BLQ_OK && fail_every != 0 && writes % fail_every == 0) {
        blq_diagnosticar(diag, BLQ_ERROR_DISPOSITIVO, BLQ_OP_ESCRIBIR, lba, n, BLQ_FASE_DISPOSITIVO, 0x51, 0x10, 1);
        r = BLQ_ERROR_DISPOSITIVO;
    }
    record[0] = (uint32_t)lba;
    record[1] = n;
    record[2] = (uint32_t)r;
    h9b_sha256_agregar(&writes_sha, record, sizeof record);
    h9b_sha256_agregar(&writes_sha, buf, n * BLQ_SECTOR);
    if (r == BLQ_OK)
        memcpy(disk + lba * BLQ_SECTOR, buf, (size_t)n * BLQ_SECTOR);
    return r;
}

static enum blq_resultado disk_flush(void *ctx, struct blq_diagnostico *diag)
{
    (void)ctx;
    (void)diag;
    return BLQ_OK;
}

static const struct blq_dispositivo device = { 0, disk_info, disk_read, disk_write, disk_flush };

static void load_template(void)
{
    char path[1024], line[256];
    unsigned long long a, n;
    FILE *index, *bin;

    template_disk = ASIGNADO((uint8_t *)calloc(DISK, BLQ_SECTOR));
    disk = ASIGNADO((uint8_t *)malloc((size_t)DISK * BLQ_SECTOR));
    snprintf(path, sizeof path, "%s/indice.txt", PLANTILLA);
    index = fopen(path, "r");
    snprintf(path, sizeof path, "%s/sectores.bin", PLANTILLA);
    bin = fopen(path, "rb");
    if (index == NULL || bin == NULL) {
        fprintf(stderr, "no se pudo abrir la plantilla en %s\n", PLANTILLA);
        exit(2);
    }
    while (fgets(line, sizeof line, index) != NULL) {
        if (line[0] == '#' || line[0] == 's' || sscanf(line, "%llu %llu", &a, &n) != 2)
            continue;
        if (a + n > DISK || fread(template_disk + a * BLQ_SECTOR, BLQ_SECTOR, n, bin) != n) {
            fprintf(stderr, "plantilla inválida\n");
            exit(2);
        }
    }
    fclose(index);
    fclose(bin);
}

/* --- The volume --------------------------------------------------------------------- */

static void put16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void fat_both(uint32_t c, uint32_t v)
{
    put16(disk + FAT1 * BLQ_SECTOR + c * 2u, v);
    put16(disk + FAT2 * BLQ_SECTOR + c * 2u, v);
}

static void put_dir(uint8_t *d, const char *name11, uint32_t first)
{
    memset(d, 0, 32);
    memcpy(d, name11, 11);
    d[11] = 0x10;
    put16(d + 26, first);
}

static struct blq_particion part;
static struct blq_mbr_entrada mbr;
static struct blq_diagnostico diag;
static struct files_fat16 fat;
static struct files_pfs pfs;
static uint32_t sub;

/* The template with the subdirectory SUB in clusters 17 and 300, mounted; its clusters
 * 18 to first_free - 1 and from first_free + free_run on are bad, and one of every
 * hole (0: none) of those left free too. */
static void start(uint32_t first_free, uint32_t free_run, uint32_t hole)
{
    uint8_t *root = disk + (uint64_t)ROOT * BLQ_SECTOR, *d;
    uint32_t c, attr;

    memcpy(disk, template_disk, (size_t)DISK * BLQ_SECTOR);
    for (c = 18; c <= CLUSTERS + 1u; c++) {
        if (c < first_free || c - first_free >= free_run || (hole != 0 && c % hole == 0))
            fat_both(c, 0xFFF7);
    }
    fat_both(17, 300);
    fat_both(300, 0xFFFF);
    for (d = root; d[0] != 0; d += 32)
        ;
    put_dir(d, "SUB        ", 17);
    d = disk + (DATA + (17u - 2u) * 4u) * BLQ_SECTOR;
    memset(d, 0, CLUSTER_BYTES);
    put_dir(d, ".          ", 17);
    put_dir(d + 32, "..         ", 0);
    memset(disk + (DATA + (300u - 2u) * 4u) * BLQ_SECTOR, 0, CLUSTER_BYTES);
    CHECK_EQ(blq_particion_abrir(&part, &device, &mbr, &diag), BLQ_MBR_OK);
    CHECK_EQ(files_fat16_montar(&fat, &part.vista, &diag), FAT16_OK);
    files_fat16_pfs(&fat, FAT16_MODO_ESCRITURA, &pfs);
    CHECK_EQ(pfs.buscar(pfs.ctx, FILES_ROOT, "SUB", 3, &sub, &attr), OS_OK);
}

/* --- The sequence ------------------------------------------------------------------- */

static uint32_t seed;

static uint32_t next_random(uint32_t limit)
{
    seed = seed * 1103515245u + 12345u;
    return (seed >> 16 & 0x7FFFu) % limit;
}

static void answer(uint64_t v)
{
    uint8_t b[8];
    uint32_t i;

    for (i = 0; i < 8; i++)
        b[i] = (uint8_t)(v >> (8 * i));
    h9b_sha256_agregar(&answers_sha, b, sizeof b);
}

static unsigned succeeded, refused;

static enum os_status told(enum os_status st)
{
    answer((uint64_t)st);
    if (st == OS_OK)
        succeeded++;
    else
        refused++;
    return st;
}

static uint8_t data[SIZE_MAX_FILE];

/* One request, or a growth with its write, on a file of the root or of SUB. */
static void step(void)
{
    uint32_t dir = next_random(3) == 0 ? sub : FILES_ROOT, id = 0, attr, n, i, op = next_random(16), cursor = 0, end = 0;
    uint64_t size, bytes = 0, pos;
    struct files_entry e;
    char name[16];
    enum os_status st;

    snprintf(name, sizeof name, "N%u.DAT", next_random(NAMES));
    if (op == 0) {
        st = told(pfs.libre(pfs.ctx, &bytes));
        answer(st == OS_OK ? bytes : 0);
        return;
    }
    if (op == 1) {
        while (told(pfs.list(pfs.ctx, dir, &cursor, &e, &end)) == OS_OK && !end) {
            answer(e.size);
            h9b_sha256_agregar(&answers_sha, e.name, e.name_len);
        }
        return;
    }
    st = told(pfs.buscar(pfs.ctx, dir, name, (uint32_t)strlen(name), &id, &attr));
    if (st == OS_NOT_FOUND)
        st = told(pfs.crear(pfs.ctx, dir, name, (uint32_t)strlen(name), 0, &id));
    if (st != OS_OK)
        return;
    size = pfs.tam(pfs.ctx, id);
    answer(size);
    if (op == 2) {
        told(pfs.quitar(pfs.ctx, id));
    } else if (op <= 4) {
        told(pfs.truncar(pfs.ctx, id));
    } else if (op <= 7) {
        if (told(pfs.leer(pfs.ctx, id, 0, data, (uint32_t)size)) == OS_OK)
            h9b_sha256_agregar(&answers_sha, data, (uint32_t)size);
    } else {
        n = op == 15 ? 1 + next_random(16000) : 1 + next_random(1500);
        pos = op <= 9 && size != 0 ? next_random((uint32_t)size) : size;
        if (pos + n > SIZE_MAX_FILE)
            pos = 0;
        for (i = 0; i < n; i++)
            data[i] = (uint8_t)(seed + i);
        st = pos + n > size ? told(pfs.crecer(pfs.ctx, id, pos + n)) : OS_OK;
        if (st == OS_OK)
            told(pfs.escribir(pfs.ctx, id, pos, data, n));
    }
    pfs.release(pfs.ctx, id);
}

static void digest(h9b_sha256 *s, const char *what, const char *expected)
{
    unsigned char d[32];
    char text[65];
    uint32_t i;

    h9b_sha256_fin(s, d);
    for (i = 0; i < 32; i++)
        snprintf(text + 2 * i, 3, "%02x", d[i]);
    printf("  %-8s %s\n", what, text);
    CHECK(strcmp(text, expected) == 0);
}

static void sequence(const char *name, uint32_t steps, unsigned failures, const char *const expected[3])
{
    h9b_sha256 image;
    uint32_t i;

    seed = 20261227u;
    writes = succeeded = refused = 0;
    fail_every = failures;
    h9b_sha256_ini(&writes_sha);
    h9b_sha256_ini(&answers_sha);
    h9b_sha256_ini(&image);
    for (i = 0; i < steps; i++)
        step();
    for (i = 0; i < DISK; i++) {
        if (memcmp(disk + (size_t)i * BLQ_SECTOR, template_disk + (size_t)i * BLQ_SECTOR, BLQ_SECTOR) != 0) {
            h9b_sha256_agregar(&image, &i, sizeof i);
            h9b_sha256_agregar(&image, disk + (size_t)i * BLQ_SECTOR, BLQ_SECTOR);
        }
    }
    printf("  %s: %u escrituras, %u respuestas OK, %u de otro estado\n", name, writes, succeeded, refused);
    digest(&writes_sha, "writes", expected[0]);
    digest(&image, "image", expected[1]);
    digest(&answers_sha, "answers", expected[2]);
}

/* Free clusters from the start of the volume. */
static void near(void)
{
    static const char *const expected[3] = {
        "43f4085ba808437ae134fd8a281ab48a2f140ba7728e235c41fe0afa77ef8c50",
        "746a2bf000a1c2967962ae06e82ff9f6ebc41b52ddc2805839ef87c412ad0275",
        "fe4dfa27cd394a99f389977bc9de36d1fdf2190abfda3c241503bd550a311d2d",
    };

    start(18, CLUSTERS, 0);
    sequence("near", 1500, 0, expected);
}

/* The first free cluster at 60 000 and one bad cluster of every five: fragmented chains. */
static void fragmented(void)
{
    static const char *const expected[3] = {
        "7cfc81e46b8af67f710d1f0e68eebfc6469239252d062cd56015193efe75d552",
        "c0629f8e4f8d821fe641e79ed7a71a4ca6ce32b82686a3bdcc7a7602c4c990d2",
        "e05cbed9d30e7a13cde79fa780c99cad56101c03e82ec738a9303ae19f13969a",
    };

    start(60000, CLUSTERS, 5);
    sequence("fragmented", 1500, 0, expected);
}

/* 60 free clusters, across two sectors of the FAT: the volume fills and is freed again. */
static void almost_full(void)
{
    static const char *const expected[3] = {
        "99252988fa1a81c85b07a57b572a254b4d630b80e63a49fcb5b01ed2a99d08e2",
        "b853ba646afd98b16c1931efe2821f6550aa67e5ad9ba900db47eded95b47f6d",
        "cfcdda2e53b6bb1497442ca49db9ebe58f75af5c6da2b5f18701363f89f819fc",
    };

    start(5100, 60, 0);
    sequence("almost_full", 1500, 0, expected);
}

/* One write of every 41 fails. */
static void failing_writes(void)
{
    static const char *const expected[3] = {
        "e0d7f0e228fb1de50950f011d292b085e9944acb4175ca33e3fe00a4a49d36f1",
        "5976d3d586ce032a62e6d9412f790307e0168390c2824f45761d8c5ccc4c52b8",
        "dff96a0c1a208f1bcc00e1e19602a3abd4d98a67c6cfa46884f6959ac73f143b",
    };

    start(18, 400, 3);
    sequence("failing_writes", 1500, 41, expected);
}

int main(void)
{
    load_template();
    PRUEBA(near);
    PRUEBA(fragmented);
    PRUEBA(almost_full);
    PRUEBA(failing_writes);
    free(template_disk);
    free(disk);
    return PRUEBA_FIN();
}
