/*
 * Host tests of the directories of lib/files (Spec SG, R4; D-352, 3, 4, 8 and 9):
 * files.make_dir, files.remove_dir and the rename of a directory; the growth of
 * a full subdirectory; the protected holds of directories and what is above
 * them; the search holds, which follow their directory and end with it; the
 * number and the order of the writes; and a failure of the device in each write,
 * done or not, and in each read, with the host checker after each one.
 */

#include "fat_tree.h"
#include "gen_cspace.h"
#include "os2find.h"

int prueba_fallas;
int prueba_checks;

#define DREM GEN_OBJREF_MODE_DENY_REMOVE
#define HOLD_DIR GEN_FILES_HOLD_DIRECTORY
#define SEARCH GEN_FILES_HOLD_SEARCH
#define LEN(s) (uint32_t)strlen(s)

/* Room for the holds of the personality (Spec SG, 4.4): a current directory for each process in each volume, its
 * searches, and the new hold of a change that still has the old one. */
_Static_assert(FILES_MAX_DIR_HOLDS >= GEN_OS2_MAX_PROCS * (FILES_MAX_VOLUMENES + OS2FIND_HANDLES) + 1u,
               "the holds of directories do not cover every process");
_Static_assert(FILES_MAX_ABIERTOS + FILES_HOLDS + FILES_REQUEST_IDS <= FAT16_IDS_MAX, "identities of the FAT PFS");

static enum os_status mk(const char *p)
{
    return files_make_dir(&fs, p, LEN(p));
}

static enum os_status rmd(const char *p)
{
    return files_remove_dir(&fs, p, LEN(p));
}

static enum os_status mv(const char *a, const char *b)
{
    return files_rename(&fs, a, LEN(a), b, LEN(b));
}

/* The hold of path, 0 if it is refused. */
static uint32_t take(os_procid_t p, const char *path, uint32_t mode)
{
    uint32_t ret = 0;
    uint64_t file = 0, size = 1;
    enum os_status st = files_retener(&fs, p, path, LEN(path), mode, &ret, &file, &size);

    CHECK(st == OS_OK && size == 0 ? ret != 0 : ret == 0);
    return ret;
}

/* The names that the search gives from *cursor, separated by spaces; «!» for a failure. */
static const char *names(os_procid_t p, uint32_t ret, uint32_t *cursor)
{
    static char out[4096];
    struct files_entry e;
    uint32_t end = 0;
    size_t n = 0;

    for (;;) {
        if (files_list_hold(&fs, p, ret, cursor, &e, &end) != OS_OK)
            return "!";
        if (end)
            break;
        n += (size_t)snprintf(out + n, sizeof out - n, "%s%.*s", n ? " " : "", (int)e.name_len, e.name);
    }
    out[n] = 0;
    return out;
}

#define NAMES(p, ret, cursor, expected) CHECK(strcmp(names(p, ret, cursor), expected) == 0)

/* The request, already done with the answer got, was refused with st: nothing written and no use left. */
static int refused(enum os_status got, enum os_status st, unsigned writes, uint32_t uses, int line)
{
    if (got == st && disk.writes == writes && uses_total() == uses)
        return 1;
    printf("  linea %d: %d en lugar de %d, escrituras %u (antes %u), usos %u (antes %u)\n", line, (int)got, (int)st,
           disk.writes, writes, uses_total(), uses);
    return 0;
}

/* The macro reads the counters before the call: the evaluation order of arguments is not defined. */
#define REFUSED(call, st)                                                     \
    do {                                                                      \
        unsigned w_ = disk.writes;                                            \
        uint32_t u_ = uses_total();                                           \
        enum os_status got_ = (call);                                         \
                                                                              \
        CHECK(refused(got_, (st), w_, u_, __LINE__));                         \
    } while (0)

static uint32_t fat_value(uint32_t lba, uint32_t c)
{
    const uint8_t *p = disk.d + (uint64_t)lba * BLQ_SECTOR + c * 2u;

    return p[0] | (uint32_t)p[1] << 8;
}

/* The first free cluster of FAT1. */
static uint32_t free_cluster(void)
{
    uint32_t c = 2;

    while (fat_value(FAT1, c) != 0)
        c++;
    return c;
}

/* Fills the entries of SUB up to the entry `end`, of its 128, with empty files. */
static void fill_sub_to(uint32_t end)
{
    char n[24];
    uint32_t e;

    for (e = 4; e < end; e++) {
        snprintf(n, sizeof n, "F%03u    TXT", (unsigned)e);
        put_entry(sub_entry(e), n, 0x20, 0, 0);
    }
    forget_copies();
}

static void fill_sub(void)
{
    fill_sub_to(128);
}

/* 1 if the only damage is lost clusters and copies of the FAT that differ. */
static int only_lost(void)
{
    comp_comprobar(disk.d + (uint64_t)BOOT * BLQ_SECTOR, DISK_SECTORS - BOOT, &report);
    if (report.total == report.cuenta[COMP_PERDIDO] + report.cuenta[COMP_COPIAS])
        return 1;
    printf("%s", report.texto);
    return 0;
}

/* ---- make_dir */

static void make_directory(void)
{
    uint64_t before = 0, after = 0;
    uint32_t c, d = 0, i, e;
    uint8_t *k;

    prepare();
    c = free_cluster();
    memset(cluster(c), 0xAA, CLUSTER_BYTES);   /* what an old file left */
    e = first_free_root_entry();
    CHECK_EQ(pfs.libre(pfs.ctx, &before), OS_OK);
    CHECK_EQ(mk("/disk/new"), OS_OK);
    CHECK_EQ(disk.writes, 4u + 3u + 1u);       /* the cluster, FAT1, FAT2 and the entry, and the end mark (Spec SG, 6) */
    CHECK(memcmp(root_entry(e), "NEW        \x10", 12) == 0);
    CHECK_EQ(root_entry(e)[26] | root_entry(e)[27] << 8, c);
    k = root_entry(e);
    CHECK(k[22] == 0 && k[23] == 0 && k[24] == 0x21 && k[25] == 0);   /* D-325 */
    CHECK(k[12] == 0 && k[13] == 0 && k[20] == 0 && k[21] == 0 && k[28] == 0);
    k = cluster(c);
    CHECK(memcmp(k, ".          \x10", 12) == 0 && memcmp(k + 32, "..         \x10", 12) == 0);
    CHECK(k[26] == (c & 0xFF) && k[27] == c >> 8 && k[58] == 0 && k[59] == 0);
    for (i = 64; i < CLUSTER_BYTES && k[i] == 0; i++)
        ;
    CHECK_EQ(i, CLUSTER_BYTES);
    CHECK_EQ(fat_value(FAT1, c), 0xFFFF);
    CHECK_EQ(fat_value(FAT2, c), 0xFFFF);
    CHECK_EQ(pfs.libre(pfs.ctx, &after), OS_OK);
    CHECK_EQ(before - after, CLUSTER_BYTES);
    CHECK_EQ(uses_total(), 0);
    CONSISTENT();
    /* Inside another one: «..» is the first cluster of its parent. */
    CHECK_EQ(mk("/disk/NEW/A"), OS_OK);
    CHECK_EQ(mk("/disk/NEW/A/B"), OS_OK);
    CHECK_EQ(cluster(c + 1)[58] | cluster(c + 1)[59] << 8, c);
    CHECK_EQ(exists("/disk/NEW/A/B", &d), OS_OK);
    CHECK_EQ(d, 1);
    CHECK_EQ(open_h(1, "/disk/NEW/A/B/F.TXT", CREATE, RW), OS_OK);
    CHECK_EQ(write_all(1, "text"), OS_OK);
    files_cerrar(&fs, P1, hd(1));
    CHECK_EQ(uses_total(), 0);
    CONSISTENT();
}

