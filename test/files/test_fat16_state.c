/*
 * What the FAT16 PFS keeps between requests (Spec SC, sections 4 and 7;
 * D-351): the free count and the hint, against a full reading of FAT1 made by
 * the test after every request, and the copies of the read cache, against the
 * sectors of the disk. The PFS is used through pfs.h, over the H9
 * template in RAM with a subdirectory; the test looks at the fields of struct
 * files_fat16. The bytes written are the subject of test_fat16_same_writes.c.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bloques.h"
#include "fat16.h"
#include "particion.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

#ifndef PLANTILLA
#define PLANTILLA "test/fixtures/h9/plantilla"
#endif

#define DISK 257040u
#define BOOT 63u
#define FAT1 64u
#define FAT2 315u
#define ROOT 566u
#define DATA 598u
#define CLUSTERS 64110u
#define CLUSTER_BYTES 2048u
#define NAMES 24u
#define SIZE_MAX_FILE 40000u

/* --- The disk: counts, and fails the n-th read or write -------------------------------- */

static uint8_t *template_disk, *disk;
static unsigned reads, writes, fail_read, fail_write;   /* 1 is the first; 0: none */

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
    if (r != BLQ_OK)
        return r;
    if (++reads == fail_read) {
        blq_diagnosticar(diag, BLQ_ERROR_DISPOSITIVO, BLQ_OP_LEER, lba, n, BLQ_FASE_DISPOSITIVO, 0x51, 0x10, 1);
        return BLQ_ERROR_DISPOSITIVO;
    }
    memcpy(buf, disk + lba * BLQ_SECTOR, (size_t)n * BLQ_SECTOR);
    return BLQ_OK;
}

static enum blq_resultado disk_write(void *ctx, uint64_t lba, uint32_t n, const uint8_t *buf,
                                     struct blq_diagnostico *diag)
{
    enum blq_resultado r = blq_rango(DISK, BLQ_OP_ESCRIBIR, lba, n, diag);

