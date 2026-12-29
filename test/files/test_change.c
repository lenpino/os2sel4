/*
 * Host tests of files.rename, files.set_stat and io.set_stat in lib/files, and
 * of the ARCHIVE attribute (Spec SG, R3; D-352): what a rename keeps and what
 * refuses it; the attributes and the times that a change stores; the users of
 * the file; the number of writes of each operation; and a failure of the device
 * in each write, done or not, and in each read.
 */

#include "fat_tree.h"

int prueba_fallas;
int prueba_checks;

#define DR GEN_OBJREF_MODE_DENY_READ
#define DREM GEN_OBJREF_MODE_DENY_REMOVE
#define ALONE (W | DR | DW)          /* the user of files.set_stat that the personality of OS/2 asks for */
#define SET_ATTR GEN_FILES_SET_ATTRIBUTES
#define CREATED GEN_FILES_VALID_CREATED
#define ACCESSED GEN_FILES_VALID_ACCESSED
#define WRITTEN GEN_FILES_VALID_WRITTEN
#define NS 1000000000ull
#define FILE_A "/disk/SUB/A.TXT"

static enum os_status mv(const char *from, const char *to)
{
    return files_rename(&fs, from, (uint32_t)strlen(from), to, (uint32_t)strlen(to));
}

static enum os_status set(const char *path, uint32_t mode, uint32_t mask, const struct files_stat *s)
{
    return files_set_stat(&fs, path, (uint32_t)strlen(path), mode, mask, s);
}

static enum os_status set_attr(const char *path, uint32_t attr)
{
    struct files_stat s = { .attr = attr };

    return set(path, ALONE, SET_ATTR, &s);
}

/* The rename is refused with st: nothing written and no identity kept. */
static int refused(const char *from, const char *to, enum os_status st)
{
    uint32_t uses = uses_total();
    unsigned w = disk.writes;
    enum os_status got = mv(from, to);

    if (got == st && disk.writes == w && uses_total() == uses)
        return 1;
    printf("  %s a %s: %d en lugar de %d, %u escrituras, %u usos (antes %u)\n", from, to, (int)got, (int)st,
           disk.writes - w, uses_total(), uses);
    return 0;
}

/* ---- rename */

static void rename_keeps_the_rest(void)
{
    uint8_t before[32], sector[BLQ_SECTOR];
    uint32_t d, i;

    prepare();
    sub_entry(2)[11] = 0x07;            /* read-only, hidden and system, and no ARCHIVE */
    for (i = 12; i < 20; i++)
        sub_entry(2)[i] = (uint8_t)(0xB0 + i);
    forget_copies();
    memcpy(before, sub_entry(2), 32);
    memcpy(sector, cluster(17), BLQ_SECTOR);
    CHECK_EQ(mv("/disk/sub/a.txt", "/disk/SUB/new-name.x"), OS_OK);
    CHECK_EQ(disk.writes, 1);
    CHECK(memcmp(sub_entry(2), "NEW-NAMEX  ", 11) == 0);
    CHECK(memcmp(sub_entry(2) + 11, before + 11, 21) == 0);
    memcpy(sector + 64, sub_entry(2), 11);
    CHECK(memcmp(sector, cluster(17), BLQ_SECTOR) == 0);   /* the other entries of the sector */
    CHECK_EQ(exists(FILE_A, &d), OS_NOT_FOUND);
    CHECK_EQ(exists("/disk/SUB/NEW-NAME.X", &d), OS_OK);
    CHECK_EQ(uses_total(), 0);
    CONSISTENT();
    /* In the root; the old name serves a new file. */
    CHECK_EQ(mv("/disk/H9A.TXT", "/disk/OTHER"), OS_OK);
    CHECK_EQ(disk.writes, 2);
    CHECK_EQ(open_h(1, "/disk/H9A.TXT", CREATE, RW), OS_OK);
    files_cerrar(&fs, P1, hd(1));
    CONSISTENT();
    /* A first byte 0xE5 is stored as 0x05 (p. 23), and is not a free entry. */
    CHECK_EQ(mv("/disk/OTHER", "/disk/\xE5X"), OS_OK);
    CHECK_EQ(exists("/disk/\xE5X", &d), OS_OK);
    CONSISTENT();
}