static void make_refusals(void)
{
    char longest[FILES_RUTA_MAX + 2];
    uint32_t e, c;

    prepare();
    REFUSED(mk("/disk"), OS_ALREADY_EXISTS);
    REFUSED(mk("/disk/SUB"), OS_ALREADY_EXISTS);
    REFUSED(mk("/disk/sub/a.txt"), OS_ALREADY_EXISTS);
    REFUSED(mk("/disk/NADA/X"), OS_PATH_NOT_FOUND);
    REFUSED(mk("/disk/H9A.TXT/X"), OS_PATH_NOT_FOUND);
    REFUSED(mk("/nada/X"), OS_NO_VOLUME);
    REFUSED(mk("/disk/X/"), OS_INVALID_ARGUMENT);
    REFUSED(mk(""), OS_INVALID_ARGUMENT);
    REFUSED(mk("/disk/A+B"), OS_INVALID_NAME);
    REFUSED(mk("/disk/NINECHARS"), OS_NAME_RANGE);
    REFUSED(mk("/disk/EA DATA. SF"), OS_BUSY);
    memset(longest, 'a', sizeof longest);
    REFUSED(files_make_dir(&fs, longest, sizeof longest), OS_INVALID_ARGUMENT);
    /* A full root cannot grow, and a full volume has no cluster. */
    for (e = first_free_root_entry(); e < 512; e++) {
        char n[12];

        snprintf(n, sizeof n, "R%03u    TXT", (unsigned)e);
        put_entry(root_entry(e), n, 0x20, 0, 0);
    }
    forget_copies();
    REFUSED(mk("/disk/X"), OS_DIRECTORY_FULL);
    fat.free_known = 0;
    for (c = 2; c < fat.clusters + 2u; c++) {
        if (fat_value(FAT1, c) == 0)
            fat_both(c, 0xFFF7);
    }
    REFUSED(mk("/disk/SUB/X"), OS_NO_MEMORY);
    CHECK_EQ(open_h(1, "/disk/SUB/X", CREATE, RW), OS_OK);   /* an empty file takes no space */
    files_cerrar(&fs, P1, hd(1));
    /* A full subdirectory: with no cluster, and with one only for its growth. */
    prepare();
    fill_sub();
    c = free_cluster();
    for (e = c + 1; e < fat.clusters + 2u; e++) {
        if (fat_value(FAT1, e) == 0)
            fat_both(e, 0xFFF7);
    }
    forget_copies();
    REFUSED(mk("/disk/SUB/X"), OS_NO_MEMORY);
    CHECK_EQ(open_h(1, "/disk/SUB/X", CREATE, RW), OS_OK);
    files_cerrar(&fs, P1, hd(1));
    CHECK_EQ(fat_value(FAT1, 18), c);
    REFUSED(mk("/disk/SUB/Y"), OS_NO_MEMORY);
}

/* ---- the growth of a full subdirectory (4.6; D-352, 9) */

static void grow_directory(void)
{
    uint32_t c, d, k, n;

    prepare();
    fill_sub();
    c = free_cluster();
    memset(cluster(c), 0xAA, CLUSTER_BYTES);
    disk.writes = 0;
    CHECK_EQ(open_h(1, "/disk/SUB/NEW.TXT", CREATE, RW), OS_OK);
    CHECK_EQ(disk.writes, 4u + 2u + 2u);   /* the cluster, FAT1, FAT2, the end mark and the entry */
    files_cerrar(&fs, P1, hd(1));
    CHECK_EQ(fat_value(FAT1, 18), c);
    CHECK_EQ(fat_value(FAT2, 18), c);
    CHECK_EQ(fat_value(FAT1, c), 0xFFFF);
    CHECK(memcmp(cluster(c), "NEW     TXT", 11) == 0);
    for (k = 32; k < CLUSTER_BYTES && cluster(c)[k] == 0; k++)
        ;
    CHECK_EQ(k, CLUSTER_BYTES);
    CONSISTENT();
    /* The next entry needs no growth. */
    disk.writes = 0;
    CHECK_EQ(mk("/disk/SUB/D"), OS_OK);
    CHECK_EQ(disk.writes, 4u + 3u + 1u);
    CHECK_EQ(exists("/disk/SUB/D", &d), OS_OK);
    CONSISTENT();
    /* A directory made in a full one takes two clusters. */
    prepare();
    fill_sub();
    disk.writes = 0;
    CHECK_EQ(mk("/disk/SUB/D"), OS_OK);
    CHECK_EQ(disk.writes, 4u + 2u + 4u + 3u + 1u);
    CHECK_EQ(mk("/disk/SUB/D/E"), OS_OK);
    CONSISTENT();
    CHECK_EQ(uses_total(), 0);
    /* Up to 65 536 entries: 1024 clusters of 64. */
    prepare();
    for (k = 0, c = 18; k < 1022; k++, c = n) {
        n = free_cluster();
        fat_both(c, n);
        fat_both(n, 0xFFFF);
        for (d = 0; d < ENTRIES_PER_CLUSTER; d++)
            put_entry(cluster(n) + d * 32u, "X       TXT", 0x20, 0, 0);
    }
    fill_sub();
    REFUSED(mk("/disk/SUB/D"), OS_DIRECTORY_FULL);
    REFUSED(open_h(1, "/disk/SUB/D", CREATE, RW), OS_DIRECTORY_FULL);
}

