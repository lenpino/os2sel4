/*
 * Sectors that lib/files moves for each request (Spec SC, section 6, 1;
 * D-351): the requests of section 2.2 of the spec, over the H9 template in
 * RAM, through the LFS and the FAT16 PFS. Every request has its expected
 * reads and writes by region (FAT1, FAT2, root, data). The counts are exact:
 * a round that changes one changes it here, in the same commit, with the reason.
 *
 * It does not check the content of the volume (test_fat16_escritura.c does).
 * Layout: as in test_fat16_escritura.c; clusters of 4 sectors.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bloques.h"
#include "fat16.h"
#include "files.h"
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
#define FIRST_FREE 17u

#define TASKS 4u
#define SLOTS 2u
#define RW (GEN_OBJREF_MODE_READ | GEN_OBJREF_MODE_WRITE)
#define CHUNK 16384u   /* a chunk of io.write (2^window_bits, D-224) */

/* --- The disk, with the count of sectors by region ------------------------------------ */

enum region { R_FAT1, R_FAT2, R_ROOT, R_DATA, REGIONS };

static uint8_t *template_disk, *disk;
static unsigned rd[REGIONS], wr[REGIONS];

static enum region region_of(uint64_t lba)
{
    if (lba >= DATA)
        return R_DATA;
    if (lba >= ROOT)
        return R_ROOT;
    return lba >= FAT2 ? R_FAT2 : R_FAT1;   /* below FAT1: only the mount, not counted */
}

static void disk_info(void *ctx, struct blq_info *info)
{
    (void)ctx;
    info->sectores = DISK;
    info->bytes = BLQ_SECTOR;
}

static enum blq_resultado disk_read(void *ctx, uint64_t lba, uint32_t n, uint8_t *buf, struct blq_diagnostico *diag)
{
    enum blq_resultado r = blq_rango(DISK, BLQ_OP_LEER, lba, n, diag);
    uint32_t k;

    (void)ctx;
    if (r != BLQ_OK)
        return r;
    for (k = 0; k < n; k++)
        rd[region_of(lba + k)]++;
    memcpy(buf, disk + lba * BLQ_SECTOR, (size_t)n * BLQ_SECTOR);
    return BLQ_OK;
}

static enum blq_resultado disk_write(void *ctx, uint64_t lba, uint32_t n, const uint8_t *buf,
                                     struct blq_diagnostico *diag)
{
    enum blq_resultado r = blq_rango(DISK, BLQ_OP_ESCRIBIR, lba, n, diag);
    uint32_t k;

