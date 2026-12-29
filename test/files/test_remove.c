/*
 * Host tests of files.remove, files.stat and io.stat in lib/files (Spec SG,
 * R2; D-352): the protection asked by each user (GEN_OBJREF_MODE_DENY_REMOVE),
 * the limit of the PFS that cannot remove a file in use, the read-only
 * attribute in every open, the entries with extended attributes or a long
 * name, the neutral times, the order and the number of the writes of a
 * removal, and a failure of the device in each write, done or not, and in
 * each read, with the entry at the end of its directory or not.
 */

#include "fat_tree.h"

int prueba_fallas;
int prueba_checks;

#define DREM GEN_OBJREF_MODE_DENY_REMOVE
#define NS 1000000000ull

static enum os_status rm(const char *path)
{
    return files_remove(&fs, path, (uint32_t)strlen(path));
}

static enum os_status stat_of(const char *path, struct files_stat *s)
{
    return files_stat(&fs, path, (uint32_t)strlen(path), s);
}

/* The removal of path is refused with st: nothing written and no identity kept. */
static int refused(const char *path, enum os_status st)
{
    uint32_t uses = uses_total();
    unsigned w = disk.writes;
    enum os_status got = rm(path);

    if (got == st && disk.writes == w && uses_total() == uses)
        return 1;
    printf("  %s: %d en lugar de %d, %u escrituras, %u usos (antes %u)\n", path, (int)got, (int)st, disk.writes - w,
           uses_total(), uses);
    return 0;
}

/* ---- removal */

static void remove_free_file(void)
{
    uint64_t before = 0, after = 0;
    uint32_t d;

    prepare();
    CHECK_EQ(pfs.libre(pfs.ctx, &before), OS_OK);
    CHECK_EQ(rm("/disk/sub/a.txt"), OS_OK);
    CHECK_EQ(disk.writes, 3);   /* the entry, FAT1 and FAT2: 1 + 2 s (Spec SG, 6) */
    CHECK_EQ(sub_entry(2)[0], 0xE5);
    CHECK_EQ(exists("/disk/SUB/A.TXT", &d), OS_NOT_FOUND);
    CHECK_EQ(pfs.libre(pfs.ctx, &after), OS_OK);
    CHECK_EQ(after - before, CLUSTER_BYTES);
    CHECK_EQ(uses_total(), 0);
    CONSISTENT();
    /* The entry and the cluster serve a new file. */
    CHECK_EQ(open_h(1, "/disk/SUB/A.TXT", CREATE, RW), OS_OK);
    files_cerrar(&fs, P1, hd(1));
    /* An empty file: one write. */
    disk.writes = 0;
    CHECK_EQ(rm("/disk/SUB/A.TXT"), OS_OK);
    CHECK_EQ(disk.writes, 1);
    CONSISTENT();
}

static void refusals(void)
{
    char longest[FILES_RUTA_MAX + 2];

    prepare();
    CHECK(refused("/disk", OS_ACCESS_DENIED));             /* the root */
    CHECK(refused("/disk/SUB", OS_ACCESS_DENIED));         /* a directory */
    CHECK(refused("/disk/SUB/INNER", OS_ACCESS_DENIED));
    CHECK(refused("/disk/SUB/NADA.TXT", OS_NOT_FOUND));
    CHECK(refused("/disk/NADA/A.TXT", OS_PATH_NOT_FOUND));
    CHECK(refused("/disk/SUB/A.TXT/X", OS_PATH_NOT_FOUND));
    CHECK(refused("/nada/A.TXT", OS_NO_VOLUME));
    CHECK(refused("/disk/SUB/", OS_INVALID_ARGUMENT));
    CHECK(refused("", OS_INVALID_ARGUMENT));
    CHECK(refused("/disk/NOMBRELARGO.TXT", OS_NAME_RANGE));
    CHECK(refused("/disk/EA DATA. SF", OS_BUSY));          /* D-330 */
    memset(longest, 'a', sizeof longest);
    CHECK_EQ(files_remove(&fs, longest, sizeof longest), OS_INVALID_ARGUMENT);
}