/*
 * The new entry is the last one of a cluster (review of R4, 2.1). The next cluster of the
 * directory comes from the FAT, whose buffer the count of the free clusters also uses: SUB has a
 * third cluster or not, the count is known or not, and the last sector of the FAT, the one that
 * the count leaves in the buffer, has the chain of a file at the place of cluster 18.
 */
static void last_entry_of_a_cluster(void)
{
    uint32_t known, third, file, next, victim = 3000, tail, d = 0, k;
    uint64_t space = 0;

    for (known = 0; known < 2; known++) {
        for (third = 0; third < 2; third++) {
            for (file = 0; file < 2; file++) {
                prepare();
                fill_sub_to(127);
                tail = (fat.clusters + 1u) / 256u * 256u + 18u;
                CHECK(tail < fat.clusters + 2u && fat_value(FAT1, tail) == 0 && fat_value(FAT1, victim) == 0);
                fat_both(tail, victim);
                fat_both(victim, 0xFFFF);
                put_entry(root_entry(first_free_root_entry()), "TAIL    BIN", 0x20, tail, 2u * CLUSTER_BYTES);
                memset(cluster(tail), 'T', CLUSTER_BYTES);
                memset(cluster(victim), 'V', CLUSTER_BYTES);
                next = 3001;
                if (third) {
                    fat_both(18, next);
                    fat_both(next, 0xFFFF);
                    memset(cluster(next), 0, CLUSTER_BYTES);
                    memset(cluster(next) + 32, 0xAA, 32);   /* a residual entry after the end */
                }
                mount_disk();
                if (known)
                    CHECK_EQ(pfs.libre(pfs.ctx, &space), OS_OK);
                CHECK_EQ(fat.free_known, known);
                disk.writes = 0;
                if (file) {
                    CHECK_EQ(open_h(1, "/disk/SUB/NEW", CREATE, RW), OS_OK);
                    files_cerrar(&fs, P1, hd(1));
                } else {
                    CHECK_EQ(mk("/disk/SUB/NEW"), OS_OK);
                }
                CHECK_EQ(disk.writes, (file ? 1u : 4u + 3u) + third);   /* the end mark only with a next entry */
                CHECK_EQ(exists("/disk/SUB/NEW", &d), OS_OK);
                CHECK(memcmp(sub_entry(127), "NEW        ", 11) == 0);
                for (k = 0; k < CLUSTER_BYTES && cluster(victim)[k] == 'V' && cluster(tail)[k] == 'T';)
                    k++;
                CHECK_EQ(k, CLUSTER_BYTES);
                CONSISTENT();
                CHECK_EQ(uses_total(), 0);
            }
        }
    }
}

/* Leaves n free clusters in the volume. */
static void leave_free(uint32_t n)
{
    uint32_t c;

    for (c = 2; c < fat.clusters + 2u; c++) {
        if (fat_value(FAT1, c) != 0)
            continue;
        if (n > 0)
            n--;
        else
            fat_both(c, 0xFFF7);
    }
    forget_copies();
    fat.free_known = 0;
}

/*
 * A directory never takes the space that a write in progress reserved (D-255, 3; review of R4,
 * 2.2). The write has two parts of one cluster; the other process asks between them.
 */
static void directory_and_reservations(void)
{
    static const struct {
        int full, file;
        uint32_t takes;    /* clusters of the request */
    } cases[] = { { 0, 0, 1 }, { 1, 0, 2 }, { 1, 1, 1 } };
    static uint8_t data[CLUSTER_BYTES];
    uint32_t k, spare, writes;
    uint64_t n;

    memset(data, 'D', sizeof data);
    for (k = 0; k < sizeof cases / sizeof cases[0]; k++) {
        for (spare = 0; spare <= cases[k].takes; spare++) {
            enum os_status want = spare == cases[k].takes ? OS_OK : OS_NO_MEMORY, st;

            prepare();
            if (cases[k].full)
                fill_sub();
            leave_free(2 + spare);
            CHECK_EQ(open_h(1, "/disk/W.TXT", CREATE, RW), OS_OK);
            CHECK_EQ(files_escribir(&fs, os_procid_index(P1), 0, hd(1), data, sizeof data, 2 * sizeof data, 0, &n), OS_OK);
            writes = disk.writes;
            if (cases[k].file) {
                st = open_p(P2, 2, "/disk/SUB/NEW", CREATE, RW, 0);
                files_cerrar(&fs, P2, hd(2));
            } else {
                st = mk("/disk/SUB/NEW");
            }
            CHECK_EQ(st, want);
            CHECK(want == OS_OK || disk.writes == writes);
            CHECK_EQ(files_escribir(&fs, os_procid_index(P1), 0, hd(1), data, sizeof data, 2 * sizeof data, sizeof data,
                                    &n), OS_OK);
            CHECK_EQ(n, sizeof data);
            files_cerrar(&fs, P1, hd(1));
            CHECK_EQ(uses_total(), 0);
        }
    }
    /* A file made with a size in a full directory: with no room for both, nothing is written. */
    for (spare = 0; spare < 2; spare++) {
        prepare();
        fill_sub();
        leave_free(2 + spare);
        disk.writes = 0;
        CHECK_EQ(open_p(P1, 1, "/disk/SUB/NEW", CREATE, RW, 2 * CLUSTER_BYTES), spare ? OS_OK : OS_NO_MEMORY);
        CHECK(spare || disk.writes == 0);
        files_cerrar(&fs, P1, hd(1));
        CHECK_EQ(uses_total(), 0);
    }
}

/*
 * I-20 (Spec H10SH, 5; D-355, 8): a new file in a full subdirectory gives DIRECTORY_FULL when
 * no cluster is free, with the count of the free ones known or not. The other rows stay
 * NO_MEMORY: a directory, a file with a size, and free clusters promised to a write (which
 * directory_and_reservations also covers). Nothing is written.
 */