static void rename_refusals(void)
{
    char longest[FILES_RUTA_MAX + 2];

    prepare();
    CHECK_EQ(open_h(1, "/disk/SUB/B.TXT", CREATE, RW), OS_OK);
    files_cerrar(&fs, P1, hd(1));
    disk.writes = 0;
    /* The same name: OK, and refused() checks that nothing is written. */
    CHECK(refused(FILE_A, FILE_A, OS_OK));
    CHECK(refused(FILE_A, "/disk/sub/a.txt", OS_OK));
    /* It never replaces: a file, a directory. */
    CHECK(refused(FILE_A, "/disk/SUB/B.TXT", OS_ALREADY_EXISTS));
    CHECK(refused(FILE_A, "/disk/SUB/INNER", OS_ALREADY_EXISTS));
    /* Another directory: nothing else is checked (Spec SG, 4.6). */
    CHECK(refused(FILE_A, "/disk/A.TXT", OS_NOT_SUPPORTED));
    CHECK(refused(FILE_A, "/disk/SUB/INNER/A.TXT", OS_NOT_SUPPORTED));
    CHECK(refused("/disk/SUB/NADA", "/disk/H9A.TXT", OS_NOT_SUPPORTED));
    CHECK(refused("/disk/SUB/INNER", "/disk/X", OS_NOT_SUPPORTED));
    /* A directory: R4. */
    CHECK(refused("/disk/SUB/INNER", "/disk/SUB/X", OS_NOT_SUPPORTED));
    CHECK(refused("/disk", "/disk/X", OS_ACCESS_DENIED));
    CHECK(refused(FILE_A, "/disk", OS_ALREADY_EXISTS));
    CHECK(refused("/disk/SUB/NADA", "/disk/SUB/X", OS_NOT_FOUND));
    CHECK(refused("/disk/SUB/NADA", "/disk/SUB/B.TXT", OS_NOT_FOUND));
    CHECK(refused("/disk/NADA/A", "/disk/SUB/X", OS_PATH_NOT_FOUND));
    CHECK(refused(FILE_A, "/disk/NADA/X", OS_PATH_NOT_FOUND));
    CHECK(refused("/nada/A", "/disk/X", OS_NO_VOLUME));
    CHECK(refused("/disk/H9A.TXT", "/nada/X", OS_NO_VOLUME));
    CHECK(refused("", FILE_A, OS_INVALID_ARGUMENT));
    CHECK(refused(FILE_A, "/disk/SUB/", OS_INVALID_ARGUMENT));
    CHECK(refused(FILE_A, "/disk/SUB/MUYLARGOX.TXT", OS_NAME_RANGE));
    CHECK(refused(FILE_A, "/disk/SUB/A+B", OS_INVALID_NAME));
    CHECK(refused("/disk/EA DATA. SF", "/disk/X", OS_BUSY));   /* D-330 */
    CHECK(refused("/disk/H9A.TXT", "/disk/EA DATA. SF", OS_BUSY));
    memset(longest, 'a', sizeof longest);
    CHECK_EQ(files_rename(&fs, longest, sizeof longest, FILE_A, 15), OS_INVALID_ARGUMENT);
    CHECK_EQ(files_rename(&fs, FILE_A, 15, longest, sizeof longest), OS_INVALID_ARGUMENT);
    CONSISTENT();
}