/* The users of 4.3: with the flag, always BUSY; without it, the capability of the PFS. */
static void in_use(void)
{
    prepare();
    CHECK_EQ(open_h(1, "/disk/SUB/A.TXT", OPEN, R | DREM), OS_OK);
    CHECK(refused("/disk/SUB/A.TXT", OS_BUSY));
    /* The flag is no part of the sharing: another open with every access goes on. */
    CHECK_EQ(open_p(P2, 1, "/disk/SUB/A.TXT", OPEN, RW | DREM, 0), OS_OK);
    files_cerrar(&fs, P1, hd(1));
    CHECK(refused("/disk/SUB/A.TXT", OS_BUSY));
    files_cerrar(&fs, P2, hd(1));
    /* A user without the flag: the identity of FAT16 is the place of the entry. */
    CHECK_EQ(open_h(1, "/disk/SUB/A.TXT", OPEN, R), OS_OK);
    CHECK(refused("/disk/SUB/A.TXT", OS_BUSY));
    files_cerrar(&fs, P1, hd(1));
    CHECK_EQ(hold(P2, "/disk/SUB/A.TXT", R | DREM), OS_OK);
    CHECK(refused("/disk/SUB/A.TXT", OS_BUSY));
    files_fin_proceso(&fs, P2);
    CHECK_EQ(hold(P2, "/disk/SUB/A.TXT", R), OS_OK);
    CHECK(refused("/disk/SUB/A.TXT", OS_BUSY));
    /* The user of another file does not count. */
    CHECK_EQ(open_h(1, "/disk/H9A.TXT", OPEN, RW | DREM), OS_OK);
    files_fin_proceso(&fs, P2);
    CHECK_EQ(rm("/disk/SUB/A.TXT"), OS_OK);
    files_cerrar(&fs, P1, hd(1));
    CONSISTENT();
}

/* A PFS that can remove a file in use: ram with another table of capabilities and a removal that only counts. */
static struct files_pfs under;
static uint32_t removals;

static enum os_status counted_remove(void *ctx, uint32_t id)
{
    (void)ctx;
    (void)id;
    removals++;
    return OS_OK;
}

static void removable_in_use(void)
{
    static struct files_ram r;
    static struct files_fs f2;
    static uint8_t blocks[FILES_BLOQUES(65536u) * FILES_BLOQUE];
    static uint32_t next[FILES_BLOQUES(65536u)];
    static struct files_capacidades cap;
    struct files_stat s;
    uint32_t v = 0, rights, action;
    os_objid_t obj;

    files_init(&f2, current, reservations, PIDS, SLOTS);
    files_ram_init(&r, 65536u, blocks, next);
    files_ram_pfs(&r, &under);
    CHECK_EQ(files_montar(&f2, "ram", 3, &under, &v), OS_OK);
    CHECK_EQ(files_abrir(&f2, P1, hd(1), "/ram/A", 6, CREATE, RW, 0, 0, &obj, &rights, &action), OS_OK);
    CHECK_EQ(files_remove(&f2, "/ram/A", 6), OS_BUSY);   /* ram: the limit of the PFS */
    CHECK_EQ(files_stat(&f2, "/ram/A", 6, &s), OS_OK);
    CHECK_EQ(s.attr, GEN_FILES_ATTR_ARCHIVE);
    CHECK_EQ(s.valid, 0);
    files_cerrar(&f2, P1, hd(1));
    CHECK_EQ(files_remove(&f2, "/ram/A", 6), OS_OK);
    CHECK_EQ(files_remove(&f2, "/ram/A", 6), OS_NOT_FOUND);

    files_init(&f2, current, reservations, PIDS, SLOTS);
    cap = *under.cap;
    cap.remove_in_use = 1;
    under.cap = &cap;
    under.quitar = counted_remove;
    CHECK_EQ(files_montar(&f2, "ram", 3, &under, &v), OS_OK);
    CHECK_EQ(files_abrir(&f2, P1, hd(1), "/ram/A", 6, CREATE, RW, 0, 0, &obj, &rights, &action), OS_OK);
    CHECK_EQ(files_remove(&f2, "/ram/A", 6), OS_OK);     /* nobody asked: the LFS lets it go */
    CHECK_EQ(removals, 1);
    CHECK_EQ(files_abrir(&f2, P2, hd(1), "/ram/A", 6, OPEN, R | DREM, 0, 0, &obj, &rights, &action), OS_OK);
    CHECK_EQ(files_remove(&f2, "/ram/A", 6), OS_BUSY);   /* one user of two asked */
    CHECK_EQ(removals, 1);
    files_cerrar_proceso(&f2, P1);
    files_cerrar_proceso(&f2, P2);
}