    (void)ctx;
    if (r != BLQ_OK)
        return r;
    for (k = 0; k < n; k++)
        wr[region_of(lba + k)]++;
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

/* --- Requests, through the LFS ------------------------------------------------------- */

static struct blq_particion part;
static struct blq_mbr_entrada mbr;
static struct blq_diagnostico diag;
static struct files_fat16 fat;
static struct files_fs fs;
static struct files_pfs pfs;
static uint32_t live[TASKS], vol, last_handle;
static struct files_reserva reservations[TASKS * SLOTS];
static uint8_t buf[65536];
static const os_procid_t P = { 0x100000001ull };

/* The template, with its clusters from FIRST_FREE to first_free - 1 in use, mounted. */
static void start(uint32_t first_free)
{
    uint32_t c;

    memcpy(disk, template_disk, (size_t)DISK * BLQ_SECTOR);
    for (c = FIRST_FREE; c < first_free; c++) {
        memset(disk + FAT1 * BLQ_SECTOR + c * 2u, 0xFF, 2);
        memset(disk + FAT2 * BLQ_SECTOR + c * 2u, 0xFF, 2);
    }
    CHECK_EQ(blq_particion_abrir(&part, &device, &mbr, &diag), BLQ_MBR_OK);
    CHECK_EQ(files_fat16_montar(&fat, &part.vista, &diag), FAT16_OK);
    files_init(&fs, live, reservations, TASKS, SLOTS);
    files_fat16_pfs(&fat, FAT16_MODO_ESCRITURA, &pfs);
    CHECK_EQ(files_montar(&fs, "disk", 4, &pfs, &vol), OS_OK);
    memset(rd, 0, sizeof rd);
    memset(wr, 0, sizeof wr);
}

static os_handle_t open_file(const char *path, uint32_t disposition)
{
    os_handle_t h = { 0x10000u + ++last_handle };
    os_objid_t o;
    uint32_t rights, action;

    CHECK_EQ(files_abrir(&fs, P, h, path, (uint32_t)strlen(path), disposition, RW, 0, 0, &o, &rights, &action), OS_OK);
    return h;
}

/* One DosWrite of total bytes, in the chunks that the transport makes. */
static void write_call(os_handle_t h, uint32_t total)
{
    uint32_t off, k;
    uint64_t n = 0;

    for (off = 0; off < total; off += k) {
        k = total - off < CHUNK ? total - off : CHUNK;
        CHECK_EQ(files_escribir(&fs, 1, 0, h, buf + off, k, total, off, &n), OS_OK);
        CHECK_EQ(n, k);
    }
}

/* Reads the whole file in pieces; the last one is short. */
static void read_all(os_handle_t h, uint32_t piece, uint64_t size)
{
    uint64_t n, sum = 0;

    do {
        n = 0;
        CHECK_EQ(files_leer(&fs, 1, h, buf, piece, &n), OS_OK);
        sum += n;
    } while (n == piece);
    CHECK_EQ(sum, size);
}

/* --- The expected counts ---------------------------------------------------------------- */

struct expected {
    const char *request;
    unsigned rd[REGIONS], wr[REGIONS];   /* FAT1, FAT2, root, data */
};

/* The sectors moved since the previous call are those of e; prints and restarts them. */
static void counted(const struct expected *e)
{
    unsigned k;

    printf("  %-44s leídos %5u %4u %4u %4u  escritos %3u %3u %3u %4u\n", e->request, rd[0], rd[1], rd[2], rd[3], wr[0],
           wr[1], wr[2], wr[3]);
    for (k = 0; k < REGIONS; k++) {
        CHECK_EQ(rd[k], e->rd[k]);
        CHECK_EQ(wr[k], e->wr[k]);
    }
    memset(rd, 0, sizeof rd);
    memset(wr, 0, sizeof wr);
}

enum { CREATE, FIRST, INSIDE, SEQUENCE, LARGE, FIND, READ_LARGE, READ_SMALL, LIST, REQUESTS };

/*
 * Spec SC, section 2.2. R1: no state kept between requests (D-332, 6). R2, only
 * in FAT1 (D-351, 1): the free space is counted once for each mount, in the
 * first write that takes a cluster, and the search of a free cluster starts at
 * the hint. The sequence of 120 writes goes from 7770 to 240 and the write of
 * 65536 bytes from 259 to 8: what is left is the check of the chain. R3 (D-351,
 * 3): the sectors of the FATs, of the directories and the last one of data stay
 * in memory. No small write reads anything after the first one, which reads the
 * 251 sectors of the scan and one of each FAT. Reading in small pieces asks
 * once for each data sector (671 to 313), and the root was already read by the
 * creations before the listing. The writes never changed.
 */
static const struct expected counts[REQUESTS] = {
    [CREATE] = { "open that creates", { 0, 0, 1, 0 }, { 0, 0, 2, 0 } },
    [FIRST] = { "write 512, takes a cluster", { 252, 1, 0, 0 }, { 1, 1, 1, 5 } },
    [INSIDE] = { "write 512, inside the cluster", { 0, 0, 0, 0 }, { 0, 0, 1, 4 } },
    [SEQUENCE] = { "120 writes of 512, 30 take a cluster", { 0, 0, 0, 0 }, { 30, 30, 120, 420 } },
    [LARGE] = { "write 65536 (4 chunks)", { 0, 0, 0, 0 }, { 4, 4, 4, 256 } },
    [FIND] = { "open that finds", { 0, 0, 0, 0 }, { 0, 0, 0, 0 } },
    [READ_LARGE] = { "read 160041 bytes by 440", { 0, 0, 0, 313 }, { 0, 0, 0, 0 } },
    [READ_SMALL] = { "read 3037 bytes by 440", { 0, 0, 0, 6 }, { 0, 0, 0, 0 } },
    [LIST] = { "list the root, 207 entries", { 0, 0, 0, 0 }, { 0, 0, 0, 0 } },
};

static void requests(const struct expected *e)
{
    os_handle_t h;
    struct files_entry entry;
    char name[32];
    uint32_t i, cursor = 0, end = 0;

    h = open_file("/disk/W.DAT", GEN_OBJREF_OPEN_CREATE);
    counted(&e[CREATE]);
    write_call(h, 512);
    counted(&e[FIRST]);
    write_call(h, 512);
    counted(&e[INSIDE]);
    write_call(h, 1024);   /* the cluster is full */
    memset(rd, 0, sizeof rd);
    memset(wr, 0, sizeof wr);
    for (i = 0; i < 120; i++)
        write_call(h, 512);
    counted(&e[SEQUENCE]);
    write_call(h, 65536);
    counted(&e[LARGE]);
    files_cerrar(&fs, P, h);

    /* The sizes of WDUMP.EXE and of H10AX.EXE (H10a, report, section 6). */
    h = open_file("/disk/L.EXE", GEN_OBJREF_OPEN_CREATE);
    write_call(h, 65536);
    write_call(h, 65536);
    write_call(h, 160041u - 131072u);
    files_cerrar(&fs, P, h);
    h = open_file("/disk/S.EXE", GEN_OBJREF_OPEN_CREATE);
    write_call(h, 3037);
    files_cerrar(&fs, P, h);
    memset(rd, 0, sizeof rd);
    memset(wr, 0, sizeof wr);
    h = open_file("/disk/L.EXE", GEN_OBJREF_OPEN_EXISTING);
    counted(&e[FIND]);
    read_all(h, 440, 160041);
    counted(&e[READ_LARGE]);
    files_cerrar(&fs, P, h);
    h = open_file("/disk/S.EXE", GEN_OBJREF_OPEN_EXISTING);
    memset(rd, 0, sizeof rd);
    read_all(h, 440, 3037);
    counted(&e[READ_SMALL]);
    files_cerrar(&fs, P, h);

    for (i = 0; i < 200; i++) {
        snprintf(name, sizeof name, "/disk/F%u.DAT", i);
        files_cerrar(&fs, P, open_file(name, GEN_OBJREF_OPEN_CREATE));
    }
    memset(rd, 0, sizeof rd);
    memset(wr, 0, sizeof wr);
    for (i = 0; files_list(&fs, "/disk", 5, &cursor, &entry, &end) == OS_OK && !end; i++)
        ;
    CHECK_EQ(end, 1);
    CHECK_EQ(i, 207);
    counted(&e[LIST]);
}

static void first_free_near(void)
{
    start(FIRST_FREE);
    requests(counts);
}

/* With the first free cluster at 60 000 the counts are the same since R2 (R1: 487, 14 820 and 1199
 * sectors of FAT1): the hint takes the search there, and the scan finds the hint. */
static void first_free_far(void)
{
    start(60000);
    requests(counts);
}

int main(void)
{
    load_template();
    PRUEBA(first_free_near);
    PRUEBA(first_free_far);
    free(template_disk);
    free(disk);
    return PRUEBA_FIN();
}
