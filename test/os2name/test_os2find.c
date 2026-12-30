/*
 * Host tests of lib/os2name/os2find.c (Spec H10, H10b; D-344, 4): the
 * search handles over a simulated files.list, with the cases of H10 R1
 * (docs/investigacion/h10/2026-12-17-r1/arcaos/salida/FIND.TXT) as the
 * oracle: attributes, patterns, the size of each record, buffers too short,
 * HDIR_SYSTEM, the end and the close; and simultaneous searches, the release
 * of every handle, the limit of handles, a failure of files, and a
 * directory changed during a search, whose result is recorded here: an
 * entry added after the cursor is seen, one added before it is not.
 */

#include <string.h>

#include "gen_files_const.h"
#include "os2find.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

struct fake_entry {
    const char *name;
    uint32_t attr, size, alloc;
};

/* The directory E:\H10C of R1, in the order of its entries. */
static struct fake_entry h10c[12] = {
    { ".", 0x10, 0, 0 },       { "..", 0x10, 0, 0 },      { "SUB", 0x10, 0, 0 },     { "A1.TXT", 0x20, 10, 2048 },
    { "A2.TXT", 0x21, 3, 2048 }, { "B1.DAT", 0x22, 0, 0 }, { "S1.SYS", 0x24, 0, 0 },
};
static uint32_t h10c_n = 7;
/* E:\H10C\SUB. */
static const struct fake_entry sub[3] = { { ".", 0x10, 0, 0 }, { "..", 0x10, 0, 0 }, { "X.TXT", 0x20, 4, 2048 } };
static uint32_t list_calls, fail_at = 0xFFFFFFFFu;

/* The holds of files: the directory of each one, or 0; ended: its directory was removed. */
#define HOLDS (OS2FIND_HANDLES + 1u)
static struct fake_hold {
    uint32_t used, ended, is_sub;
} holds[HOLDS];
static uint32_t hold_failure, bad_releases;

static uint32_t fake_hold(void *ctx, const char *dir, uint32_t dlen, uint32_t *hold)
{
    uint32_t k;

    (void)ctx;
    if (hold_failure != 0)
        return hold_failure;
    for (k = 0; k < HOLDS && holds[k].used; k++)
        ;
    if (k == HOLDS)
        return 113;
    if (dlen == 10 && memcmp(dir, "/disk/H10C", 10) == 0)
        holds[k].is_sub = 0;
    else if (dlen == 14 && memcmp(dir, "/disk/H10C/SUB", 14) == 0)
        holds[k].is_sub = 1;
    else
        return 3;
    holds[k].used = 1;
    holds[k].ended = 0;
    *hold = 0x100u + k;
    return 0;
}

static void fake_release(void *ctx, uint32_t hold)
{
    (void)ctx;
    if (hold < 0x100u || hold - 0x100u >= HOLDS || !holds[hold - 0x100u].used)
        bad_releases++;
    else
        holds[hold - 0x100u].used = 0;
}

static uint32_t holds_in_use(void)
{
    uint32_t k, n = 0;

    for (k = 0; k < HOLDS; k++)
        n += holds[k].used;
    return n;
}

static uint32_t fake_list(void *ctx, uint32_t hold, uint32_t *cursor, struct os2find_entry *e, uint32_t *end)
{
    const struct fake_entry *t;
    const struct fake_hold *h = &holds[(hold - 0x100u) % HOLDS];
    uint32_t n;

    (void)ctx;
    if (list_calls++ == fail_at)
        return 26;   /* a failure of the device */
    if (hold < 0x100u || !h->used)
        return 6;
    t = h->is_sub ? sub : h10c;
    n = h->ended ? 0 : h->is_sub ? 3 : h10c_n;
    *end = *cursor >= n;
    if (*end)
        return 0;
    t += *cursor;
    /* The table has the values of OS/2; files gives its own. */
    e->attr = (t->attr & 0x17u) | (t->attr & 0x20u ? GEN_FILES_ATTR_ARCHIVE : 0);
    e->size = t->size;
    e->allocated = t->alloc;
    e->valid = GEN_FILES_VALID_WRITTEN;
    e->written = 1744977600ull * 1000000000u;   /* 18 April 2025, 12:00 */
    e->name_len = (uint32_t)strlen(t->name);
    memcpy(e->name, t->name, e->name_len);
    (*cursor)++;
    return 0;
}