/* ---- read-only (Spec SG, 4.2) */

static void read_only(void)
{
    static const uint32_t access[3] = { R, W, RW };
    static const uint32_t actions[5] = { OPEN, REPLACE, CREATE, OPEN | CREATE, REPLACE | CREATE };
    uint32_t a, d;

    prepare();
    CHECK_EQ(open_h(3, "/disk/SUB/A.TXT", OPEN, RW), OS_OK);   /* open before the attribute */
    sub_entry(2)[11] = 0x21;
    forget_copies();
    disk.writes = 0;
    CHECK(refused("/disk/SUB/A.TXT", OS_ACCESS_DENIED));   /* the attribute, before the use */
    for (a = 0; a < 3; a++) {
        for (d = 0; d < 5; d++) {
            int replace = (actions[d] & REPLACE) != 0, exists_ok = (actions[d] & (OPEN | REPLACE)) != 0;
            enum os_status want = !exists_ok ? OS_ALREADY_EXISTS
                                  : replace || (access[a] & W) ? OS_ACCESS_DENIED : OS_OK;

            CHECK_EQ(open_h(1, "/disk/SUB/A.TXT", actions[d], access[a]), want);
            if (want == OS_OK)
                files_cerrar(&fs, P1, hd(1));
        }
    }
    CHECK_EQ(hold(P2, "/disk/SUB/A.TXT", RW), OS_ACCESS_DENIED);
    CHECK_EQ(hold(P2, "/disk/SUB/A.TXT", R), OS_OK);
    files_fin_proceso(&fs, P2);
    CHECK_EQ(disk.writes, 0);
    CHECK(memcmp(cluster(19), "hola\n", 5) == 0);
    CHECK_EQ(write_all(3, "HOLA"), OS_OK);   /* observed: the earlier handle still writes */
    files_cerrar(&fs, P1, hd(3));
    CHECK_EQ(sub_entry(2)[11], 0x21);
    CONSISTENT();
}

/* ---- a normal file: a replacement needs write access (I-16; ArcaOS, i.normal_replace_read) */

static void replace_needs_write(void)
{
    static const char *const names[2] = { "/disk/SUB/A.TXT", "/ram/A.TXT" };
    static const uint32_t actions[2] = { REPLACE, REPLACE | CREATE };
    static uint8_t blocks[FILES_BLOQUES(65536u) * FILES_BLOQUE];
    static uint32_t next[FILES_BLOQUES(65536u)];
    static struct files_ram r;
    struct files_pfs ram;
    uint8_t before[32];
    uint32_t v, d;

    prepare();
    files_ram_init(&r, 65536u, blocks, next);
    files_ram_pfs(&r, &ram);
    CHECK_EQ(files_montar(&fs, "ram", 3, &ram, &v), OS_OK);
    CHECK_EQ(open_h(1, names[1], CREATE, RW), OS_OK);
    CHECK_EQ(write_all(1, "hola\n"), OS_OK);
    files_cerrar(&fs, P1, hd(1));
    memcpy(before, sub_entry(2), 32);
    disk.writes = 0;
    for (v = 0; v < 2; v++) {
        struct files_stat s;

        for (d = 0; d < 2; d++)
            CHECK_EQ(open_h(1, names[v], actions[d], R), OS_ACCESS_DENIED);
        CHECK_EQ(uses_total(), 0);
        CHECK_EQ(files_stat(&fs, names[v], (uint32_t)strlen(names[v]), &s), OS_OK);
        CHECK_EQ(s.size, 5);
    }
    CHECK_EQ(disk.writes, 0);
    CHECK(memcmp(before, sub_entry(2), 32) == 0);
    /* A user that does not share the file is found first. */
    CHECK_EQ(open_h(2, names[0], OPEN, RW | GEN_OBJREF_MODE_DENY_READ), OS_OK);
    CHECK_EQ(open_h(1, names[0], REPLACE, R), OS_BUSY);
    files_cerrar(&fs, P1, hd(2));
    /* With write access it still replaces, and a new file does not need it. */
    for (d = 0; d < 2; d++) {
        CHECK_EQ(open_h(1, names[0], actions[d], d ? RW : W), OS_OK);
        files_cerrar(&fs, P1, hd(1));
    }
    CHECK_EQ(open_h(1, "/disk/SUB/NEW.TXT", REPLACE | CREATE, R), OS_OK);
    files_cerrar(&fs, P1, hd(1));
    CONSISTENT();
}