static void full_subdirectory_without_space(void)
{
    static const uint64_t sizes[] = { 1, 2048, 2049, 65536, 0xFFFFFFFFu };
    static uint8_t data[CLUSTER_BYTES];
    uint32_t known, i;
    uint64_t n = 0;
    enum os_status st;

    for (known = 0; known < 2; known++) {
        prepare();
        fill_sub();
        leave_free(0);
        if (known)
            CHECK_EQ(pfs.libre(pfs.ctx, &n), OS_OK);
        CHECK_EQ(fat.free_known, known);
        REFUSED(open_h(1, "/disk/SUB/NEW", CREATE, RW), OS_DIRECTORY_FULL);
        REFUSED(open_h(1, "/disk/SUB/NEW", CREATE, RW), OS_DIRECTORY_FULL);   /* and again */
        /* With any size, and a directory: the sizes of H10CB.EXE in ArcaOS (H10SH R3, CB1.TXT). */
        for (i = 0; i < sizeof sizes / sizeof sizes[0]; i++)
            REFUSED(open_p(P1, 1, "/disk/SUB/NEW", CREATE, RW, sizes[i]), OS_DIRECTORY_FULL);
        REFUSED(mk("/disk/SUB/NEW"), OS_DIRECTORY_FULL);
        REFUSED(open_h(1, "/disk/SUB/NEW", OPEN, RW), OS_NOT_FOUND);
        /* The root has entries: what is missing there is the space of the data. */
        for (i = 0; i < sizeof sizes / sizeof sizes[0]; i++)
            REFUSED(open_p(P1, 1, "/disk/NEW", CREATE, RW, sizes[i]), OS_NO_MEMORY);
        REFUSED(mk("/disk/NEW"), OS_NO_MEMORY);
        CHECK_EQ(open_h(1, "/disk/NEW", CREATE, RW), OS_OK);   /* the root has entries */
        files_cerrar(&fs, P1, hd(1));
        /* A removed entry is a place again. */
        CHECK_EQ(files_remove(&fs, "/disk/SUB/F010.TXT", 18), OS_OK);
        REFUSED(open_p(P1, 1, "/disk/SUB/NEW", CREATE, RW, 1), OS_NO_MEMORY);
        REFUSED(mk("/disk/SUB/NEW"), OS_NO_MEMORY);
        CHECK_EQ(open_h(1, "/disk/SUB/NEW", CREATE, RW), OS_OK);
        files_cerrar(&fs, P1, hd(1));
        CHECK_EQ(uses_total(), 0);
    }
    /* The only free cluster is promised to a write; when the write has it, none is free. */
    prepare();
    fill_sub();
    leave_free(2);
    CHECK_EQ(open_h(1, "/disk/W.TXT", CREATE, RW), OS_OK);
    CHECK_EQ(files_escribir(&fs, os_procid_index(P1), 0, hd(1), data, sizeof data, 2 * sizeof data, 0, &n), OS_OK);
    REFUSED(open_p(P2, 2, "/disk/SUB/NEW", CREATE, RW, 0), OS_NO_MEMORY);
    REFUSED(open_p(P2, 2, "/disk/SUB/NEW", CREATE, RW, 1), OS_NO_MEMORY);
    REFUSED(mk("/disk/SUB/NEW"), OS_NO_MEMORY);
    CHECK_EQ(files_escribir(&fs, os_procid_index(P1), 0, hd(1), data, sizeof data, 2 * sizeof data, sizeof data, &n),
             OS_OK);
    REFUSED(open_p(P2, 2, "/disk/SUB/NEW", CREATE, RW, 0), OS_DIRECTORY_FULL);
    REFUSED(open_p(P2, 2, "/disk/SUB/NEW", CREATE, RW, 1), OS_DIRECTORY_FULL);
    REFUSED(mk("/disk/SUB/NEW"), OS_DIRECTORY_FULL);
    files_cerrar(&fs, P1, hd(1));
    CHECK_EQ(uses_total(), 0);
    /* One free cluster, not enough for the directory and the data: nothing is written. */
    prepare();
    fill_sub();
    leave_free(1);
    REFUSED(open_p(P1, 1, "/disk/SUB/NEW", CREATE, RW, 1), OS_NO_MEMORY);
    REFUSED(open_p(P1, 1, "/disk/SUB/NEW", CREATE, RW, 65536), OS_NO_MEMORY);
    REFUSED(mk("/disk/SUB/NEW"), OS_NO_MEMORY);
    /* A read that fails is its own status, and neither of the two answers of space. */
    for (i = 1, st = OS_IO_ERROR; st == OS_IO_ERROR; i++) {
        prepare();
        fill_sub();
        leave_free(0);
        set_fault(READ_FAILS, i);
        st = open_p(P1, 1, "/disk/SUB/NEW", CREATE, RW, 1);
        set_fault(WRITE_LOST, 0);
        CHECK(st == OS_IO_ERROR || st == OS_DIRECTORY_FULL);
        CHECK_EQ(uses_total(), 0);
    }
    CHECK(i > 3);
}

/* The two FAT sectors of the old last cluster and of the new one: the end mark is written before the link. */
static void grow_two_fat_sectors(void)
{
    uint32_t c;

    prepare();
    fill_sub();
    for (c = 2; c < 256; c++) {
        if (fat_value(FAT1, c) == 0)
            fat_both(c, 0xFFF7);
    }
    c = free_cluster();
    CHECK(c >= 256);
    forget_copies();
    set_fault(WRITE_LOST, 6);   /* four of data, the end mark, and the link */
    CHECK_EQ(open_h(1, "/disk/SUB/NEW.TXT", CREATE, RW), OS_IO_ERROR);
    set_fault(WRITE_LOST, 0);
    CHECK_EQ(fat_value(FAT1, c), 0xFFFF);
    CHECK_EQ(fat_value(FAT1, 18), 0xFFFF);
    CHECK_EQ(open_h(1, "/disk/SUB/NEW.TXT", CREATE, RW), OS_OK);   /* with the next cluster: the lost one stays so */
    files_cerrar(&fs, P1, hd(1));
    CHECK_EQ(fat_value(FAT1, 18), c + 1);
    CHECK_EQ(uses_total(), 0);
}

/* ---- remove_dir */

static void remove_directory(void)
{
    uint64_t before = 0, after = 0;
    uint32_t d;

    prepare();
    CHECK_EQ(pfs.libre(pfs.ctx, &before), OS_OK);
    sub_entry(3)[11] = 0x11;   /* the read-only attribute does not refuse it [OBS R1, d.readonly] */
    forget_copies();
    CHECK_EQ(rmd("/disk/sub/inner"), OS_OK);
    CHECK_EQ(disk.writes, 3);                    /* 1 + 2 s (Spec SG, 6) */
    CHECK_EQ(exists("/disk/SUB/INNER", &d), OS_NOT_FOUND);
    CHECK_EQ(fat_value(FAT1, 20), 0);
    CHECK_EQ(fat_value(FAT2, 20), 0);
    CHECK_EQ(pfs.libre(pfs.ctx, &after), OS_OK);
    CHECK_EQ(after - before, CLUSTER_BYTES);
    CONSISTENT();
    /* Its cluster serves a new one. */
    CHECK_EQ(mk("/disk/SUB/OTHER"), OS_OK);
    CONSISTENT();
    REFUSED(rmd("/disk/SUB"), OS_NOT_EMPTY);
    CHECK_EQ(rmd("/disk/SUB/OTHER"), OS_OK);
    REFUSED(rmd("/disk/SUB"), OS_NOT_EMPTY);     /* A.TXT */
    CHECK_EQ(files_remove(&fs, "/disk/SUB/A.TXT", 15), OS_OK);
    disk.writes = 0;
    CHECK_EQ(rmd("/disk/SUB"), OS_OK);           /* two clusters */
    CHECK_EQ(disk.writes, 3);
    CHECK_EQ(fat_value(FAT1, 17) | fat_value(FAT1, 18), 0);
    CHECK_EQ(uses_total(), 0);
    CONSISTENT();
}

