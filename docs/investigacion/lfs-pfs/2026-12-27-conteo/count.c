/*
 * Counts the sectors that lib/files moves for a fixed set of requests (Spec
 * SC, «Evidence»). Evidence of a spec, not a test of the project: run.sh builds
 * it outside the repository. The disk is the H9 template in RAM.
 *
 * Mode «today» runs lib/files unchanged. Mode «model N» approximates the
 * proposal without implementing it: a view under the PFS that does not count a
 * read of a FAT or directory sector found among the N used last, nor of the
 * last data sector; the free space answered without reads; and, in a copy of
 * fat16.c that run.sh makes, the first search of crecer starting at the first
 * free cluster. The scan that finds the count and the hint is shown apart.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bloques.h"
#include "fat16.h"
#include "files.h"
#include "particion.h"

#define SECTORS 257040u
#define FAT1 64u
#define FAT2 315u
#define ROOT 566u
#define DATA 598u
#define LAST 64111u   /* the last cluster */

uint32_t count_hint = 2;

static uint8_t *disk;
static unsigned rd[5], wr[5], cached, model;
static struct { uint64_t lba, used; } lru[256];
static uint64_t now, last_data;

static int zone(uint64_t l) { return l < FAT1 ? 0 : l < FAT2 ? 1 : l < ROOT ? 2 : l < DATA ? 3 : 4; }

/* 1 if the model has the sector; it has it afterwards in any case. */
static int have(uint64_t l)
{
    unsigned i, v = 0;

    if (!model)
        return 0;
    if (zone(l) == 4) {
        i = last_data == l;
        last_data = l;
        return (int)i;
    }
    for (i = 0; i < cached; i++) {
        if (lru[i].used && lru[i].lba == l) {
            lru[i].used = ++now;
            return 1;
        }
        if (lru[i].used < lru[v].used)
            v = i;
    }
    lru[v].lba = l;
    lru[v].used = ++now;
    return 0;
}

static void info(void *c, struct blq_info *i) { (void)c; i->sectores = SECTORS; i->bytes = 512; }

static enum blq_resultado rd_op(void *c, uint64_t l, uint32_t n, uint8_t *b, struct blq_diagnostico *d)
{
    uint32_t k;

    (void)c; (void)d;
    for (k = 0; k < n; k++)
        rd[zone(l + k)] += !have(l + k);
    memcpy(b, disk + l * 512, n * 512ul);
    return BLQ_OK;
}

static enum blq_resultado wr_op(void *c, uint64_t l, uint32_t n, const uint8_t *b, struct blq_diagnostico *d)
{
    uint32_t k;

    (void)c; (void)d;
    for (k = 0; k < n; k++) {
        (void)have(l + k);
        wr[zone(l + k)]++;
    }
    memcpy(disk + l * 512, b, n * 512ul);
    return BLQ_OK;
}

static enum blq_resultado fl_op(void *c, struct blq_diagnostico *d) { (void)c; (void)d; return BLQ_OK; }

static const struct blq_dispositivo dev = { 0, info, rd_op, wr_op, fl_op };
static struct blq_particion part;
static struct blq_mbr_entrada mbr;
static struct blq_diagnostico diag;
static struct files_fat16 fat;
static struct files_fs fs;
static uint32_t live[4], vol, next_h;
static struct files_reserva res[8];
static struct files_pfs pfs;
static enum os_status (*scan)(void *, uint64_t *);
static const os_procid_t P = { 0x100000001ull };
static os_handle_t H;
static uint8_t buf[66000];

static int is_free(uint32_t c) { const uint8_t *p = disk + FAT1 * 512 + c * 2; return !p[0] && !p[1]; }

static uint32_t first_free(void) { uint32_t c = 2; while (c <= LAST && !is_free(c)) c++; return c; }

static enum os_status free_model(void *c, uint64_t *b)
{
    uint32_t k, n = 0;