/* ---- a replacement with a condition on the attributes (Spec SG, 4.8; D-352, 12) */

static void replace_with_condition(void)
{
    static const char *const path = "/disk/SUB/A.TXT";
    static const uint32_t sets[4] = { 0, FILES_ATTR_HIDDEN, FILES_ATTR_SYSTEM, FILES_ATTR_HIDDEN | FILES_ATTR_SYSTEM };
    static const uint8_t fat[4] = { 0, 0x02, 0x04, 0x06 };
    static uint8_t *whole;
    const size_t bytes = (size_t)DISK_SECTORS * BLQ_SECTOR;
    uint32_t a, r, d;

    whole = ASIGNADO((uint8_t *)malloc(bytes));
    for (a = 0; a < 4; a++) {
        for (r = 0; r < 4; r++) {
            for (d = 0; d < 2; d++) {
                uint32_t disp = d ? REPLACE | CREATE : REPLACE;
                enum os_status want = (sets[a] & sets[r]) != 0 ? OS_ACCESS_DENIED : OS_OK;

                prepare();
                sub_entry(2)[11] = fat[a];   /* without ARCHIVE, so that a change of it is seen */
                memset(sub_entry(2) + 14, 0x21, 12);   /* its own dates */
                put16(sub_entry(2) + 20, 0);
                forget_copies();
                memcpy(whole, disk.d, bytes);
                disk.writes = 0;
                CHECK_EQ(open_refusing(1, path, disp, RW, sets[r]), want);
                if (want != OS_OK) {
                    /* Refused: not one byte of the disk changes, and no use is left. */
                    CHECK_EQ(disk.writes, 0);
                    CHECK(memcmp(whole, disk.d, bytes) == 0);
                    CHECK_EQ(uses_total(), 0);
                    continue;
                }
                CHECK_EQ(sub_entry(2)[11], fat[a] | 0x20);   /* replaced: the attributes stay */
                CHECK_EQ(sub_entry(2)[28], 0);
                files_cerrar(&fs, P1, hd(1));
                CONSISTENT();
            }
        }
    }
    /* The condition is only on a replacement: an open of the same file, or a new file, has none. */
    prepare();
    sub_entry(2)[11] = 0x26;
    forget_copies();
    CHECK_EQ(open_refusing(1, path, OPEN, RW, sets[3]), OS_OK);
    CHECK_EQ(open_refusing(2, "/disk/SUB/NEW.TXT", REPLACE | CREATE, RW, sets[3]), OS_OK);
    files_cerrar(&fs, P1, hd(2));
    /* The sharing comes first. */
    files_cerrar(&fs, P1, hd(1));
    CHECK_EQ(open_h(1, path, OPEN, RW | GEN_OBJREF_MODE_DENY_WRITE), OS_OK);
    CHECK_EQ(open_refusing(2, path, REPLACE, RW, sets[3]), OS_BUSY);
    files_cerrar(&fs, P1, hd(1));
    /* A value that is not an attribute. */
    CHECK_EQ(open_refusing(1, path, OPEN, RW, FILES_ATTR_ALL + 1u), OS_INVALID_ARGUMENT);
    CHECK_EQ(uses_total(), 0);
    CONSISTENT();
    free(whole);
}