static uint8_t sum_of(const uint8_t *name)
{
    uint8_t s = 0;
    uint32_t i;

    for (i = 0; i < 11; i++)
        s = (uint8_t)((s & 1 ? 0x80 : 0) + (s >> 1) + name[i]);
    return s;
}

static void put_long_name(uint8_t *d, uint8_t sum)
{
    memset(d, 0xFF, 32);
    d[0] = 0x41;
    d[11] = 0x0F;
    d[12] = 0;
    d[13] = sum;
    put16(d + 26, 0);
}

static void remove_refusals(void)
{
    uint8_t *in;

    prepare();
    in = cluster(20) + 64;   /* the first entry of INNER after «.» and «..» */
    REFUSED(rmd("/disk"), OS_ACCESS_DENIED);
    REFUSED(rmd("/disk/H9A.TXT"), OS_ACCESS_DENIED);
    REFUSED(rmd("/disk/SUB/NADA"), OS_NOT_FOUND);
    REFUSED(rmd("/disk/NADA/X"), OS_PATH_NOT_FOUND);
    REFUSED(rmd("/nada/X"), OS_NO_VOLUME);
    REFUSED(rmd(""), OS_INVALID_ARGUMENT);
    REFUSED(rmd("/disk/EA DATA. SF"), OS_BUSY);
    /* What it holds: an entry of any kind; a removed one does not count. */
    put_entry(in, "H       TXT", 0x26, 0, 0);
    forget_copies();
    REFUSED(rmd("/disk/SUB/INNER"), OS_NOT_EMPTY);
    in[0] = 0xE5;
    memcpy(in + 32, in, 32);
    memcpy(in + 32, "..      ", 8);   /* not one of the first two entries */
    in[32 + 11] = 0x10;
    in[32 + 26] = 21;
    forget_copies();
    REFUSED(rmd("/disk/SUB/INNER"), OS_NOT_EMPTY);
    /* What no enumeration shows (4.7): a long name, orphan or not, and a volume label. */
    memset(in + 32, 0, 32);
    put_long_name(in + 32, 0x55);
    forget_copies();
    REFUSED(rmd("/disk/SUB/INNER"), OS_ACCESS_DENIED);
    put_entry(in + 32, "LABEL      ", 0x08, 0, 0);
    forget_copies();
    REFUSED(rmd("/disk/SUB/INNER"), OS_ACCESS_DENIED);
    memset(in, 0, 64);
    /* The entry of the directory: extended attributes, or a long name; in a rename too. */
    put16(sub_entry(3) + 0x14, 7);
    forget_copies();
    REFUSED(rmd("/disk/SUB/INNER"), OS_ACCESS_DENIED);
    REFUSED(mv("/disk/SUB/INNER", "/disk/SUB/X"), OS_ACCESS_DENIED);
    put16(sub_entry(3) + 0x14, 0);
    memcpy(sub_entry(5), sub_entry(3), 32);
    sub_entry(3)[0] = 0xE5;
    put_long_name(sub_entry(4), sum_of(sub_entry(5)));
    forget_copies();
    REFUSED(rmd("/disk/SUB/INNER"), OS_ACCESS_DENIED);
    REFUSED(mv("/disk/SUB/INNER", "/disk/SUB/X"), OS_ACCESS_DENIED);
    /* A chain that is not whole, or copies that differ: nothing is written. */
    prepare();
    fat_both(20, 21);
    REFUSED(rmd("/disk/SUB/INNER"), OS_CORRUPT);
    fat_both(20, 20);
    forget_copies();
    REFUSED(rmd("/disk/SUB/INNER"), OS_CORRUPT);
    fat_both(20, 0xFFFF);
    put16(disk.d + FAT2 * BLQ_SECTOR + 40, 0);
    forget_copies();
    REFUSED(rmd("/disk/SUB/INNER"), OS_CORRUPT);
}

/* ---- rename of a directory */

static void rename_directory(void)
{
    uint8_t before[32];
    uint32_t d;

    prepare();
    CHECK_EQ(mk("/disk/SUB/INNER/DEEP"), OS_OK);
    sub_entry(3)[11] = 0x13;
    forget_copies();
    memcpy(before, sub_entry(3), 32);
    disk.writes = 0;
    CHECK_EQ(mv("/disk/sub/inner", "/disk/SUB/moved"), OS_OK);
    CHECK_EQ(disk.writes, 1);
    CHECK(memcmp(sub_entry(3), "MOVED      ", 11) == 0 && memcmp(sub_entry(3) + 11, before + 11, 21) == 0);
    CHECK_EQ(exists("/disk/SUB/MOVED/DEEP", &d), OS_OK);
    CHECK_EQ(exists("/disk/SUB/INNER", &d), OS_NOT_FOUND);
    REFUSED(mv("/disk/SUB/MOVED", "/disk/sub/moved"), OS_OK);
    REFUSED(mv("/disk/SUB/MOVED", "/disk/SUB/A.TXT"), OS_ALREADY_EXISTS);
    REFUSED(mv("/disk/SUB/A.TXT", "/disk/SUB/MOVED"), OS_ALREADY_EXISTS);
    /* Into itself, at any depth; another directory is of R3b. */
    REFUSED(mv("/disk/SUB", "/disk/SUB/X"), OS_INVALID_REQUEST);
    REFUSED(mv("/disk/SUB", "/disk/SUB/MOVED/DEEP/X"), OS_INVALID_REQUEST);
    REFUSED(mv("/disk/SUB/MOVED", "/disk/SUB/MOVED/DEEP/X"), OS_INVALID_REQUEST);
    REFUSED(mv("/disk/SUB/MOVED", "/disk/X"), OS_NOT_SUPPORTED);
    REFUSED(mv("/disk/SUB/A.TXT", "/disk/SUB/MOVED/A.TXT"), OS_NOT_SUPPORTED);
    REFUSED(mv("/disk/SUB/NADA", "/disk/X"), OS_NOT_SUPPORTED);
    CONSISTENT();
}