/* A user that asked refuses it; the others keep the file with its new name (Spec SG, 4.3). */
static void rename_in_use(void)
{
    struct files_stat s;
    uint32_t d;

    prepare();
    CHECK_EQ(open_h(1, FILE_A, OPEN, R | DREM), OS_OK);
    CHECK(refused(FILE_A, "/disk/SUB/X", OS_BUSY));
    CHECK(refused(FILE_A, "/disk/SUB/A.TXT", OS_BUSY));   /* observed: 32 before any other check */
    files_cerrar(&fs, P1, hd(1));
    CHECK_EQ(hold(P2, FILE_A, R | DREM), OS_OK);
    CHECK(refused(FILE_A, "/disk/SUB/X", OS_BUSY));
    files_fin_proceso(&fs, P2);
    /* Without the flag: the open file and the hold follow it. */
    CHECK_EQ(open_h(1, FILE_A, OPEN, RW), OS_OK);
    CHECK_EQ(hold(P2, FILE_A, R), OS_OK);
    CHECK_EQ(mv(FILE_A, "/disk/SUB/X"), OS_OK);
    CHECK_EQ(write_all(1, "HOLA, mundo"), OS_OK);
    CHECK_EQ(files_stat_handle(&fs, os_procid_index(P1), hd(1), &s), OS_OK);
    CHECK_EQ(s.size, 11);
    CHECK_EQ(exists(FILE_A, &d), OS_NOT_FOUND);
    CHECK(refused("/disk/SUB/X", "/disk/SUB/INNER", OS_ALREADY_EXISTS));
    CHECK_EQ(files_remove(&fs, "/disk/SUB/X", 11), OS_BUSY);
    files_fin_proceso(&fs, P2);
    files_cerrar(&fs, P1, hd(1));
    CHECK_EQ(files_remove(&fs, "/disk/SUB/X", 11), OS_OK);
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

/* Extended attributes and a long name refuse a rename, and not a change of the metadata (4.6 and 4.7). */
static void name_with_more(void)
{
    uint32_t e;

    prepare();
    put16(sub_entry(2) + 0x14, 7);
    CHECK(refused(FILE_A, "/disk/SUB/X", OS_ACCESS_DENIED));
    CHECK_EQ(set_attr(FILE_A, GEN_FILES_ATTR_HIDDEN), OS_OK);
    CHECK_EQ(sub_entry(2)[11], 0x02);
    CHECK_EQ(sub_entry(2)[0x14], 7);
    put16(sub_entry(2) + 0x14, 0);
    memcpy(sub_entry(5), sub_entry(2), 32);
    sub_entry(2)[0] = 0xE5;
    memset(sub_entry(4), 0xFF, 32);
    sub_entry(4)[0] = 0x41;
    sub_entry(4)[11] = 0x0F;
    sub_entry(4)[12] = 0;
    sub_entry(4)[13] = sum_of(sub_entry(5));
    put16(sub_entry(4) + 26, 0);
    forget_copies();
    CHECK(refused(FILE_A, "/disk/SUB/X", OS_ACCESS_DENIED));
    CHECK_EQ(set_attr(FILE_A, GEN_FILES_ATTR_ARCHIVE), OS_OK);
    CHECK_EQ(sub_entry(5)[11], 0x20);
    sub_entry(4)[13] ^= 0x55;   /* an orphan refuses nothing */
    forget_copies();
    disk.writes = 0;
    CHECK_EQ(mv(FILE_A, "/disk/SUB/X"), OS_OK);
    CHECK_EQ(disk.writes, 1);
    for (e = 0; e < 11; e++)
        CHECK_EQ(sub_entry(5)[e], (uint8_t)"X          "[e]);
}

/* ---- attributes and times */

static void set_attributes(void)
{
    uint8_t before[32];
    uint32_t a;

    prepare();
    memcpy(before, sub_entry(2), 32);
    for (a = 0; a < 16; a++) {
        disk.writes = 0;
        CHECK_EQ(set_attr(FILE_A, a), OS_OK);   /* read-only too: it does not protect the entry */
        CHECK_EQ(disk.writes, 1);
        CHECK_EQ(sub_entry(2)[11], (a & 7) | (a & 8 ? 0x20 : 0));
        CHECK(memcmp(sub_entry(2), before, 11) == 0 && memcmp(sub_entry(2) + 12, before + 12, 20) == 0);
    }
    /* The two reserved bits stay. */
    sub_entry(2)[11] = 0xC1;
    forget_copies();
    CHECK_EQ(set_attr(FILE_A, GEN_FILES_ATTR_SYSTEM), OS_OK);
    CHECK_EQ(sub_entry(2)[11], 0xC4);
    disk.writes = 0;
    CHECK_EQ(set_attr(FILE_A, GEN_FILES_ATTR_DIRECTORY), OS_INVALID_ARGUMENT);
    CHECK_EQ(set_attr(FILE_A, 0x20), OS_INVALID_ARGUMENT);   /* not a flag of the protocol */
    CHECK_EQ(set_attr("/disk", 0), OS_ACCESS_DENIED);
    CHECK_EQ(set_attr("/disk/SUB/NADA", 0), OS_NOT_FOUND);
    CHECK_EQ(set_attr("/disk/NADA/A", 0), OS_PATH_NOT_FOUND);
    CHECK_EQ(set_attr("/disk/EA DATA. SF", 0), OS_BUSY);
    CHECK_EQ(disk.writes, 0);
    /* A directory is one before and after, with the flag or without it. */
    CHECK_EQ(set_attr("/disk/SUB/INNER", GEN_FILES_ATTR_HIDDEN), OS_OK);
    CHECK_EQ(sub_entry(3)[11], 0x12);
    CHECK_EQ(set_attr("/disk/SUB/INNER", GEN_FILES_ATTR_DIRECTORY), OS_OK);
    CHECK_EQ(sub_entry(3)[11], 0x10);
    CHECK_EQ(uses_total(), 0);
}

static void set_times(void)
{
    struct files_stat s, got;
    uint8_t *d;
    uint64_t t;

    prepare();
    d = sub_entry(2);
    memset(&s, 0, sizeof s);
    s.attr = 0xFFFFFFFFu;                       /* not named by the mask: not even checked */
    s.created = 951868799ull * NS + 995000000u;    /* 29 February 2000, 23:59:59.995 */
    s.accessed = 951868799ull * NS;
    s.written = 951868799ull * NS + 999999999u;
    CHECK_EQ(set(FILE_A, ALONE, CREATED | ACCESSED | WRITTEN, &s), OS_OK);
    CHECK_EQ(disk.writes, 1);
    CHECK_EQ(d[11], 0x20);
    CHECK_EQ(d[13], 199);
    CHECK(d[14] == 0x7D && d[15] == 0xBF && d[16] == 0x5D && d[17] == 0x28);
    CHECK(d[18] == 0x5D && d[19] == 0x28);
    CHECK(d[22] == 0x7D && d[23] == 0xBF && d[24] == 0x5D && d[25] == 0x28);
    /* One at a time: the others stay. */
    s.written = 315532800ull * NS;
    CHECK_EQ(set(FILE_A, ALONE, WRITTEN, &s), OS_OK);
    CHECK(d[22] == 0 && d[23] == 0 && d[24] == 0x21 && d[25] == 0);
    CHECK(d[13] == 199 && d[16] == 0x5D && d[18] == 0x5D);
    /* The limits of the format; outside of them nothing changes. */
    s.written = 4354819200ull * NS - 1u;
    CHECK_EQ(set(FILE_A, ALONE, WRITTEN, &s), OS_OK);
    CHECK(d[22] == 0x7D && d[23] == 0xBF && d[24] == 0x9F && d[25] == 0xFF);
    disk.writes = 0;
    s.attr = GEN_FILES_ATTR_READ_ONLY;
    s.written = 4354819200ull * NS;
    CHECK_EQ(set(FILE_A, ALONE, SET_ATTR | WRITTEN, &s), OS_INVALID_ARGUMENT);
    s.written = 315532800ull * NS - 1u;
    CHECK_EQ(set(FILE_A, ALONE, SET_ATTR | WRITTEN, &s), OS_INVALID_ARGUMENT);
    s.created = 0;
    CHECK_EQ(set(FILE_A, ALONE, CREATED, &s), OS_INVALID_ARGUMENT);
    s.accessed = UINT64_MAX;
    CHECK_EQ(set(FILE_A, ALONE, ACCESSED, &s), OS_INVALID_ARGUMENT);
    CHECK_EQ(set(FILE_A, ALONE, 0x10, &s), OS_INVALID_ARGUMENT);
    CHECK_EQ(set(FILE_A, ALONE, 0, &s), OS_OK);   /* nothing to change */
    CHECK_EQ(disk.writes, 0);
    CHECK_EQ(d[11], 0x20);
    /* Every day of the format: what is set is what a query gives. */
    for (t = 315532800ull; t < 4354819200ull; t += 86400u) {
        s.written = (t + t / 86400u % 43200u * 2u) * NS;
        s.created = s.written + 1990000000u;
        s.accessed = t * NS;
        if (set(FILE_A, ALONE, CREATED | ACCESSED | WRITTEN, &s) != OS_OK ||
            files_stat(&fs, FILE_A, 15, &got) != OS_OK || got.valid != (CREATED | ACCESSED | WRITTEN) ||
            got.written != s.written || got.created != s.created || got.accessed != s.accessed)
            break;
    }
    CHECK_EQ(t, 4354819200ull);
    CONSISTENT();
}

static void set_with_users(void)
{
    struct files_stat s = { .attr = GEN_FILES_ATTR_READ_ONLY };
    uint32_t p1 = os_procid_index(P1), k;
    static const uint32_t bad[] = { 0, R, R | DW, W | GEN_OBJREF_MODE_DEVICE, W | 0x80000000u };

    prepare();
    for (k = 0; k < sizeof bad / sizeof bad[0]; k++)
        CHECK_EQ(set(FILE_A, bad[k], SET_ATTR, &s), OS_INVALID_ARGUMENT);
    /* By path: the sharing that the caller asks for. */
    CHECK_EQ(open_h(1, FILE_A, OPEN, R), OS_OK);
    CHECK_EQ(set(FILE_A, ALONE, SET_ATTR, &s), OS_BUSY);
    CHECK_EQ(set(FILE_A, W, SET_ATTR, &s), OS_OK);
    CHECK_EQ(files_set_stat_handle(&fs, p1, hd(1), SET_ATTR, &s), OS_ACCESS_DENIED);   /* no right WRITE */
    files_cerrar(&fs, P1, hd(1));
    CHECK_EQ(set_attr(FILE_A, 0), OS_OK);
    CHECK_EQ(hold(P2, FILE_A, R | DW), OS_OK);
    disk.writes = 0;
    CHECK_EQ(set(FILE_A, W, SET_ATTR, &s), OS_BUSY);
    files_fin_proceso(&fs, P2);
    CHECK_EQ(disk.writes, 0);
    /* By handle: any sharing, and the read-only attribute stops nothing. */
    CHECK_EQ(open_h(1, FILE_A, OPEN, W | DR | DW | DREM), OS_OK);
    CHECK_EQ(files_set_stat_handle(&fs, p1, hd(1), SET_ATTR, &s), OS_OK);
    CHECK_EQ(disk.writes, 1);
    CHECK_EQ(sub_entry(2)[11], 0x01);
    s.attr = 0;
    s.written = 951868798ull * NS;
    CHECK_EQ(files_set_stat_handle(&fs, p1, hd(1), SET_ATTR | WRITTEN, &s), OS_OK);
    CHECK_EQ(sub_entry(2)[11], 0x00);
    CHECK_EQ(sub_entry(2)[24], 0x5D);
    s.attr = GEN_FILES_ATTR_DIRECTORY;
    CHECK_EQ(files_set_stat_handle(&fs, p1, hd(1), SET_ATTR, &s), OS_INVALID_ARGUMENT);
    CHECK_EQ(files_set_stat_handle(&fs, p1, hd(1), 0x10, &s), OS_INVALID_ARGUMENT);
    CHECK_EQ(files_set_stat_handle(&fs, p1, hd(2), SET_ATTR, &s), OS_INVALID_HANDLE);
    files_cerrar(&fs, P1, hd(1));
    CHECK_EQ(files_set_stat_handle(&fs, p1, hd(1), SET_ATTR, &s), OS_INVALID_HANDLE);
    CHECK_EQ(uses_total(), 0);
    CONSISTENT();
}

/* ---- the other volumes */

static void other_volumes(void)
{
    static struct files_ram r;
    static struct files_fs f2;
    static uint8_t blocks[FILES_BLOQUES(65536u) * FILES_BLOQUE];
    static uint32_t next[FILES_BLOQUES(65536u)];
    struct files_pfs ram, disk_ro;
    struct files_stat s = { .attr = 0 };
    uint32_t v = 0, rights, action, d;
    uint64_t n = 0;
    uint8_t b[4];
    os_objid_t obj;

    build_tree();
    mount_disk();
    files_init(&f2, current, reservations, PIDS, SLOTS);
    files_ram_init(&r, 65536u, blocks, next);
    files_ram_pfs(&r, &ram);
    CHECK_EQ(files_montar(&f2, "ram", 3, &ram, &v), OS_OK);
    files_fat16_pfs(&fat, FAT16_MODO_LECTURA, &disk_ro);
    CHECK_EQ(files_montar(&f2, "disk", 4, &disk_ro, &v), OS_OK);
    CHECK_EQ(files_abrir(&f2, P1, hd(1), "/ram/A", 6, CREATE, RW, 0, 0, &obj, &rights, &action), OS_OK);
    CHECK_EQ(files_escribir(&f2, os_procid_index(P1), 0, hd(1), (const uint8_t *)"abc", 3, 3, 0, &n), OS_OK);
    CHECK_EQ(files_rename(&f2, "/ram/A", 6, "/ram/Second name", 16), OS_OK);   /* open, without the flag */
    CHECK_EQ(files_existe(&f2, "/ram/A", 6, &d), OS_NOT_FOUND);
    CHECK_EQ(files_mover(&f2, os_procid_index(P1), hd(1), 0, 0, &(int64_t){ 0 }), OS_OK);
    CHECK_EQ(files_leer(&f2, os_procid_index(P1), hd(1), b, 4, &n), OS_OK);
    CHECK(n == 3 && memcmp(b, "abc", 3) == 0);
    /* ram keeps no metadata. */
    CHECK_EQ(files_set_stat_handle(&f2, os_procid_index(P1), hd(1), SET_ATTR, &s), OS_NOT_SUPPORTED);
    files_cerrar(&f2, P1, hd(1));
    CHECK_EQ(files_set_stat(&f2, "/ram/SECOND NAME", 16, ALONE, SET_ATTR, &s), OS_NOT_SUPPORTED);
    /* Two volumes. */
    CHECK_EQ(files_rename(&f2, "/ram/Second name", 16, "/disk/A", 7), OS_NOT_SUPPORTED);
    CHECK_EQ(files_rename(&f2, "/ram/Second name", 16, "/disk", 5), OS_NOT_SUPPORTED);
    /* The read-only volume. */
    CHECK_EQ(files_rename(&f2, FILE_A, 15, "/disk/SUB/X", 11), OS_ACCESS_DENIED);
    CHECK_EQ(files_set_stat(&f2, FILE_A, 15, ALONE, SET_ATTR, &s), OS_ACCESS_DENIED);
    CHECK_EQ(disk.writes, 0);
}

/* ---- ARCHIVE (Spec SG, 4.8) */

static void archive(void)
{
    uint8_t date[4];

    prepare();
    CHECK_EQ(set_attr(FILE_A, GEN_FILES_ATTR_HIDDEN), OS_OK);
    memcpy(date, sub_entry(2) + 22, 4);
    CHECK_EQ(open_h(1, FILE_A, OPEN, RW), OS_OK);
    CHECK_EQ(disk.writes, 1);
    CHECK_EQ(sub_entry(2)[11], 0x02);      /* an open changes nothing */
    disk.writes = 0;
    CHECK_EQ(write_all(1, ""), OS_OK);     /* a write of no bytes neither */
    CHECK_EQ(disk.writes, 0);
    CHECK_EQ(write_all(1, "HO"), OS_OK);
    CHECK_EQ(disk.writes, 2);              /* one more: the entry */
    CHECK_EQ(sub_entry(2)[11], 0x22);
    CHECK(memcmp(sub_entry(2) + 22, date, 4) == 0);
    CHECK_EQ(write_all(1, "LA"), OS_OK);
    CHECK_EQ(disk.writes, 3);              /* only the first time */
    CHECK(memcmp(cluster(19), "HOLA\n", 5) == 0);
    /* Cleared again by another user of the entry: the next write sets it. */
    CHECK_EQ(set(FILE_A, W, SET_ATTR, &(struct files_stat){ .attr = 0 }), OS_OK);
    CHECK_EQ(files_mover(&fs, os_procid_index(P1), hd(1), 0, 0, &(int64_t){ 0 }), OS_OK);
    disk.writes = 0;
    CHECK_EQ(write_all(1, "x"), OS_OK);
    CHECK_EQ(disk.writes, 2);
    CHECK_EQ(sub_entry(2)[11], 0x20);
    /* Growth and truncation write the entry anyway. */
    CHECK_EQ(set(FILE_A, W, SET_ATTR, &(struct files_stat){ .attr = GEN_FILES_ATTR_SYSTEM }), OS_OK);
    CHECK_EQ(files_mover(&fs, os_procid_index(P1), hd(1), 0, 2, &(int64_t){ 0 }), OS_OK);
    disk.writes = 0;
    CHECK_EQ(write_all(1, "y"), OS_OK);
    CHECK_EQ(disk.writes, 6);              /* the four sectors of the cluster, the entry and the data */
    CHECK_EQ(sub_entry(2)[11], 0x24);
    CHECK_EQ(write_all(1, "z"), OS_OK);
    CHECK_EQ(disk.writes, 12);             /* the same with ARCHIVE set */
    files_cerrar(&fs, P1, hd(1));
    CHECK_EQ(set_attr(FILE_A, GEN_FILES_ATTR_HIDDEN), OS_OK);
    CHECK_EQ(open_h(1, FILE_A, REPLACE, RW), OS_OK);
    CHECK_EQ(sub_entry(2)[11], 0x22);
    files_cerrar(&fs, P1, hd(1));
    CONSISTENT();
}

/* ---- a failure of the device in each write and in each read */

struct step {
    const char *name;
    unsigned writes;
    enum os_status (*run)(void);
};

static enum os_status step_rename(void)
{
    return mv(FILE_A, "/disk/SUB/X");
}

static enum os_status step_set(void)
{
    return set(FILE_A, ALONE, SET_ATTR | WRITTEN, &(struct files_stat){ .attr = 1, .written = 315532800ull * NS });
}

static enum os_status step_write(void)
{
    enum os_status st = open_h(1, FILE_A, OPEN, RW);

    if (st == OS_OK)
        st = write_all(1, "HOLA");
    files_cerrar(&fs, P1, hd(1));
    return st;
}

/* ARCHIVE cleared by a write that fails, done or lost: the next write of data has it on the disk. */
static void archive_after_failure(void)
{
    struct files_stat s = { 0 };   /* no attributes: clears ARCHIVE */
    static const enum fault how[2] = { WRITE_DONE, WRITE_LOST };
    uint32_t h, k;

    for (k = 0; k < 2; k++)
        for (h = 0; h < 2; h++) {
            prepare();
            CHECK_EQ(open_h(1, "/disk/SUB/A.TXT", OPEN, RW), OS_OK);
            CHECK_EQ(sub_entry(2)[11], 0x20);
            set_fault(how[k], 1);
            CHECK_EQ(h ? files_set_stat_handle(&fs, os_procid_index(P1), hd(1), GEN_FILES_SET_ATTRIBUTES, &s)
                       : files_set_stat(&fs, "/disk/SUB/A.TXT", 15, W, GEN_FILES_SET_ATTRIBUTES, &s), OS_IO_ERROR);
            set_fault(WRITE_LOST, 0);
            CHECK_EQ(sub_entry(2)[11], how[k] == WRITE_DONE ? 0 : 0x20);
            CHECK_EQ(write_all(1, "HOLA"), OS_OK);   /* inside the size: only ARCHIVE changes in the entry */
            CHECK_EQ(sub_entry(2)[11], 0x20);
            files_cerrar(&fs, P1, hd(1));
            CONSISTENT();
        }
}

static void failures(void)
{
    static const struct step steps[] = { { "rename", 1, step_rename }, { "set", 1, step_set },
                                         { "write", 2, step_write } };
    uint32_t k, how, n, reads, d;
    uint8_t before[32], after[32];

    for (k = 0; k < 3; k++) {
        prepare();
        sub_entry(2)[11] = 0x02;
        memcpy(before, sub_entry(2), 32);
        set_fault(WRITE_LOST, 0);
        CHECK_EQ(steps[k].run(), OS_OK);
        CHECK_EQ(disk.writes, steps[k].writes);
        reads = disk.reads;
        memcpy(after, sub_entry(2), 32);
        for (how = WRITE_LOST; how < FAULTS; how++) {
            for (n = 1; n <= (how == READ_FAILS ? reads : steps[k].writes); n++) {
                int done;

                prepare();
                sub_entry(2)[11] = 0x02;
                set_fault((enum fault)how, n);
                CHECK_EQ(steps[k].run(), OS_IO_ERROR);
                set_fault(WRITE_LOST, 0);
                CHECK_EQ(uses_total(), 0);
                /* The entry is the old one or the new one, never another; ARCHIVE is set before the data change. */
                done = memcmp(sub_entry(2), after, 32) == 0;
                CHECK(done || memcmp(sub_entry(2), before, 32) == 0);
                if (how != READ_FAILS)
                    CHECK_EQ(done, how == WRITE_DONE || n > 1);
                CHECK(done || memcmp(cluster(19), "hola\n", 5) == 0);
                CONSISTENT();
                /* The mounted volume shows what the disk has, and the request can be repeated. */
                CHECK_EQ(exists(k == 0 && done ? "/disk/SUB/X" : FILE_A, &d), OS_OK);
                CHECK_EQ(steps[k].run(), k == 0 && done ? OS_NOT_FOUND : OS_OK);
                CHECK(memcmp(sub_entry(2), after, 32) == 0);
                CONSISTENT();
            }
        }
        printf("  %s: %u escrituras y %u lecturas, cada una con falla\n", steps[k].name, steps[k].writes, reads);
    }
}

int main(void)
{
    read_template();
    PRUEBA(rename_keeps_the_rest);
    PRUEBA(rename_refusals);
    PRUEBA(rename_in_use);
    PRUEBA(name_with_more);
    PRUEBA(set_attributes);
    PRUEBA(set_times);
    PRUEBA(set_with_users);
    PRUEBA(other_volumes);
    PRUEBA(archive);
    PRUEBA(archive_after_failure);
    PRUEBA(failures);
    CHECK(identity_of(FILE_A) != 0 && uses_of(0) == 0 && first_free_root_entry() != 0 && root_entry(0)[0] != 0);
    free(template_bytes);
    free(disk.d);
    return PRUEBA_FIN();
}