/* ---- I-17: a failed write of the entry leaves the copy of the size and the first cluster in doubt */

static void entry_in_doubt(void)
{
    static const enum fault how[2] = { WRITE_DONE, WRITE_LOST };
    static const char *const path = "/disk/SUB/A.TXT";
    struct files_stat s;
    uint32_t k;

    for (k = 0; k < 2; k++) {
        /* Another user replaces the file, and the write of the entry, the first one, fails. */
        prepare();
        CHECK_EQ(open_h(1, path, OPEN, RW), OS_OK);
        set_fault(how[k], 1);
        CHECK_EQ(open_h(2, path, REPLACE, RW), OS_IO_ERROR);
        set_fault(WRITE_LOST, 0);
        CHECK_EQ(files_stat_handle(&fs, os_procid_index(P1), hd(1), &s), OS_OK);
        CHECK_EQ(s.size, how[k] == WRITE_DONE ? 0 : 5);   /* what the disk has */
        CHECK_EQ(write_all(1, "HOLA"), OS_OK);
        files_cerrar(&fs, P1, hd(1));
        mount_disk();
        CHECK_EQ(files_stat(&fs, path, 15, &s), OS_OK);
        CHECK_EQ(s.size, how[k] == WRITE_DONE ? 4 : 5);   /* the accepted write is on the disk */
        CHECK(memcmp(cluster(sub_entry(2)[26] | (uint32_t)sub_entry(2)[27] << 8), "HOLA", 4) == 0);
    }
    /* One read fails too: the write gives the error or is done, and the disk agrees with the answer. */
    for (k = 1; k <= 4; k++) {
        enum os_status st;

        prepare();
        CHECK_EQ(open_h(1, path, OPEN, RW), OS_OK);
        set_fault(WRITE_DONE, 1);
        CHECK_EQ(open_h(2, path, REPLACE, RW), OS_IO_ERROR);
        set_fault(READ_FAILS, k);
        st = write_all(1, "HOLA");
        CHECK(st == OS_OK || st == OS_IO_ERROR);
        set_fault(WRITE_LOST, 0);
        CHECK_EQ(files_stat(&fs, path, 15, &s), OS_OK);
        CHECK_EQ(s.size, sub_entry(2)[28]);
        CHECK(st != OS_OK || s.size == 4);
        CHECK_EQ(write_all(1, "HOLA"), OS_OK);
        files_cerrar(&fs, P1, hd(1));
    }
    CHECK_EQ(uses_total(), 0);
}

/* ---- extended attributes and long names (Spec SG, 4.6 and 4.7) */

static uint8_t sum_of(const uint8_t *name)
{
    uint8_t s = 0;
    uint32_t i;

    for (i = 0; i < 11; i++)
        s = (uint8_t)((s & 1 ? 0x80 : 0) + (s >> 1) + name[i]);
    return s;
}

static void put_long(uint8_t *d, uint8_t sum)
{
    memset(d, 0xFF, 32);
    d[0] = 0x41;
    d[11] = 0x0F;
    d[12] = 0;
    d[13] = sum;
    put16(d + 26, 0);
}