static const struct os2find_ops ops = { 0, fake_hold, fake_list, fake_release };
static struct os2find_table table;
static uint8_t out[440];
static uint32_t out_len, count, hdir;

/* A new process: files ended the holds of the one before. */
static void new_process(void)
{
    memset(holds, 0, sizeof holds);
    os2find_init(&table);
}

static uint32_t get32(const uint8_t *b)
{
    return (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
}

static uint32_t first(const char *dir, const char *pat, uint32_t attr, uint32_t room, uint32_t max)
{
    hdir = 0xDEAD;
    return os2find_first(&table, &ops, dir, (uint32_t)strlen(dir), pat, (uint32_t)strlen(pat), attr,
                         OS2FIND_HDIR_CREATE, room, max, out, sizeof out, &out_len, &count, &hdir);
}

/* The names of the records in out, «a;b;» in s, and every oNextEntryOffset as expected. */
static int names(const char *expected)
{
    char s[600];
    uint32_t off = 0, k = 0, i, next;

    s[0] = 0;
    for (i = 0; i < count; i++) {
        const uint8_t *r = out + off;
        uint32_t len = r[28];

        memcpy(s + k, r + 29, len);
        k += len;
        s[k++] = ';';
        s[k] = 0;
        if (r[29 + len] != 0)
            return 0;   /* achName ends in a NUL */
        next = get32(r);
        if (i + 1 < count ? next != ((29u + len + 1u + 3u) & ~3u) : next != 0)
            return 0;
        off += (29u + len + 1u + 3u) & ~3u;
    }
    return off == out_len && strcmp(s, expected) == 0;
}

static void attributes(void)
{
    new_process();
    CHECK_EQ(first("/disk/H10C", "*", 0x37, 440, 100), 0);
    CHECK_EQ(hdir, 2);   /* observed: HDIR_CREATE gives 2 */
    CHECK(names(".;..;SUB;A1.TXT;A2.TXT;B1.DAT;S1.SYS;"));
    CHECK_EQ(os2find_close(&table, &ops, hdir), 0);
    CHECK_EQ(first("/disk/H10C", "*", 0x00, 440, 100), 0);
    CHECK(names("A1.TXT;A2.TXT;"));
    CHECK_EQ(get32(out + 16), 10);      /* cbFile */
    CHECK_EQ(get32(out + 20), 2048);    /* cbFileAlloc */
    CHECK_EQ(get32(out + 24), 0x20);    /* attrFile */
    CHECK_EQ(out[12] | out[13] << 8, 0x5A92);   /* the last write */
    CHECK_EQ(out[4] | out[5] << 8, 0);          /* creation: 0 (inferred) */
    CHECK_EQ(os2find_close(&table, &ops, hdir), 0);
    CHECK_EQ(first("/disk/H10C", "*", 0x10, 440, 100), 0);
    CHECK(names(".;..;SUB;A1.TXT;A2.TXT;"));
    CHECK_EQ(get32(out), 32);   /* observed: «.» 32, «SUB» 36 */
    CHECK_EQ(get32(out + 64), 36);
    CHECK_EQ(os2find_close(&table, &ops, hdir), 0);
    CHECK_EQ(first("/disk/H10C", "*", 0x1010, 440, 100), 0);
    CHECK(names(".;..;SUB;"));
    CHECK_EQ(os2find_close(&table, &ops, hdir), 0);
    CHECK_EQ(first("/disk/H10C", "*", 0x06, 440, 100), 0);
    CHECK(names("A1.TXT;A2.TXT;B1.DAT;S1.SYS;"));
    CHECK_EQ(os2find_close(&table, &ops, hdir), 0);
    CHECK_EQ(os2find_open_count(&table), 0);
}

static void patterns(void)
{
    new_process();
    CHECK_EQ(first("/disk/H10C", "*.TXT", 0, 440, 100), 0);
    CHECK(names("A1.TXT;A2.TXT;"));
    os2find_close(&table, &ops, hdir);
    CHECK_EQ(first("/disk/H10C", "A?.TXT", 0, 440, 100), 0);
    CHECK(names("A1.TXT;A2.TXT;"));
    os2find_close(&table, &ops, hdir);
    CHECK_EQ(first("/disk/H10C", "*.*", 0x37, 440, 100), 0);
    CHECK(names(".;..;SUB;A1.TXT;A2.TXT;B1.DAT;S1.SYS;"));
    os2find_close(&table, &ops, hdir);
    CHECK_EQ(first("/disk/H10C", "a1.txt", 0, 440, 100), 0);
    CHECK(names("A1.TXT;"));
    os2find_close(&table, &ops, hdir);
    CHECK_EQ(first("/disk/H10C", "SUB", 0x37, 440, 100), 0);   /* «SUB» and «SUB\.» of R1 */
    CHECK(names("SUB;"));
    os2find_close(&table, &ops, hdir);
    CHECK_EQ(first("/disk/H10C/SUB", "*", 0x37, 440, 100), 0);
    CHECK(names(".;..;X.TXT;"));
    os2find_close(&table, &ops, hdir);
    /* No match: 18 and no handle; a directory that does not exist: the failure of files. */
    CHECK_EQ(first("/disk/H10C", "NADA.*", 0, 440, 100), 18);
    CHECK_EQ(hdir, 0xDEAD);
    CHECK_EQ(first("/disk/NODIR", "*", 0, 440, 100), 3);
    CHECK_EQ(os2find_open_count(&table), 0);
    /* Inferred rules. */
    CHECK(os2find_match("*.", 2, "SUB", 3));
    CHECK(!os2find_match("*.", 2, "A1.TXT", 6));
    CHECK(os2find_match("A?", 2, "A", 1));
    CHECK(os2find_match("A??.T?T", 7, "A1.TXT", 6));
    CHECK(!os2find_match("A?.TXT", 6, "AB1.TXT", 7));
    CHECK(os2find_match("*A*", 3, "XXAYY", 5));
    CHECK(!os2find_match("*A*", 3, "XXYY", 4));
}

static void short_buffers(void)
{
    uint32_t r;

    new_process();
    /* cb 20: 111 and no handle (observed). */
    CHECK_EQ(first("/disk/H10C", "*", 0, 20, 5), 111);
    CHECK_EQ(os2find_open_count(&table), 0);
    /* cb 36: one entry per call (observed). */
    CHECK_EQ(first("/disk/H10C", "*", 0, 36, 5), 0);
    CHECK(names("A1.TXT;"));
    CHECK_EQ(os2find_next(&table, &ops, hdir, 36, 5, out, sizeof out, &out_len, &count), 0);
    CHECK(names("A2.TXT;"));
    CHECK_EQ(os2find_next(&table, &ops, hdir, 36, 5, out, sizeof out, &out_len, &count), 18);
    CHECK_EQ(count, 0);
    CHECK_EQ(os2find_open_count(&table), 1);   /* the handle stays after 18 (observed) */
    CHECK_EQ(os2find_close(&table, &ops, hdir), 0);
    CHECK_EQ(os2find_next(&table, &ops, hdir, 36, 5, out, sizeof out, &out_len, &count), 6);
    CHECK_EQ(os2find_close(&table, &ops, hdir), 6);
    /* cb 80: two (observed). */
    CHECK_EQ(first("/disk/H10C", "*", 0, 80, 5), 0);
    CHECK(names("A1.TXT;A2.TXT;"));
    os2find_close(&table, &ops, hdir);
    /* After 111 in DosFindNext the next call starts from the same entry (cp1.inf, toc:529). */
    CHECK_EQ(first("/disk/H10C", "*", 0x37, 32, 1), 0);
    CHECK(names(".;"));
    CHECK_EQ(os2find_next(&table, &ops, hdir, 32, 5, out, sizeof out, &out_len, &count), 0);
    CHECK(names("..;"));
    r = os2find_next(&table, &ops, hdir, 32, 5, out, sizeof out, &out_len, &count);   /* «SUB» needs 36 */
    CHECK_EQ(r, 111);
    CHECK_EQ(os2find_next(&table, &ops, hdir, 440, 1, out, sizeof out, &out_len, &count), 0);
    CHECK(names("SUB;"));
    os2find_close(&table, &ops, hdir);
    /* count limits the records; the output cap limits a call. */
    CHECK_EQ(first("/disk/H10C", "*", 0x37, 440, 2), 0);
    CHECK(names(".;..;"));
    os2find_close(&table, &ops, hdir);
    CHECK_EQ(os2find_first(&table, &ops, "/disk/H10C", 10, "*", 1, 0x37, OS2FIND_HDIR_CREATE, 4096, 100, out, 100,
                           &out_len, &count, &hdir),
             0);
    CHECK(names(".;..;SUB;"));   /* 32 + 32 + 36 = 100 */
    CHECK_EQ(os2find_next(&table, &ops, hdir, 4096, 100, out, sizeof out, &out_len, &count), 0);
    CHECK(names("A1.TXT;A2.TXT;B1.DAT;S1.SYS;"));
    os2find_close(&table, &ops, hdir);
    CHECK_EQ(os2find_open_count(&table), 0);
}

static void handles(void)
{
    uint32_t h1, h2, i, hs[OS2FIND_HANDLES];

    new_process();
    /* HDIR_SYSTEM twice: the second replaces the first (observed). */
    CHECK_EQ(os2find_first(&table, &ops, "/disk/H10C", 10, "*", 1, 0, OS2FIND_HDIR_SYSTEM, 440, 1, out, sizeof out,
                           &out_len, &count, &hdir),
             0);
    CHECK_EQ(hdir, 1);
    CHECK(names("A1.TXT;"));
    CHECK_EQ(os2find_first(&table, &ops, "/disk/H10C/SUB", 14, "*", 1, 0x37, OS2FIND_HDIR_SYSTEM, 440, 1, out,
                           sizeof out, &out_len, &count, &hdir),
             0);
    CHECK(names(".;"));
    CHECK_EQ(os2find_next(&table, &ops, 1, 440, 1, out, sizeof out, &out_len, &count), 0);
    CHECK(names("..;"));
    CHECK_EQ(os2find_close(&table, &ops, 1), 0);
    /* Another hdir_in: 6 (inferred). */
    CHECK_EQ(os2find_first(&table, &ops, "/disk/H10C", 10, "*", 1, 0, 5, 440, 1, out, sizeof out, &out_len, &count,
                           &hdir),
             6);
    /* Two searches at once keep their own cursors. */
    CHECK_EQ(first("/disk/H10C", "*", 0x37, 440, 1), 0);
    h1 = hdir;
    CHECK_EQ(first("/disk/H10C/SUB", "*", 0x37, 440, 1), 0);
    h2 = hdir;
    CHECK(h1 != h2);
    CHECK_EQ(os2find_next(&table, &ops, h1, 440, 1, out, sizeof out, &out_len, &count), 0);
    CHECK(names("..;"));
    CHECK_EQ(os2find_next(&table, &ops, h2, 440, 2, out, sizeof out, &out_len, &count), 0);
    CHECK(names("..;X.TXT;"));
    CHECK_EQ(os2find_next(&table, &ops, h1, 440, 1, out, sizeof out, &out_len, &count), 0);
    CHECK(names("SUB;"));
    CHECK_EQ(os2find_close(&table, &ops, h1), 0);
    CHECK_EQ(os2find_close(&table, &ops, h2), 0);
    /* Every handle of HDIR_CREATE in use: 113; the end of a process frees them all. */
    for (i = 1; i < OS2FIND_HANDLES; i++) {
        CHECK_EQ(first("/disk/H10C", "*", 0, 440, 1), 0);
        hs[i] = hdir;
    }
    CHECK_EQ(first("/disk/H10C", "*", 0, 440, 1), 113);
    CHECK_EQ(os2find_close(&table, &ops, hs[3]), 0);
    CHECK_EQ(first("/disk/H10C", "*", 0, 440, 1), 0);
    CHECK_EQ(hdir, hs[3]);   /* the lowest free one */
    CHECK_EQ(os2find_open_count(&table), OS2FIND_HANDLES - 1u);
    new_process();
    CHECK_EQ(os2find_open_count(&table), 0);
    CHECK_EQ(os2find_close(&table, &ops, hs[1]), 6);
    CHECK_EQ(os2find_close(&table, &ops, 0), 6);
    CHECK_EQ(os2find_close(&table, &ops, 99), 6);
}

static void failures(void)
{
    new_process();
    /* A failure of files in DosFindFirst: its APIRET and no handle. */
    list_calls = 0;
    fail_at = 0;
    CHECK_EQ(first("/disk/H10C", "*", 0x37, 440, 100), 26);
    CHECK_EQ(os2find_open_count(&table), 0);
    /* After some records: they come first, and the failure in the next call. */
    list_calls = 0;
    fail_at = 2;
    CHECK_EQ(first("/disk/H10C", "*", 0x37, 440, 100), 0);
    CHECK(names(".;..;"));
    fail_at = 3;
    list_calls = 3;
    CHECK_EQ(os2find_next(&table, &ops, hdir, 440, 100, out, sizeof out, &out_len, &count), 26);
    fail_at = 0xFFFFFFFFu;
    CHECK_EQ(os2find_next(&table, &ops, hdir, 440, 100, out, sizeof out, &out_len, &count), 0);
    CHECK(names("SUB;A1.TXT;A2.TXT;B1.DAT;S1.SYS;"));   /* the same entry, again */
    CHECK_EQ(os2find_close(&table, &ops, hdir), 0);
}

/* A directory changed during a search: the cursor is a position, so what falls after it is seen. */
static void modified_during_search(void)
{
    new_process();
    CHECK_EQ(first("/disk/H10C", "*", 0, 36, 1), 0);
    CHECK(names("A1.TXT;"));
    h10c[7] = (struct fake_entry){ "C1.TXT", 0x20, 1, 2048 };   /* after the cursor */
    h10c_n = 8;
    CHECK_EQ(os2find_next(&table, &ops, hdir, 440, 100, out, sizeof out, &out_len, &count), 0);
    CHECK(names("A2.TXT;C1.TXT;"));
    os2find_close(&table, &ops, hdir);
    CHECK_EQ(first("/disk/H10C", "*", 0, 36, 1), 0);
    CHECK(names("A1.TXT;"));
    h10c[2] = (struct fake_entry){ "D1.TXT", 0x20, 1, 2048 };   /* «SUB» replaced, before the cursor */
    CHECK_EQ(os2find_next(&table, &ops, hdir, 440, 100, out, sizeof out, &out_len, &count), 0);
    CHECK(names("A2.TXT;C1.TXT;"));   /* not seen */
    os2find_close(&table, &ops, hdir);
    h10c[2] = (struct fake_entry){ "SUB", 0x10, 0, 0 };
    h10c_n = 7;
}

/* The hold of each search: one per handle, and none after its close or a DosFindFirst that failed (Spec SG, 4.5). */
static void holds_of_searches(void)
{
    new_process();
    CHECK_EQ(first("/disk/H10C", "NADA.*", 0, 440, 100), 18);
    CHECK_EQ(first("/disk/H10C", "*", 0, 20, 5), 111);
    list_calls = 0;
    fail_at = 0;
    CHECK_EQ(first("/disk/H10C", "*", 0, 440, 5), 26);
    fail_at = 0xFFFFFFFFu;
    hold_failure = 113;
    CHECK_EQ(first("/disk/H10C", "*", 0, 440, 5), 113);
    hold_failure = 0;
    CHECK_EQ(holds_in_use(), 0);
    CHECK_EQ(first("/disk/H10C", "*", 0x37, 440, 1), 0);
    CHECK_EQ(holds_in_use(), 1);
    /* Its directory removed: no more files, also if another one took the name; the handle is closed as always. */
    holds[0].ended = 1;
    CHECK_EQ(os2find_next(&table, &ops, hdir, 440, 5, out, sizeof out, &out_len, &count), 18);
    CHECK_EQ(count, 0);
    CHECK_EQ(os2find_close(&table, &ops, hdir), 0);
    CHECK_EQ(holds_in_use(), 0);
    /* HDIR_SYSTEM replaced: the hold of the old search is released. */
    CHECK_EQ(os2find_first(&table, &ops, "/disk/H10C", 10, "*", 1, 0, OS2FIND_HDIR_SYSTEM, 440, 1, out, sizeof out,
                           &out_len, &count, &hdir), 0);
    CHECK_EQ(os2find_first(&table, &ops, "/disk/H10C/SUB", 14, "*", 1, 0, OS2FIND_HDIR_SYSTEM, 440, 1, out,
                           sizeof out, &out_len, &count, &hdir), 0);
    CHECK(names("X.TXT;"));
    CHECK_EQ(holds_in_use(), 1);
    CHECK_EQ(os2find_close(&table, &ops, 1), 0);
    CHECK_EQ(os2find_close(&table, &ops, 1), 6);
    CHECK_EQ(holds_in_use(), 0);
    CHECK_EQ(bad_releases, 0);
}

int main(void)
{
    PRUEBA(attributes);
    PRUEBA(patterns);
    PRUEBA(short_buffers);
    PRUEBA(handles);
    PRUEBA(failures);
    PRUEBA(modified_during_search);
    PRUEBA(holds_of_searches);
    return PRUEBA_FIN();
}