    (void)ctx;
    if (r != BLQ_OK)
        return r;
    if (++writes == fail_write) {
        blq_diagnosticar(diag, BLQ_ERROR_DISPOSITIVO, BLQ_OP_ESCRIBIR, lba, n, BLQ_FASE_DISPOSITIVO, 0x51, 0x10, 1);
        return BLQ_ERROR_DISPOSITIVO;
    }
    memcpy(disk + lba * BLQ_SECTOR, buf, (size_t)n * BLQ_SECTOR);
    return BLQ_OK;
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

/* --- The volume ------------------------------------------------------------------------ */

static struct blq_particion part;
static struct blq_mbr_entrada mbr;
static struct blq_diagnostico diag;
static struct files_fat16 fat;
static struct files_pfs pfs;
static uint32_t sub;

static void put16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static uint32_t fat1_entry(uint32_t c)
{
    const uint8_t *p = disk + FAT1 * BLQ_SECTOR + c * 2u;

    return (uint32_t)p[0] | (uint32_t)p[1] << 8;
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

static void mount(uint32_t mode)
{
    uint32_t attr;

    fail_read = fail_write = 0;
    CHECK_EQ(blq_particion_abrir(&part, &device, &mbr, &diag), BLQ_MBR_OK);
    CHECK_EQ(files_fat16_montar(&fat, &part.vista, &diag), FAT16_OK);
    files_fat16_pfs(&fat, mode, &pfs);
    CHECK_EQ(pfs.buscar(pfs.ctx, FILES_ROOT, "SUB", 3, &sub, &attr), OS_OK);
    reads = writes = 0;
}

/* The template with the subdirectory SUB in clusters 17 and 300, mounted; only the
 * clusters first_free to first_free + free_run - 1 are free, without the multiples
 * of hole (0: no holes). The others are bad. */
static void start(uint32_t first_free, uint32_t free_run, uint32_t hole)
{
    uint8_t *d;
    uint32_t c;

    memcpy(disk, template_disk, (size_t)DISK * BLQ_SECTOR);
    for (c = 18; c <= CLUSTERS + 1u; c++) {
        if (c < first_free || c - first_free >= free_run || (hole != 0 && c % hole == 0))
            fat_both(c, 0xFFF7);
    }
    fat_both(17, 300);
    fat_both(300, 0xFFFF);
    for (d = disk + (uint64_t)ROOT * BLQ_SECTOR; d[0] != 0; d += 32)
        ;
    put_dir(d, "SUB        ", 17);
    d = disk + (DATA + (17u - 2u) * 4u) * BLQ_SECTOR;
    memset(d, 0, CLUSTER_BYTES);
    put_dir(d, ".          ", 17);
    put_dir(d + 32, "..         ", 0);
    memset(disk + (DATA + (300u - 2u) * 4u) * BLQ_SECTOR, 0, CLUSTER_BYTES);
    mount(FAT16_MODO_ESCRITURA);
}

/* The free entries of FAT1 on the disk, and the first one in *first (CLUSTERS + 2: none). */
static uint32_t scan(uint32_t *first)
{
    uint32_t c, n = 0;

    *first = CLUSTERS + 2u;
    for (c = 2; c <= CLUSTERS + 1u; c++) {
        if (fat1_entry(c) == 0 && n++ == 0)
            *first = c;
    }
    return n;
}

/* 1 if the sector lba of the volume holds a FAT, the root or the directory SUB (clusters 17 and 300). */
static int is_metadata(uint32_t lba)
{
    uint32_t on_disk = lba + BOOT;

    return (on_disk >= FAT1 && on_disk < DATA) || (on_disk >= DATA + 60u && on_disk < DATA + 64u) ||
           (on_disk >= DATA + 1192u && on_disk < DATA + 1196u);
}

/* Every copy is that of the disk, once and in its place: metadata in cache, data in last_data. */
static void copies_agree_at(int line)
{
    uint32_t i, j;

    for (i = 0; i <= FAT16_CACHE_SECTORS; i++) {
        const struct fat16_copy *k = i < FAT16_CACHE_SECTORS ? &fat.cache[i] : &fat.last_data;
        int ok = k->lba == 0 || (memcmp(k->d, disk + (size_t)(k->lba + BOOT) * BLQ_SECTOR, BLQ_SECTOR) == 0 &&
                                 is_metadata(k->lba) == (i < FAT16_CACHE_SECTORS));

        for (j = 0; k->lba != 0 && j < i; j++)
            ok = ok && fat.cache[j].lba != k->lba;
        if (!ok)
            printf("línea %d: la copia %u del sector %u no es la del disco\n", line, i, k->lba);
        CHECK(ok);
    }
}

static int has_copy(uint32_t lba_on_disk)
{
    uint32_t i;

    for (i = 0; i < FAT16_CACHE_SECTORS; i++) {
        if (fat.cache[i].lba == lba_on_disk - BOOT)
            return 1;
    }
    return fat.last_data.lba == lba_on_disk - BOOT;
}

static uint32_t copies(void)
{
    uint32_t i, n = fat.last_data.lba != 0;

    for (i = 0; i < FAT16_CACHE_SECTORS; i++)
        n += fat.cache[i].lba != 0;
    return n;
}

/* What the PFS keeps agrees with the disk; the free space, if the PFS says that it knows it. */
static void agrees_at(int line)
{
    uint32_t first, n = scan(&first);

    copies_agree_at(line);

    if (fat.free_known && (fat.free_clusters != n || fat.hint < 2 || fat.hint > first)) {
        printf("línea %d: libres %u, en el disco %u; hint %u, primer libre %u\n", line, fat.free_clusters, n, fat.hint,
               first);
        CHECK(0);
    }
    CHECK(1);
}
#define AGREES() agrees_at(__LINE__)

/* libre gives the free bytes of the disk; then the state is known. */
static void libre_agrees(void)
{
    uint32_t first, n = scan(&first);
    uint64_t bytes = 0;

    CHECK_EQ(pfs.libre(pfs.ctx, &bytes), OS_OK);
    CHECK_EQ(bytes, (uint64_t)n * CLUSTER_BYTES);
    CHECK_EQ(fat.free_known, 1);
    AGREES();
}

static uint8_t data[SIZE_MAX_FILE];

static uint32_t open_id(const char *name)
{
    uint32_t id = 0, attr;

    if (pfs.buscar(pfs.ctx, FILES_ROOT, name, (uint32_t)strlen(name), &id, &attr) != OS_OK)
        CHECK_EQ(pfs.crear(pfs.ctx, FILES_ROOT, name, (uint32_t)strlen(name), 0, &id), OS_OK);
    return id;
}

/* --- A long sequence ------------------------------------------------------------------- */

static uint32_t seed;

static uint32_t next_random(uint32_t limit)
{
    seed = seed * 1103515245u + 12345u;
    return (seed >> 16 & 0x7FFFu) % limit;
}

/* One request on a file of the root or of SUB; the state is checked after each call. */
static void step(void)
{
    uint32_t dir = next_random(3) == 0 ? sub : FILES_ROOT, id = 0, attr, n, op = next_random(12);
    uint64_t size, bytes;
    char name[16];
    enum os_status st;

    if (op == 0) {
        (void)pfs.libre(pfs.ctx, &bytes);
        AGREES();
        return;
    }
    snprintf(name, sizeof name, "N%u.DAT", next_random(NAMES));
    st = pfs.buscar(pfs.ctx, dir, name, (uint32_t)strlen(name), &id, &attr);
    if (st == OS_NOT_FOUND)
        st = pfs.crear(pfs.ctx, dir, name, (uint32_t)strlen(name), 0, &id);
    AGREES();
    if (st != OS_OK)
        return;
    size = pfs.tam(pfs.ctx, id);
    if (op == 1) {
        (void)pfs.quitar(pfs.ctx, id);
    } else if (op <= 3) {
        (void)pfs.truncar(pfs.ctx, id);
    } else {
        if (op <= 5)
            (void)pfs.leer(pfs.ctx, id, 0, data, (uint32_t)size);
        AGREES();
        n = op == 11 ? 1 + next_random(12000) : 1 + next_random(3000);
        if (size + n <= SIZE_MAX_FILE && pfs.crecer(pfs.ctx, id, size + n) == OS_OK) {
            AGREES();
            (void)pfs.escribir(pfs.ctx, id, size, data, n);
        }
    }
    AGREES();
    pfs.release(pfs.ctx, id);
}

/* The volumes: free from the start, fragmented and far, almost full. */
static void count_and_hint(void)
{
    static const struct {
        uint32_t first_free, free_run, hole;
    } v[] = { { 18, CLUSTERS, 0 }, { 60000, CLUSTERS, 5 }, { 5100, 60, 0 } };
    uint32_t i, k, known;

    memset(data, 'd', sizeof data);
    for (i = 0; i < sizeof v / sizeof v[0]; i++) {
        start(v[i].first_free, v[i].free_run, v[i].hole);
        CHECK_EQ(fat.free_known, 0);   /* unknown after the mount: nothing was read */
        libre_agrees();
        seed = 7u + i;
        for (k = 0, known = 0; k < 400; k++) {
            step();
            known += fat.free_known;
        }
        CHECK_EQ(known, 400);   /* no failure: known after every request */
        libre_agrees();
    }
}

/* --- Failures of the device --------------------------------------------------------------- */

enum { GROWTH, TRUNCATION, REMOVAL, KINDS };

/* The request kind on L.DAT, which has clusters in two sectors of the FAT. */
static enum os_status request(uint32_t kind, uint32_t id)
{
    if (kind == GROWTH)
        return pfs.crecer(pfs.ctx, id, 30000);
    return kind == TRUNCATION ? pfs.truncar(pfs.ctx, id) : pfs.quitar(pfs.ctx, id);
}

/* 16 384 bytes in the clusters 508 to 515, with the count known or unknown. */
static uint32_t prepared(uint32_t kind, int known)
{
    uint32_t id;

    start(508, 1000, 0);
    id = open_id("L.DAT");
    CHECK_EQ(pfs.crecer(pfs.ctx, id, kind == GROWTH ? 2048 : 16384), OS_OK);
    if (!known) {
        mount(FAT16_MODO_ESCRITURA);
        id = open_id("L.DAT");
    }
    CHECK_EQ(fat.free_known, (uint32_t)known);
    reads = writes = 0;
    return id;
}

/*
 * The device fails at every write of a growth, a truncation and a removal.
 * From the first write to FAT1 on, the state is unknown; before it, FAT1 did
 * not change and the state stays. The next request that needs the count gives
 * that of the disk, and a growth of another file takes the first free cluster.
 */
static void failure_at_every_write(void)
{
    uint32_t kind, id, other, total, n, first, c, known, unknown = 0;

    for (kind = 0; kind < KINDS; kind++) {
        for (known = 0; known < 2; known++) {
            id = prepared(kind, (int)known);
            CHECK_EQ(request(kind, id), OS_OK);
            /* A release with an unknown count leaves it unknown: it reads nothing for it. */
            CHECK_EQ(fat.free_known, known || kind == GROWTH);
            AGREES();
            total = writes;
            CHECK(total > 2);
            for (n = 1; n <= total; n++) {
                uint8_t before[2u * BLQ_SECTOR];

                id = prepared(kind, (int)known);
                memcpy(before, disk + FAT1 * BLQ_SECTOR + 2u * 256u, sizeof before);
                fail_write = n;
                CHECK_EQ(request(kind, id), OS_IO_ERROR);
                fail_write = 0;
                CHECK_EQ(copies(), 0);   /* a failed write empties the cache */
                AGREES();
                if (memcmp(before, disk + FAT1 * BLQ_SECTOR + 2u * 256u, sizeof before) != 0)
                    CHECK_EQ(fat.free_known, 0);
                unknown += !fat.free_known;
                if (n % 2 == 0)
                    libre_agrees();
                scan(&first);
                other = open_id("O.DAT");
                c = pfs.crecer(pfs.ctx, other, 100) == OS_OK;
                /* CORRUPT if the copies differ there, as before (D-334, 13). */
                if (c)
                    CHECK(fat1_entry(first) == 0xFFFF);
                AGREES();
                libre_agrees();
            }
        }
    }
    CHECK(unknown > 0);
}

/* The first write of FAT1 itself fails: what the disk holds there is in doubt. */
static void failure_at_first_fat1_write(void)
{
    uint32_t id = prepared(TRUNCATION, 1);

    fail_write = 2;   /* the directory entry is the first */
    CHECK_EQ(request(TRUNCATION, id), OS_IO_ERROR);
    CHECK_EQ(fat.free_known, 0);
    fail_write = 0;
    libre_agrees();
    id = prepared(TRUNCATION, 1);
    fail_write = 1;
    CHECK_EQ(request(TRUNCATION, id), OS_IO_ERROR);
    CHECK_EQ(fat.free_known, 1);   /* FAT1 was not reached */
    fail_write = 0;
    libre_agrees();
}

/* BUG-022 with the kept count: a failure at a read of the scan is IO_ERROR, and the next need reads again. */
static void failure_at_a_read_of_the_scan(void)
{
    static const unsigned at[] = { 1, 2, 100, 250, 251 };
    uint32_t i, id;
    uint64_t bytes;

    for (i = 0; i < sizeof at / sizeof at[0]; i++) {
        start(18, CLUSTERS, 0);
        fail_read = at[i];
        bytes = 1;
        CHECK_EQ(pfs.libre(pfs.ctx, &bytes), OS_IO_ERROR);
        CHECK_EQ(bytes, 0);
        CHECK_EQ(reads, at[i]);   /* it stops there */
        CHECK_EQ(fat.free_known, 0);
        CHECK_EQ(fat.diag.operacion, BLQ_OP_LEER);
        fail_read = 0;
        reads = 0;
        libre_agrees();
        CHECK_EQ(reads, 251);
        libre_agrees();
        CHECK_EQ(reads, 251);   /* known: not read again */

        /* The same inside a growth that finds the count unknown. */
        start(18, CLUSTERS, 0);
        id = open_id("G.DAT");
        reads = writes = 0;
        fail_read = at[i];
        CHECK_EQ(pfs.crecer(pfs.ctx, id, 100), OS_IO_ERROR);
        CHECK_EQ(writes, 0);
        CHECK_EQ(fat.free_known, 0);
        CHECK_EQ(pfs.tam(pfs.ctx, id), 0);
        fail_read = 0;
        CHECK_EQ(pfs.crecer(pfs.ctx, id, 100), OS_OK);
        CHECK_EQ(fat.free_known, 1);
        AGREES();
    }
}

/* --- The edges of the volume ---------------------------------------------------------------- */

/* The last free cluster, the last of the volume; none; and one freed below the hint. */
static void full_volume(void)
{
    uint32_t a, b;

    start(CLUSTERS, 2, 0);   /* clusters 64 110 and 64 111 are free */
    a = open_id("A.DAT");
    b = open_id("B.DAT");
    CHECK_EQ(pfs.crecer(pfs.ctx, a, 1), OS_OK);
    CHECK_EQ(fat.free_clusters, 1);
    CHECK_EQ(fat.hint, CLUSTERS + 1u);
    CHECK_EQ(pfs.crecer(pfs.ctx, b, 2u * CLUSTER_BYTES), OS_NO_MEMORY);   /* two needed, one left */
    CHECK_EQ(fat.free_known, 1);   /* nothing was written */
    AGREES();
    CHECK_EQ(pfs.crecer(pfs.ctx, b, 1), OS_OK);
    CHECK_EQ(fat1_entry(CLUSTERS + 1u), 0xFFFF);
    CHECK_EQ(fat.free_clusters, 0);
    CHECK_EQ(fat.hint, CLUSTERS + 2u);
    libre_agrees();
    CHECK_EQ(pfs.crecer(pfs.ctx, b, CLUSTER_BYTES), OS_OK);   /* inside its cluster */
    CHECK_EQ(pfs.crecer(pfs.ctx, b, CLUSTER_BYTES + 1u), OS_NO_MEMORY);
    libre_agrees();
    CHECK_EQ(pfs.truncar(pfs.ctx, a), OS_OK);
    CHECK_EQ(fat.free_clusters, 1);
    CHECK_EQ(fat.hint, CLUSTERS);   /* below the hint: it goes down */
    CHECK_EQ(pfs.crecer(pfs.ctx, b, CLUSTER_BYTES + 1u), OS_OK);
    CHECK_EQ(fat1_entry(CLUSTERS + 1u), CLUSTERS);
    CHECK_EQ(fat1_entry(CLUSTERS), 0xFFFF);
    CHECK_EQ(fat.free_clusters, 0);
    libre_agrees();

    /* A volume that is full at the mount: the scan finds none. */
    mount(FAT16_MODO_ESCRITURA);
    libre_agrees();
    CHECK_EQ(fat.hint, CLUSTERS + 2u);
    CHECK_EQ(fat.free_clusters, 0);
    a = open_id("A.DAT");
    CHECK_EQ(pfs.crecer(pfs.ctx, a, 1), OS_NO_MEMORY);
}

/* A chain whose lowest cluster is not its first: the hint goes down to it. */
static void lowest_of_a_chain(void)
{
    uint32_t a, b;

    start(1000, 10, 0);
    a = open_id("A.DAT");
    b = open_id("B.DAT");
    CHECK_EQ(pfs.crecer(pfs.ctx, a, 1), OS_OK);                    /* 1000 */
    CHECK_EQ(pfs.crecer(pfs.ctx, b, 1), OS_OK);                    /* 1001 */
    CHECK_EQ(pfs.truncar(pfs.ctx, a), OS_OK);
    CHECK_EQ(pfs.crecer(pfs.ctx, b, 3u * CLUSTER_BYTES), OS_OK);   /* 1001, 1000, 1002 */
    CHECK_EQ(fat1_entry(1001), 1000);
    CHECK_EQ(fat1_entry(1000), 1002);
    CHECK_EQ(fat.hint, 1003);
    CHECK_EQ(pfs.truncar(pfs.ctx, b), OS_OK);
    CHECK_EQ(fat.hint, 1000);
    CHECK_EQ(fat.free_clusters, 10);
    AGREES();
}

/* No scan for a request that does not need it, nor in read-only mode (D-334, 12). */
static void only_when_needed(void)
{
    uint64_t bytes = 1;
    uint32_t id;

    start(18, CLUSTERS, 0);
    id = open_id("H9A.TXT");
    CHECK_EQ(pfs.tam(pfs.ctx, id), 40);
    reads = 0;
    CHECK_EQ(pfs.crecer(pfs.ctx, id, 100), OS_OK);   /* inside its cluster */
    CHECK_EQ(pfs.escribir(pfs.ctx, id, 40, data, 60), OS_OK);
    CHECK_EQ(pfs.truncar(pfs.ctx, id), OS_OK);
    CHECK_EQ(pfs.truncar(pfs.ctx, id), OS_OK);       /* no cluster to free */
    CHECK_EQ(fat.free_known, 0);
    CHECK(reads < 30);
    libre_agrees();
    CHECK_EQ(pfs.truncar(pfs.ctx, id), OS_OK);
    CHECK_EQ(fat.free_known, 1);

    mount(FAT16_MODO_LECTURA);
    CHECK_EQ(pfs.libre(pfs.ctx, &bytes), OS_OK);
    CHECK_EQ(bytes, 0);
    CHECK_EQ(reads, 0);
    CHECK_EQ(fat.free_known, 0);
}

/* --- The read cache (Spec SC, 4.3) ---------------------------------------------------------- */

/* A repeated request reads nothing; a write changes the copy, and the next read gives the new bytes. */
static void repeated_requests(void)
{
    uint8_t b[600];
    uint32_t id, attr;

    start(18, CLUSTERS, 0);
    CHECK_EQ(copies(), 1);   /* the sector of the root where the mount of the test found SUB */
    id = open_id("H9A.TXT");
    CHECK_EQ(reads, 0);
    CHECK_EQ(pfs.leer(pfs.ctx, id, 0, b, 10), OS_OK);
    CHECK_EQ(reads, 2);   /* one of data and one of FAT1 */
    CHECK_EQ(pfs.leer(pfs.ctx, id, 10, b, 30), OS_OK);
    CHECK_EQ(pfs.buscar(pfs.ctx, FILES_ROOT, "FALTA", 5, &id, &attr), OS_NOT_FOUND);
    CHECK_EQ(reads, 2);
    AGREES();

    id = open_id("H9A.TXT");
    memset(b, 'w', sizeof b);
    CHECK_EQ(pfs.escribir(pfs.ctx, id, 5, b, 3), OS_OK);
    CHECK_EQ(reads, 3);   /* only FAT2: the data sector has a copy */
    AGREES();
    memset(b, 0, sizeof b);
    CHECK_EQ(pfs.leer(pfs.ctx, id, 4, b, 5), OS_OK);
    CHECK_EQ(reads, 3);
    CHECK(b[0] != 'w' && b[1] == 'w' && b[2] == 'w' && b[3] == 'w' && b[4] != 'w');

    /* The data that a write completes stay out of the cache. */
    mount(FAT16_MODO_ESCRITURA);
    id = open_id("H9A.TXT");
    CHECK_EQ(pfs.escribir(pfs.ctx, id, 5, b, 3), OS_OK);
    CHECK_EQ(fat.last_data.lba, 0);
    AGREES();
}

/* A write that fails empties the cache: the next request reads the disk again. */
static void failed_write_empties(void)
{
    uint8_t b[10], old[10];
    uint32_t id;

    start(18, CLUSTERS, 0);
    id = open_id("H9A.TXT");
    CHECK_EQ(pfs.leer(pfs.ctx, id, 0, old, sizeof old), OS_OK);
    CHECK_EQ(copies(), 3);
    memset(b, 'x', sizeof b);
    fail_write = 1;
    CHECK_EQ(pfs.escribir(pfs.ctx, id, 0, b, sizeof b), OS_IO_ERROR);
    fail_write = 0;
    CHECK_EQ(copies(), 0);
    /* The disk may hold the new bytes although the device failed. */
    memset(disk + (size_t)DATA * BLQ_SECTOR, 'y', 10);
    reads = 0;
    CHECK_EQ(pfs.leer(pfs.ctx, id, 0, b, sizeof b), OS_OK);
    CHECK_EQ(reads, 2);
    CHECK(memcmp(b, "yyyyyyyyyy", 10) == 0);
    AGREES();
}

/* A read that fails adds no copy and loses none. */
static void failed_read_adds_nothing(void)
{
    uint8_t b[10];
    uint32_t id, attr;

    start(18, CLUSTERS, 0);
    id = open_id("H9A.TXT");
    fail_read = 1;
    CHECK_EQ(pfs.leer(pfs.ctx, id, 0, b, sizeof b), OS_IO_ERROR);   /* the data sector */
    CHECK_EQ(copies(), 1);
    fail_read = 3;
    CHECK_EQ(pfs.leer(pfs.ctx, id, 0, b, sizeof b), OS_IO_ERROR);   /* the sector of FAT1 */
    CHECK_EQ(copies(), 2);
    CHECK(!has_copy(FAT1));
    fail_read = 0;
    CHECK_EQ(pfs.leer(pfs.ctx, id, 0, b, sizeof b), OS_OK);
    CHECK_EQ(reads, 4);
    AGREES();
    fail_read = 5;
    CHECK_EQ(pfs.buscar(pfs.ctx, sub, "X", 1, &id, &attr), OS_IO_ERROR);
    CHECK_EQ(copies(), 3);
    AGREES();
}

/* The scan of FAT1 leaves the copies as they were. */
static void scan_stays_out(void)
{
    start(18, CLUSTERS, 0);
    libre_agrees();
    CHECK_EQ(reads, 251);
    CHECK_EQ(copies(), 1);
    CHECK(has_copy(ROOT));
}

/* The root is full, 32 sectors: with one more sector, the least recently used goes. */
static void capacity_exceeded(void)
{
    uint8_t *d;
    char name[12];
    uint32_t id, attr, e;

    CHECK_EQ(FAT16_CACHE_SECTORS, 32);
    start(18, CLUSTERS, 0);
    for (e = 0; e < 512; e++) {
        d = disk + (size_t)ROOT * BLQ_SECTOR + e * 32u;
        if (d[0] == 0) {
            snprintf(name, sizeof name, "R%-7uTXT", e);
            memcpy(d, name, 11);
            d[11] = 0x20;
        }
    }
    mount(FAT16_MODO_ESCRITURA);
    CHECK_EQ(pfs.buscar(pfs.ctx, FILES_ROOT, "FALTA", 5, &id, &attr), OS_NOT_FOUND);
    CHECK_EQ(reads, 31);
    CHECK_EQ(pfs.buscar(pfs.ctx, FILES_ROOT, "FALTA", 5, &id, &attr), OS_NOT_FOUND);
    CHECK_EQ(reads, 31);
    CHECK_EQ(copies(), 32);
    AGREES();
    CHECK_EQ(pfs.buscar(pfs.ctx, FILES_ROOT, "SUB", 3, &id, &attr), OS_OK);   /* uses the first sector again */
    CHECK_EQ(pfs.buscar(pfs.ctx, sub, "X", 1, &id, &attr), OS_NOT_FOUND);
    CHECK_EQ(reads, 32);
    CHECK(has_copy(ROOT));
    CHECK(!has_copy(ROOT + 1u));
    for (e = 2; e < 32; e++)
        CHECK(has_copy(ROOT + e));
    CHECK(has_copy(DATA + 60u));
    AGREES();
}

/* A chain over 40 sectors of each FAT, more than the cache holds: slower, and right. */
static void chain_longer_than_the_cache(void)
{
    static uint8_t whole[40u * CLUSTER_BYTES + 100u];
    const uint32_t size = 40u * CLUSTER_BYTES;
    uint8_t *d, b[440];
    uint32_t i, c, id, attr, n;

    start(18, CLUSTERS, 0);
    for (d = disk + (size_t)ROOT * BLQ_SECTOR; d[0] != 0; d += 32)
        ;
    memset(d, 0, 32);
    memcpy(d, "LONG    DAT", 11);
    d[11] = 0x20;
    put16(d + 26, 2u * 256u + 5u);
    put16(d + 28, size & 0xFFFFu);
    put16(d + 30, size >> 16);
    for (i = 0; i < 40; i++) {
        c = (i + 2u) * 256u + 5u;
        fat_both(c, i == 39 ? 0xFFFF : c + 256u);
        for (n = 0; n < CLUSTER_BYTES; n++)
            whole[i * CLUSTER_BYTES + n] = (uint8_t)(i * 7u + n % 251u);
        memcpy(disk + (size_t)(DATA + (c - 2u) * 4u) * BLQ_SECTOR, whole + i * CLUSTER_BYTES, CLUSTER_BYTES);
    }
    mount(FAT16_MODO_ESCRITURA);
    CHECK_EQ(pfs.buscar(pfs.ctx, FILES_ROOT, "LONG.DAT", 8, &id, &attr), OS_OK);
    for (i = 0; i < size; i += n) {
        n = size - i < sizeof b ? size - i : (uint32_t)sizeof b;
        CHECK_EQ(pfs.leer(pfs.ctx, id, i, b, n), OS_OK);
        CHECK(memcmp(b, whole + i, n) == 0);
        copies_agree_at(__LINE__);
    }
    memset(whole + size - 50u, 'z', 150);
    for (i = 0; i < 2; i++) {
        reads = 0;
        CHECK_EQ(pfs.escribir(pfs.ctx, id, size - 50u, whole + size - 50u, 50), OS_OK);
        CHECK(reads >= 80);   /* both copies of the chain, each time: the limit that section 4.3 states */
        AGREES();
    }
    CHECK_EQ(pfs.crecer(pfs.ctx, id, sizeof whole), OS_OK);
    CHECK_EQ(pfs.escribir(pfs.ctx, id, size, whole + size, 100), OS_OK);
    AGREES();
    for (i = 0; i < sizeof whole; i += n) {
        n = sizeof whole - i < sizeof b ? (uint32_t)(sizeof whole - i) : (uint32_t)sizeof b;
        CHECK_EQ(pfs.leer(pfs.ctx, id, i, b, n), OS_OK);
        CHECK(memcmp(b, whole + i, n) == 0);
    }
    libre_agrees();
}

int main(void)
{
    load_template();
    PRUEBA(count_and_hint);
    PRUEBA(failure_at_every_write);
    PRUEBA(failure_at_first_fat1_write);
    PRUEBA(failure_at_a_read_of_the_scan);
    PRUEBA(full_volume);
    PRUEBA(lowest_of_a_chain);
    PRUEBA(only_when_needed);
    PRUEBA(repeated_requests);
    PRUEBA(failed_write_empties);
    PRUEBA(failed_read_adds_nothing);
    PRUEBA(scan_stays_out);
    PRUEBA(capacity_exceeded);
    PRUEBA(chain_longer_than_the_cache);
    free(template_disk);
    free(disk);
    return PRUEBA_FIN();
}