static void not_whole(void)
{
    uint32_t last = ENTRIES_PER_CLUSTER - 1u, e;

    prepare();
    put16(sub_entry(2) + 0x14, 7);
    CHECK(refused("/disk/SUB/A.TXT", OS_ACCESS_DENIED));   /* extended attributes */
    put16(sub_entry(2) + 0x14, 0);
    /* A file whose entry is the first of the second cluster, with its long name at the end of the first. */
    memcpy(sub_entry(last + 1u), sub_entry(2), 32);
    for (e = 4; e < last; e++)
        sub_entry(e)[0] = 0xE5;
    sub_entry(2)[0] = 0xE5;
    put_long(sub_entry(last), sum_of(sub_entry(last + 1u)));
    forget_copies();
    CHECK(refused("/disk/SUB/A.TXT", OS_ACCESS_DENIED));
    /* Reading and writing do not touch the name. */
    CHECK_EQ(open_h(1, "/disk/SUB/A.TXT", OPEN, RW), OS_OK);
    CHECK_EQ(write_all(1, "HOLA"), OS_OK);
    files_cerrar(&fs, P1, hd(1));
    /* An orphan, whose checksum is of another name, and a long entry that is free: neither refuses. */
    sub_entry(last)[13] ^= 0x55;
    forget_copies();
    disk.writes = 0;
    CHECK_EQ(rm("/disk/SUB/A.TXT"), OS_OK);
    CHECK_EQ(disk.writes, 3);
    prepare();
    memcpy(sub_entry(5), sub_entry(2), 32);
    sub_entry(2)[0] = 0xE5;
    put_long(sub_entry(4), sum_of(sub_entry(5)));
    sub_entry(4)[0] = 0xE5;
    forget_copies();
    CHECK_EQ(rm("/disk/SUB/A.TXT"), OS_OK);
}

/* ---- a failure of the device in each write and in each read (D-334, 15; R2-review, 2.2) */

#define BIG_CLUSTERS 300u   /* from cluster 21 on: their chain is in two sectors of the FAT */

/* Where the removed file is: its entry ends the directory; another entry follows; and its chain also jumps. */
enum place { LAST, FOLLOWED, SCATTERED, PLACES };

static void place_big(enum place where)
{
    uint32_t i;

    prepare();
    CHECK_EQ(open_p(P1, 1, "/disk/SUB/BIG.DAT", CREATE, RW, (uint64_t)BIG_CLUSTERS * CLUSTER_BYTES), OS_OK);
    files_cerrar(&fs, P1, hd(1));
    if (where != LAST) {
        CHECK_EQ(open_p(P1, 1, "/disk/SUB/NEXT.DAT", CREATE, RW, 3u * CLUSTER_BYTES), OS_OK);
        files_cerrar(&fs, P1, hd(1));
    }
    /* 21, 171, 22, 172...: every link goes from one half to the other. */
    for (i = 0; where == SCATTERED && i < BIG_CLUSTERS / 2u; i++) {
        fat_both(21u + i, 21u + BIG_CLUSTERS / 2u + i);
        fat_both(21u + BIG_CLUSTERS / 2u + i, i + 1u < BIG_CLUSTERS / 2u ? 22u + i : 0xFFFFu);
    }
    mount_disk();
    CONSISTENT();
}

/* 1 if the only damage is lost clusters and copies of the FAT that differ. */
static int only_lost(void)
{
    (void)comp_comprobar(disk.d + (uint64_t)BOOT * BLQ_SECTOR, DISK_SECTORS - BOOT, &report);
    if (report.total == report.cuenta[COMP_PERDIDO] + report.cuenta[COMP_COPIAS])
        return 1;
    printf("%s", report.texto);
    return 0;
}

/*
 * After the failure number n: the caller has the error and no identity is
 * kept; the volume has at most lost clusters; the entry is whole or gone; and
 * the volume, mounted again or not, serves another file without damage.
 */
