/*
 * Host tests of directories in lib/files (Spec H10, H10b; D-339, 1, 5 and 7;
 * D-344, 3, 4 and 8): the walk of the LFS through existing subdirectories of
 * a FAT16 volume, files created and written inside them, the end mark of
 * BUG-021 across the clusters of a subdirectory, a full subdirectory, the
 * enumeration (files_list) of FAT, ram and bootfs, and the release of the
 * identities of the PFS on every path, failures included.
 *
 * The disk and its tree are those of fat_tree.h.
 *
 * After every scenario that writes, the volume goes through the host checker
 * of test/comprobador/, which follows subdirectories on its own.
 */

#include "fat_tree.h"

int prueba_fallas;
int prueba_checks;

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

        CHECK_EQ(files_abrir(&fs, P1, hd(4), "/disk/SUB/A.TXT", 15, OPEN, R, 0, 0, &obj, &rights, &action), OS_OK);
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
    CHECK(strcmp(out, ".:10 ..:10 A.TXT:08 INNER:10") == 0);
    CHECK_EQ(list_all(&fs, "/disk/SUB/INNER", out, sizeof out), OS_OK);
    CHECK(strcmp(out, ".:10 ..:10") == 0);
    CHECK_EQ(list_all(&fs, "/disk", out, sizeof out), OS_OK);
    CHECK(strstr(out, "EA DATA. SF:0f") != NULL);   /* observed: H10 R1, FIND.TXT */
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
    CHECK_EQ(e.valid, GEN_FILES_VALID_WRITTEN);
    CHECK_EQ(e.written, 1744891200ull * 1000000000u);   /* 0x5A91 and 0x6000: 17 April 2025, 12:00 */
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
    CHECK_EQ(files_abrir(&f2, P1, hd(1), "/ram/Uno.Txt", 12, CREATE, RW, 0, 0, &obj, &rights, &action), OS_OK);
    CHECK_EQ(files_abrir(&f2, P1, hd(2), "/ram/DOS", 8, CREATE, RW, 0, 0, &obj, &rights, &action), OS_OK);
    CHECK_EQ(list_all(&f2, "/ram", out, sizeof out), OS_OK);
    CHECK(strcmp(out, "Uno.Txt:08 DOS:08") == 0);   /* the name as written (D-282) */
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