/* ---- protected holds (4.4) */

static void protected_holds(void)
{
    uint32_t h, h2, end = 0, cur = 0, k, d;
    uint64_t n;
    struct files_entry e;
    uint8_t b[4];

    prepare();
    CHECK_EQ(mk("/disk/SUB/INNER/DEEP"), OS_OK);
    CHECK_EQ(mk("/disk/SUB/INNER2"), OS_OK);
    disk.writes = 0;
    h = take(P1, "/disk/SUB/INNER/DEEP", HOLD_DIR);
    REFUSED(rmd("/disk/SUB/INNER/DEEP"), OS_BUSY);
    REFUSED(mv("/disk/SUB/INNER/DEEP", "/disk/SUB/INNER/X"), OS_BUSY);
    REFUSED(mv("/disk/SUB/INNER", "/disk/SUB/X"), OS_BUSY);
    REFUSED(mv("/disk/SUB", "/disk/X"), OS_BUSY);
    REFUSED(rmd("/disk/SUB/INNER"), OS_NOT_EMPTY);
    CHECK_EQ(mv("/disk/SUB/INNER2", "/disk/SUB/INNER3"), OS_OK);   /* beside it */
    CHECK_EQ(files_set_stat(&fs, "/disk/SUB/INNER/DEEP", 20, W | DW | GEN_OBJREF_MODE_DENY_READ,
                            GEN_FILES_SET_ATTRIBUTES, &(struct files_stat){ .attr = 2 }), OS_OK);   /* no access is held */
    /* It is no search and no file. */
    CHECK_EQ(files_list_hold(&fs, P1, h, &cur, &e, &end), OS_ACCESS_DENIED);
    CHECK_EQ(files_leer_retenido(&fs, P1, h, 0, b, 4, &n), OS_ACCESS_DENIED);
    /* Two holds: the last one that goes frees it. Only its process releases one, once. */
    h2 = take(P2, "/disk/sub/inner/deep", HOLD_DIR);
    CHECK_EQ(files_release(&fs, P1, h2), OS_NOT_FOUND);
    CHECK_EQ(files_release(&fs, P1, h), OS_OK);
    CHECK_EQ(files_release(&fs, P1, h), OS_NOT_FOUND);
    CHECK_EQ(files_release(&fs, P1, 0), OS_NOT_FOUND);
    CHECK_EQ(files_release(&fs, P1, 0xFFFFu), OS_NOT_FOUND);
    REFUSED(mv("/disk/SUB", "/disk/X"), OS_BUSY);
    files_fin_proceso(&fs, P2);
    CHECK_EQ(uses_total(), 0);
    CHECK_EQ(rmd("/disk/SUB/INNER/DEEP"), OS_OK);
    /* An open file with the flag protects what is above it; without it, it follows the rename. */
    CHECK_EQ(open_h(1, "/disk/SUB/A.TXT", OPEN, RW | DREM), OS_OK);
    REFUSED(mv("/disk/SUB", "/disk/X"), OS_BUSY);
    CHECK_EQ(mv("/disk/SUB/INNER", "/disk/SUB/INNER4"), OS_OK);
    files_cerrar(&fs, P1, hd(1));
    CHECK_EQ(open_h(1, "/disk/SUB/A.TXT", OPEN, RW), OS_OK);
    CHECK_EQ(mv("/disk/SUB", "/disk/TOP"), OS_OK);
    CHECK_EQ(write_all(1, "HOLA"), OS_OK);
    files_cerrar(&fs, P1, hd(1));
    /* A file is no directory, and a mode of files does not hold one. */
    REFUSED(hold(P1, "/disk/TOP/A.TXT", HOLD_DIR), OS_PATH_NOT_FOUND);
    REFUSED(hold(P1, "/disk/TOP/NADA", SEARCH), OS_PATH_NOT_FOUND);
    REFUSED(hold(P1, "/disk/TOP", R | DW | DREM), OS_ACCESS_DENIED);
    REFUSED(hold(P1, "/disk/TOP", HOLD_DIR | SEARCH), OS_INVALID_ARGUMENT);
    REFUSED(hold(P1, "/disk/TOP", HOLD_DIR | R), OS_INVALID_ARGUMENT);
    /* The two parts of the table: files do not take the room of the directories, nor the reverse. */
    for (k = 0; k < FILES_MAX_DIR_HOLDS; k++)
        CHECK_EQ(hold(P1, "/disk/TOP", k % 2 ? HOLD_DIR : SEARCH), OS_OK);
    REFUSED(hold(P1, "/disk/TOP", SEARCH), OS_QUOTA_EXCEEDED);
    for (k = 0; k < FILES_MAX_RETENCIONES; k++)
        CHECK_EQ(hold(P2, "/disk/TOP/A.TXT", R), OS_OK);
    REFUSED(hold(P2, "/disk/TOP/A.TXT", R), OS_QUOTA_EXCEEDED);
    files_fin_proceso(&fs, P1);
    files_fin_proceso(&fs, P2);
    CHECK_EQ(uses_total(), 0);
    CHECK_EQ(exists("/disk/TOP", &d), OS_OK);
    CONSISTENT();
}

/* A damaged volume: the walk to the root ends, and the rename is refused (4.4). */
static void damaged_parents(void)
{
    uint32_t c;

    prepare();
    CHECK_EQ(mk("/disk/SUB/INNER/DEEP"), OS_OK);
    CHECK_EQ(mk("/disk/OTHER"), OS_OK);
    CHECK(take(P1, "/disk/SUB/INNER/DEEP", HOLD_DIR) != 0);
    CHECK_EQ(mv("/disk/OTHER", "/disk/OTHER2"), OS_OK);
    c = 20;   /* INNER */
    put16(cluster(c) + 58, c);          /* «..» of itself: its own entry is not there */
    forget_copies();
    REFUSED(mv("/disk/OTHER2", "/disk/X"), OS_CORRUPT);
    put_entry(cluster(c) + 96, "LOOP       ", 0x10, c, 0);   /* a loop of parents */
    forget_copies();
    REFUSED(mv("/disk/OTHER2", "/disk/X"), OS_CORRUPT);
    put16(cluster(c) + 58, 1);
    forget_copies();
    REFUSED(mv("/disk/OTHER2", "/disk/X"), OS_CORRUPT);
    put16(cluster(c) + 58, 0xFFF0);
    forget_copies();
    REFUSED(mv("/disk/OTHER2", "/disk/X"), OS_CORRUPT);
    cluster(c)[32] = 'X';
    forget_copies();
    REFUSED(mv("/disk/OTHER2", "/disk/X"), OS_CORRUPT);
    files_fin_proceso(&fs, P1);
    CHECK_EQ(mv("/disk/OTHER2", "/disk/X"), OS_OK);
    CHECK_EQ(uses_total(), 0);
}