static void after_failure(enum place where, enum fault how, unsigned n, int again)
{
    enum os_status st;
    uint32_t d, gone;

    place_big(where);
    set_fault(how, n);
    CHECK_EQ(rm("/disk/SUB/BIG.DAT"), OS_IO_ERROR);
    set_fault(WRITE_LOST, 0);
    CHECK_EQ(uses_total(), 0);
    CHECK(only_lost());
    gone = sub_entry(4)[0] == (where == LAST ? 0x00 : 0xE5);
    CHECK(gone || memcmp(sub_entry(4), "BIG     DAT", 11) == 0);
    if (how != READ_FAILS)
        CHECK_EQ(gone, n > 1 || how == WRITE_DONE);   /* the entry is the first write */
    if (again)
        mount_disk();
    CHECK_EQ(exists("/disk/SUB/BIG.DAT", &d), gone ? OS_NOT_FOUND : OS_OK);
    CHECK_EQ(open_h(1, "/disk/SUB/NEW.TXT", CREATE, RW), OS_OK);
    /* CORRUPT, and nothing written, where the copies of the FAT differ (D-333). */
    st = write_all(1, "nuevo");
    CHECK(st == OS_OK || (st == OS_CORRUPT && report.cuenta[COMP_COPIAS] != 0));
    files_cerrar(&fs, P1, hd(1));
    if (where != LAST)
        CHECK_EQ(rm("/disk/SUB/NEXT.DAT"), OS_OK);   /* the file after it is whole */
    CHECK(only_lost());
}

static void failure_in_each_access(void)
{
    enum place where;
    unsigned how, n, writes, reads;

    for (where = LAST; where < PLACES; where++) {
        place_big(where);
        set_fault(WRITE_LOST, 0);
        CHECK_EQ(rm("/disk/SUB/BIG.DAT"), OS_OK);
        writes = disk.writes;
        reads = disk.reads;
        CHECK_EQ(writes, where == SCATTERED ? writes : 5);   /* 1 + 2 s */
        CHECK_EQ(sub_entry(4)[0], where == LAST ? 0x00 : 0xE5);
        CONSISTENT();
        for (how = WRITE_LOST; how < FAULTS; how++) {
            for (n = 1; n <= (how == READ_FAILS ? reads : writes); n++) {
                /* The two of them, or one in turn where every link of the chain is a write. */
                if (where != SCATTERED || (n & 1u) == 0)
                    after_failure(where, (enum fault)how, n, 0);
                if (where != SCATTERED || (n & 1u) != 0)
                    after_failure(where, (enum fault)how, n, 1);
            }
        }
        printf("  lugar %d: %u escrituras y %u lecturas, cada una con falla\n", (int)where, writes, reads);
    }
}

/* ---- metadata */