    (void)c;
    for (k = 2; k <= LAST; k++)
        n += (uint32_t)is_free(k);
    *b = n * 2048ull;
    return OS_OK;
}

static void die(const char *what, int st) { printf("%s: status %d\n", what, st); exit(1); }

static void show(const char *name)
{
    unsigned r = rd[0] + rd[1] + rd[2] + rd[3] + rd[4], w = wr[0] + wr[1] + wr[2] + wr[3] + wr[4];

    printf("%-44s | %6u %5u %5u %5u | %4u %4u %4u %5u | %6u %5u | %8.1f %8.1f\n", name, rd[1], rd[2], rd[3], rd[4],
           wr[1], wr[2], wr[3], wr[4], r, w, r * 1.3750 + w * 1.5433, r * 1.1617 + w * 1.2359);
    memset(rd, 0, sizeof rd);
    memset(wr, 0, sizeof wr);
}

static void quiet(void) { memset(rd, 0, sizeof rd); memset(wr, 0, sizeof wr); }

static void start(unsigned n, uint32_t used_to)
{
    char l[256], path[1024];
    unsigned long long a, k;
    FILE *i, *b;
    uint32_t c;

    disk = calloc(SECTORS, 512);
    snprintf(path, sizeof path, "%s/indice.txt", TEMPLATE);
    i = fopen(path, "r");
    snprintf(path, sizeof path, "%s/sectores.bin", TEMPLATE);
    b = fopen(path, "rb");
    if (!disk || !i || !b)
        die("template", 0);
    while (fgets(l, sizeof l, i)) {
        if (l[0] != '#' && l[0] != 's' && sscanf(l, "%llu %llu", &a, &k) == 2 && fread(disk + a * 512, 512, k, b) != k)
            die("template", 1);
    }
    fclose(i);
    fclose(b);
    for (c = 17; c < used_to; c++) {   /* clusters in use, in both FATs */
        memset(disk + FAT1 * 512 + c * 2, 0xFF, 2);
        memset(disk + FAT2 * 512 + c * 2, 0xFF, 2);
    }
    model = n != 0;
    cached = n;
    memset(lru, 0, sizeof lru);
    now = 0;
    last_data = 0;
    count_hint = 2;
    if (blq_particion_abrir(&part, &dev, &mbr, &diag) != BLQ_MBR_OK || files_fat16_montar(&fat, &part.vista, &diag) != FAT16_OK)
        die("mount", 0);
    files_init(&fs, live, res, 4, 2);
    files_fat16_pfs(&fat, FAT16_MODO_ESCRITURA, &pfs);
    scan = pfs.libre;
    if (model)
        pfs.libre = free_model;
    if (files_montar(&fs, "disk", 4, &pfs, &vol) != OS_OK)
        die("files_montar", 0);
    quiet();
}

static void open_file(const char *path, uint32_t disposition)
{
    os_objid_t o;
    uint32_t rights, action;
    enum os_status st;

    H = (os_handle_t){ 0x10000u + ++next_h };
    st = files_abrir(&fs, P, H, path, (uint32_t)strlen(path), disposition, GEN_OBJREF_MODE_READ | GEN_OBJREF_MODE_WRITE,
                     0, &o, &rights, &action);
    if (st != OS_OK)
        die(path, st);
}

static void write_call(uint32_t total)
{
    uint64_t off = 0, n;

    while (off < total) {
        uint32_t k = total - off < 16384 ? (uint32_t)(total - off) : 16384;
        enum os_status st;

        count_hint = model ? first_free() : 2;
        st = files_escribir(&fs, 1, 0, H, buf + off, k, total, off, &n);
        if (st != OS_OK || n != k)
            die("write", st);
        off += k;
    }
}

static void read_all(uint32_t chunk)
{
    uint64_t n;

    do {
        if (files_leer(&fs, 1, H, buf, chunk, &n) != OS_OK)
            die("read", 0);
    } while (n == chunk);
}