/* ---- searches (4.5) */

static void search_follows_its_directory(void)
{
    uint32_t h, cur = 0, end = 0, root, rc = 0;
    struct files_entry e;

    prepare();
    h = take(P1, "/disk/SUB", SEARCH);
    CHECK_EQ(files_list_hold(&fs, P1, h, &cur, &e, &end), OS_OK);
    CHECK_EQ(files_list_hold(&fs, P1, h, &cur, &e, &end), OS_OK);
    /* It protects nothing; another directory takes the name and its files are not seen. */
    CHECK_EQ(mv("/disk/SUB", "/disk/MOVED"), OS_OK);
    CHECK_EQ(mk("/disk/SUB"), OS_OK);
    CHECK_EQ(mk("/disk/SUB/WRONG"), OS_OK);
    NAMES(P1, h, &cur, "A.TXT INNER");
    CHECK_EQ(files_list_hold(&fs, P2, h, &cur, &e, &end), OS_NOT_FOUND);
    /* The root is searched too, and is never removed. */
    root = take(P1, "/disk", SEARCH);
    CHECK(strstr(names(P1, root, &rc), "MOVED") != NULL);
    CHECK_EQ(files_release(&fs, P1, root), OS_OK);
    CHECK_EQ(files_release(&fs, P1, h), OS_OK);
    CHECK_EQ(files_list_hold(&fs, P1, h, &cur, &e, &end), OS_NOT_FOUND);
    CHECK_EQ(uses_total(), 0);
    CONSISTENT();
}

/* Removed and made again with the same name, in the same entry and the same cluster. */
static void search_ends_with_its_directory(void)
{
    uint32_t h, h2, other, cur = 0, cur2 = 0, cur3 = 0, clus, again;

    prepare();
    CHECK_EQ(mk("/disk/SUB/D"), OS_OK);
    clus = sub_entry(4)[26] | (uint32_t)sub_entry(4)[27] << 8;
    h = take(P1, "/disk/SUB/D", SEARCH);
    h2 = take(P2, "/disk/SUB/D", SEARCH);
    other = take(P2, "/disk/SUB", SEARCH);
    NAMES(P1, h, &cur, ". ..");
    CHECK_EQ(rmd("/disk/SUB/D"), OS_OK);
    CHECK_EQ(uses_total(), 1);          /* the one of SUB: no identity is left in the ended ones */
    CHECK_EQ(mk("/disk/SUB/D"), OS_OK);
    CHECK_EQ(sub_entry(4)[26] | (uint32_t)sub_entry(4)[27] << 8, clus);
    CHECK_EQ(mk("/disk/SUB/D/WRONG"), OS_OK);
    NAMES(P1, h, &cur, "");
    cur = 0;
    NAMES(P1, h, &cur, "");
    NAMES(P2, h2, &cur2, "");
    NAMES(P2, other, &cur3, ". .. A.TXT INNER D");
    /* The old number is refused after the release, also when its place has a new owner. */
    CHECK_EQ(files_release(&fs, P1, h), OS_OK);
    again = take(P1, "/disk/SUB/D", SEARCH);
    CHECK(FILES_RETENCION_INDICE(again) == FILES_RETENCION_INDICE(h) && again != h);
    NAMES(P1, h, &cur, "!");
    cur = 0;
    NAMES(P1, again, &cur, ". .. WRONG");
    /* The end of the process frees the ended ones too, without a use of another object. */
    files_fin_proceso(&fs, P2);
    CHECK_EQ(uses_total(), 1);
    files_fin_proceso(&fs, P1);
    CHECK_EQ(uses_total(), 0);
    CONSISTENT();
}

/* The removal that a check refuses does not end the search. */
static void search_and_refused_removal(void)
{
    uint32_t h, cur = 0, k;

    prepare();
    h = take(P1, "/disk/SUB", SEARCH);
    CHECK_EQ(rmd("/disk/SUB"), OS_NOT_EMPTY);
    NAMES(P1, h, &cur, ". .. A.TXT INNER");
    k = take(P1, "/disk/SUB/INNER", HOLD_DIR);
    h = take(P1, "/disk/SUB/INNER", SEARCH);
    CHECK_EQ(rmd("/disk/SUB/INNER"), OS_BUSY);
    cur = 0;
    NAMES(P1, h, &cur, ". ..");
    CHECK_EQ(files_release(&fs, P1, k), OS_OK);
    CHECK_EQ(rmd("/disk/SUB/INNER"), OS_OK);
    cur = 0;
    NAMES(P1, h, &cur, "");
    files_fin_proceso(&fs, P1);
}

/* ---- a PFS that can remove an object in use, and the volumes without directories */

static struct files_pfs under;
static uint32_t removals;

static enum os_status counted_remove(void *ctx, uint32_t id)
{
    (void)ctx;
    (void)id;
    removals++;
    return OS_OK;
}