static void metadata(void)
{
    struct files_stat s;
    uint8_t *d;

    prepare();
    d = sub_entry(2);
    CHECK_EQ(stat_of("/disk", &s), OS_OK);
    CHECK(s.attr == GEN_FILES_ATTR_DIRECTORY && s.valid == 0 && s.size == 0 && s.allocated == 0);
    CHECK_EQ(stat_of("/disk/SUB", &s), OS_OK);
    CHECK_EQ(s.attr, GEN_FILES_ATTR_DIRECTORY);
    CHECK_EQ(s.size, 0);
    CHECK_EQ(s.allocated, 0);
    CHECK_EQ(s.valid, GEN_FILES_VALID_WRITTEN);
    CHECK_EQ(stat_of("/disk/SUB/A.TXT", &s), OS_OK);
    CHECK_EQ(s.attr, GEN_FILES_ATTR_ARCHIVE);
    CHECK_EQ(s.size, 5);
    CHECK_EQ(s.allocated, CLUSTER_BYTES);
    CHECK_EQ(s.valid, GEN_FILES_VALID_WRITTEN);
    CHECK_EQ(s.written, 1744891200ull * NS);
    CHECK_EQ(s.created, 0);
    CHECK_EQ(stat_of("/disk/SUB/NADA", &s), OS_NOT_FOUND);
    CHECK_EQ(stat_of("/disk/SUB/A.TXT/", &s), OS_INVALID_ARGUMENT);
    /* Every field; the attributes one by one. */
    d[11] = 0x27;
    d[13] = 199;              /* 1.99 s */
    put16(d + 14, 0xBF7D);    /* 23:59:58 */
    put16(d + 16, 0x285D);    /* 29 February 2000 */
    put16(d + 18, 0x0021);    /* 1 January 1980 */
    put16(d + 22, 0x0001);    /* 00:00:02 */
    put16(d + 24, 0xFF9F);    /* 31 December 2107 */
    forget_copies();
    CHECK_EQ(stat_of("/disk/SUB/A.TXT", &s), OS_OK);
    CHECK_EQ(s.attr, GEN_FILES_ATTR_READ_ONLY | GEN_FILES_ATTR_HIDDEN | GEN_FILES_ATTR_SYSTEM | GEN_FILES_ATTR_ARCHIVE);
    CHECK_EQ(s.valid, GEN_FILES_VALID_CREATED | GEN_FILES_VALID_ACCESSED | GEN_FILES_VALID_WRITTEN);
    CHECK_EQ(s.created, 951868798ull * NS + 1990000000ull);
    CHECK_EQ(s.accessed, 315532800ull * NS);
    CHECK_EQ(s.written, 4354732802ull * NS);
    /* Dates and times that no calendar has: no flag, and the others stay. */
    put16(d + 14, 0xC000);    /* hour 24 */
    put16(d + 18, 0x3C5E);    /* 30 February 2010 */
    put16(d + 24, 0x0000);
    forget_copies();
    CHECK_EQ(stat_of("/disk/SUB/A.TXT", &s), OS_OK);
    CHECK_EQ(s.valid, 0);
    CHECK_EQ(s.created | s.accessed | s.written, 0);
    /* 2100 is not a leap year; 1 March follows the 28th. */
    put16(d + 24, (120u << 9) | (2u << 5) | 29u);
    put16(d + 18, (120u << 9) | (3u << 5) | 1u);
    forget_copies();
    CHECK_EQ(stat_of("/disk/SUB/A.TXT", &s), OS_OK);
    CHECK_EQ(s.valid, GEN_FILES_VALID_ACCESSED);
    CHECK_EQ(s.accessed, 4107542400ull * NS);
    CHECK_EQ(disk.writes, 0);
    CHECK_EQ(uses_total(), 0);
}

static void metadata_of_handle(void)
{
    struct files_stat s, by_path;

    prepare();
    CHECK_EQ(open_h(1, "/disk/SUB/A.TXT", OPEN, W | DREM | DW), OS_OK);
    CHECK_EQ(files_stat_handle(&fs, os_procid_index(P1), hd(1), &s), OS_OK);   /* QUERY, with any access */
    CHECK_EQ(stat_of("/disk/SUB/A.TXT", &by_path), OS_OK);                     /* the users do not refuse it */
    CHECK(memcmp(&s, &by_path, sizeof s) == 0);
    /* A file that grows shows its new size at once (Spec SG, 4.8). */
    CHECK_EQ(files_mover(&fs, os_procid_index(P1), hd(1), 0, 2, &(int64_t){ 0 }), OS_OK);
    CHECK_EQ(write_all(1, "mundo"), OS_OK);
    CHECK_EQ(files_stat_handle(&fs, os_procid_index(P1), hd(1), &s), OS_OK);
    CHECK_EQ(s.size, 10);
    files_cerrar(&fs, P1, hd(1));
    CHECK_EQ(files_stat_handle(&fs, os_procid_index(P1), hd(1), &s), OS_INVALID_HANDLE);
    CHECK_EQ(files_stat_handle(&fs, os_procid_index(P2), hd(1), &s), OS_INVALID_HANDLE);
    CONSISTENT();
}

int main(void)
{
    read_template();
    PRUEBA(remove_free_file);
    PRUEBA(refusals);
    PRUEBA(in_use);
    PRUEBA(removable_in_use);
    PRUEBA(read_only);
    PRUEBA(replace_needs_write);
    PRUEBA(replace_with_condition);
    PRUEBA(entry_in_doubt);
    PRUEBA(not_whole);
    PRUEBA(failure_in_each_access);
    PRUEBA(metadata);
    PRUEBA(metadata_of_handle);
    CHECK_EQ(identity_of("/disk/SUB/A.TXT") != 0 && uses_of(0) == 0, 1);
    free(template_bytes);
    free(disk.d);
    return PRUEBA_FIN();
}