static void scenario(const char *title, unsigned n, uint32_t used_to)
{
    char name[64];
    struct files_entry e;
    uint32_t i, cur = 0, end = 0;
    uint64_t bytes;

    printf("\n== %s\n", title);
    printf("%-44s | %6s %5s %5s %5s | %4s %4s %4s %5s | %6s %5s | %8s %8s\n", "request", "rFAT1", "rFAT2", "rDir",
           "rData", "wF1", "wF2", "wDir", "wData", "reads", "wrts", "ms A", "ms B");
    start(n, used_to);
    if (model) {
        scan(pfs.ctx, &bytes);
        show("scan for count and hint, once per mount");
        memset(lru, 0, sizeof lru);   /* the scan does not fill the cache */
    }
    open_file("/disk/W.DAT", GEN_OBJREF_OPEN_CREATE);
    show("open that creates");
    write_call(512);
    show("write 512, takes a cluster");
    write_call(512);
    show("write 512, inside the cluster");
    write_call(1024);
    quiet();
    for (i = 0; i < 120; i++)
        write_call(512);
    show("120 writes of 512 (30 take a cluster)");
    write_call(65536);
    show("write 65536 (4 chunks)");
    files_cerrar(&fs, P, H);
    /* The sizes of WDUMP.EXE and of H10AX.EXE (H10a report, 6). */
    open_file("/disk/L.EXE", GEN_OBJREF_OPEN_CREATE);
    for (i = 0; i < 2; i++)
        write_call(65536);
    write_call(160041 - 131072);
    files_cerrar(&fs, P, H);
    open_file("/disk/S.EXE", GEN_OBJREF_OPEN_CREATE);
    write_call(3037);
    files_cerrar(&fs, P, H);
    quiet();
    open_file("/disk/L.EXE", GEN_OBJREF_OPEN_EXISTING);
    show("open that finds");
    read_all(440);
    show("read 160041 bytes by 440");
    files_cerrar(&fs, P, H);
    open_file("/disk/S.EXE", GEN_OBJREF_OPEN_EXISTING);
    quiet();
    read_all(440);
    show("read 3037 bytes by 440");
    files_cerrar(&fs, P, H);
    for (i = 0; i < 200; i++) {
        snprintf(name, sizeof name, "/disk/F%u.DAT", i);
        open_file(name, GEN_OBJREF_OPEN_CREATE);
        files_cerrar(&fs, P, H);
    }
    quiet();
    for (i = 0; files_list(&fs, "/disk", 5, &cur, &e, &end) == OS_OK && !end; i++)
        ;
    snprintf(name, sizeof name, "list the root, %u entries", i);
    show(name);
    free(disk);
}

/* One write of 512 bytes at the end of a contiguous file of each size. */
static void sizes(unsigned n)
{
    static const unsigned mb[] = { 1, 2, 4, 6, 8, 12, 16 };
    unsigned i, k = 0;
    char name[64];

    printf("\n== file size, %s %u\n", n ? "model" : "today", n);
    start(n, 0);
    open_file("/disk/BIG.DAT", GEN_OBJREF_OPEN_CREATE);
    for (i = 0; k < sizeof mb / sizeof mb[0]; i++) {
        if (i == mb[k] * 16) {
            quiet();
            write_call(512);
            snprintf(name, sizeof name, "write 512 at %u MB", mb[k]);
            show(name);
            k++;
        }
        write_call(65536);
    }
    free(disk);
}

int main(void)
{
    static const unsigned n[] = { 8, 16, 32, 64 };
    unsigned i;

    scenario("today, first free cluster 17", 0, 0);
    scenario("today, first free cluster 60000", 0, 60000);
    scenario("model 32, first free cluster 17", 32, 0);
    scenario("model 32, first free cluster 60000", 32, 60000);
    sizes(0);
    for (i = 0; i < 4; i++)
        sizes(n[i]);
    return 0;
}