static void other_volumes(void)
{
    static struct files_capacidades cap;
    static struct files_ram r;
    static uint8_t blocks[FILES_BLOQUES(4096u) * FILES_BLOQUE];
    static uint32_t next[FILES_BLOQUES(4096u)];
    struct files_pfs ram, ro;
    uint32_t v = 0, h, cur = 0, d;

    build_tree();
    mount_disk();
    files_ram_init(&r, 4096u, blocks, next);
    files_ram_pfs(&r, &ram);
    CHECK_EQ(files_montar(&fs, "ram", 3, &ram, &v), OS_OK);
    REFUSED(mk("/ram/D"), OS_NOT_SUPPORTED);
    REFUSED(mk("/ram"), OS_ALREADY_EXISTS);
    REFUSED(rmd("/ram"), OS_ACCESS_DENIED);
    REFUSED(rmd("/ram/D"), OS_NOT_FOUND);
    CHECK_EQ(open_h(1, "/ram/F", CREATE, RW), OS_OK);
    REFUSED(rmd("/ram/F"), OS_ACCESS_DENIED);
    REFUSED(mv("/ram/F", "/ram/G"), OS_OK);
    h = take(P1, "/ram", SEARCH);
    NAMES(P1, h, &cur, "G");
    /* The same tree through a table of capabilities that allows it: the limit is not in the LFS. */
    under = pfs;
    cap = *pfs.cap;
    cap.remove_in_use = 1;
    under.cap = &cap;
    under.quitar = counted_remove;
    CHECK_EQ(files_montar(&fs, "any", 3, &under, &v), OS_OK);
    h = take(P1, "/any/SUB/INNER", HOLD_DIR);
    CHECK_EQ(rmd("/any/SUB/INNER"), OS_BUSY);   /* a protection counts for every PFS */
    CHECK_EQ(files_release(&fs, P1, h), OS_OK);
    CHECK_EQ(rmd("/any/SUB/INNER"), OS_OK);
    CHECK_EQ(removals, 1);
    files_fin_proceso(&fs, P1);
    /* The read-only volume. */
    files_init(&fs, current, reservations, PIDS, SLOTS);
    files_fat16_pfs(&fat, FAT16_MODO_LECTURA, &ro);
    CHECK_EQ(files_montar(&fs, "disk", 4, &ro, &vol), OS_OK);
    disk.writes = 0;
    REFUSED(mk("/disk/X"), OS_ACCESS_DENIED);
    REFUSED(mk("/disk/SUB"), OS_ALREADY_EXISTS);
    REFUSED(rmd("/disk/SUB/INNER"), OS_ACCESS_DENIED);
    REFUSED(mv("/disk/SUB/INNER", "/disk/SUB/X"), OS_ACCESS_DENIED);
    CHECK_EQ(exists("/disk/SUB/INNER", &d), OS_OK);
}

/* ---- a failure of the device in each write and in each read */

#define TARGET "/disk/SUB/NEW"

static enum os_status step_make(void)
{
    return mk(TARGET);
}

static enum os_status step_file(void)
{
    enum os_status st = open_h(1, TARGET, CREATE, RW);

    files_cerrar(&fs, P1, hd(1));
    return st;
}

static enum os_status step_remove(void)
{
    return rmd("/disk/SUB/INNER");
}

static enum os_status step_rename(void)
{
    return mv("/disk/SUB/INNER", "/disk/SUB/NEW");
}

struct step {
    const char *name;
    int full;          /* SUB is full before the request */
    unsigned writes;
    enum os_status (*run)(void);
};

/*
 * The volume mounted again after the failure: the request has its whole effect or none, and at most
 * lost clusters stay (D-334, 15).
 */
static void failures(void)
{
    static const struct step steps[] = {
        { "crear directorio", 0, 8, step_make },     { "crear directorio en uno lleno", 1, 14, step_make },
        { "crear archivo en uno lleno", 1, 8, step_file }, { "eliminar directorio", 0, 3, step_remove },
        { "renombrar directorio", 0, 1, step_rename },
    };
    uint32_t k, how, n, h, reads, cur, d;

    for (k = 0; k < sizeof steps / sizeof steps[0]; k++) {
        prepare();
        if (steps[k].full)
            fill_sub();
        set_fault(WRITE_LOST, 0);
        CHECK_EQ(steps[k].run(), OS_OK);
        CHECK_EQ(disk.writes, steps[k].writes);
        reads = disk.reads;
        CONSISTENT();
        for (how = WRITE_LOST; how < FAULTS; how++) {
            for (n = 1; n <= (how == READ_FAILS ? reads : steps[k].writes); n++) {
                enum os_status st;
                int inner, made;

                prepare();
                if (steps[k].full)
                    fill_sub();
                h = take(P2, "/disk/SUB/INNER", SEARCH);
                forget_copies();
                set_fault((enum fault)how, n);
                st = steps[k].run();
                /* The hold already read some sectors of the clean run: a read may be past the last one. */
                CHECK(st == OS_IO_ERROR || (how == READ_FAILS && st == OS_OK && disk.reads < n));
                set_fault(WRITE_LOST, 0);
                CHECK(only_lost());
                /* A removal that failed in the device ends the search; nothing else does. */
                cur = 0;
                CHECK(uses_total() <= 1);
                NAMES(P2, h, &cur, uses_total() == 0 ? "" : ". ..");
                CHECK(uses_total() == 1 || steps[k].run == step_remove);
                if (steps[k].run == step_remove && how != READ_FAILS)
                    CHECK_EQ(uses_total(), 0);
                files_fin_proceso(&fs, P2);
                CHECK_EQ(uses_total(), 0);
                /* As a new mount of the volume sees it. */
                mount_disk();
                inner = exists("/disk/SUB/INNER", &d) == OS_OK;
                made = exists(TARGET, &d) == OS_OK;
                if (steps[k].run == step_remove)
                    CHECK(how != WRITE_LOST || n > 1 ? !inner || how == READ_FAILS : inner);
                else if (steps[k].run == step_rename)
                    CHECK(inner != made && (how == READ_FAILS || made == (how == WRITE_DONE)));
                else
                    CHECK(inner && (how == READ_FAILS || made == (how == WRITE_DONE && n == steps[k].writes)));
                if (made && steps[k].run != step_file) {
                    CHECK_EQ(d, 1);
                    h = take(P2, TARGET, SEARCH);
                    cur = 0;
                    NAMES(P2, h, &cur, ". ..");
                    files_fin_proceso(&fs, P2);
                }
            }
        }
        printf("  %s: %u escrituras y %u lecturas, cada una con falla\n", steps[k].name, steps[k].writes, reads);
    }
}

int main(void)
{
    read_template();
    PRUEBA(make_directory);
    PRUEBA(make_refusals);
    PRUEBA(grow_directory);
    PRUEBA(grow_two_fat_sectors);
    PRUEBA(last_entry_of_a_cluster);
    PRUEBA(directory_and_reservations);
    PRUEBA(full_subdirectory_without_space);
    PRUEBA(remove_directory);
    PRUEBA(remove_refusals);
    PRUEBA(rename_directory);
    PRUEBA(protected_holds);
    PRUEBA(damaged_parents);
    PRUEBA(search_follows_its_directory);
    PRUEBA(search_ends_with_its_directory);
    PRUEBA(search_and_refused_removal);
    PRUEBA(other_volumes);
    PRUEBA(failures);
    CHECK(identity_of("/disk/SUB/A.TXT") != 0 && uses_of(0) == 0 &&
          open_refusing(1, "/disk/NADA", OPEN, R, 0) == OS_NOT_FOUND);
    free(template_bytes);
    free(disk.d);
    return PRUEBA_FIN();
}
