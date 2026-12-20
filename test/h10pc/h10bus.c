/*
 * H10BUS.EXE (Spec H10, ArcaOS session before H10c, item 2f; D-344, 4): a
 * directory changed while a search is in progress, on the FAT volume E:.
 * No keys needed. Run from C:\H10PC with the fresh copy of the template as
 * E: (it creates E:\H10S and its subdirectories):
 *   H10BUS > C:\H10PC\BUS.TXT
 * Each case makes a subdirectory of E:\H10S with the files A1.TXT to A8.TXT
 * (empty), starts DosFindFirst of «<dir>\*» with one name per call, makes its
 * change after the first k names, and then calls DosFindNext until it fails.
 * It writes every name returned («nNN=»), the APIRET that ends the search,
 * and then a second, fresh search of the same directory for comparison.
 *   s1  a new file Z1.TXT after 3 names
 *   s2  A6.TXT, not returned yet, deleted after 3 names
 *   s3  A1.TXT, already returned, deleted and Z3.TXT created after 5 names
 *       (on FAT the new entry may take the freed slot)
 *   s4  A7.TXT, not returned yet, renamed Z4.TXT (DosMove) after 3 names
 *   s5  70 new files after 3 names (the directory grows past one cluster
 *       of 2048 bytes, 64 entries)
 *   s6  the file returned last deleted after 4 names
 */

#include "h10pc.h"

#define BASE "E:\\H10S\\"

static unsigned char fb[512];
static char nm[300];

static const char *path(const char *dir, const char *file)
{
    ULONG n = 0;
    const char *s = BASE;
    while (*s)
        nm[n++] = *s++;
    for (s = dir; *s; s++)
        nm[n++] = *s;
    nm[n++] = '\\';
    for (s = file; *s; s++)
        nm[n++] = *s;
    nm[n] = 0;
    return nm;
}

static void prepare(const char *caso, const char *dir)
{
    static char f[8] = "A?.TXT";
    char d[40];
    ULONG i, n = 0, bad = 0;
    const char *s = BASE;
    while (*s)
        d[n++] = *s++;
    for (s = dir; *s; s++)
        d[n++] = *s;
    d[n] = 0;
    s0_dec(caso, "mkdir_rc", DosCreateDir(d, 0));
    for (i = 1; i <= 8; i++) {
        f[1] = (char)('0' + i);
        if (h10_write_file(path(dir, f), f, 0) != 0)
            bad++;
    }
    s0_dec(caso, "files_failed", bad);
}

/* Writes the name of the entry in fb as «nNN=». */
static void name_line(const char *caso, ULONG k)
{
    char f[8];
    f[0] = 'n';
    f[1] = (char)('0' + k / 10 % 10);
    f[2] = (char)('0' + k % 10);
    f[3] = 0;
    s0_texto(caso, f, (const char *)fb + FF_NAME, fb[FF_CCH] + 1);
}

/* A fresh search of the whole directory: «after_count» and «after_nNN». */
static void listing(const char *caso, const char *dir)
{
    char c[40];
    ULONG h = HDIR_CREATE, cnt = 1, k = 0, n = 0;
    APIRET rc;
    const char *s = caso;
    while (*s)
        c[n++] = *s++;
    s = ".despues";
    while (*s)
        c[n++] = *s++;
    c[n] = 0;
    rc = DosFindFirst(path(dir, "*"), &h, FILE_DIRECTORY, fb, sizeof fb, &cnt, FIL_STANDARD);
    while (rc == 0 && cnt == 1) {
        name_line(c, ++k);
        cnt = 1;
        rc = DosFindNext(h, fb, sizeof fb, &cnt);
    }
    s0_dec(c, "end_rc", rc);
    s0_dec(c, "count", k);
    DosFindClose(h);
}

static void change(const char *caso, const char *dir, ULONG what)
{
    static char f[8] = "Y00.TXT";
    char last[20];
    ULONG i;
    if (what == 1) {
        s0_dec(caso, "create_rc", h10_write_file(path(dir, "Z1.TXT"), f, 0));
    } else if (what == 2) {
        s0_dec(caso, "delete_rc", DosDelete(path(dir, "A6.TXT")));
    } else if (what == 3) {
        s0_dec(caso, "delete_rc", DosDelete(path(dir, "A1.TXT")));
        s0_dec(caso, "create_rc", h10_write_file(path(dir, "Z3.TXT"), f, 0));
    } else if (what == 4) {
        char from[300];
        for (i = 0; (from[i] = path(dir, "A7.TXT")[i]) != 0; i++)
            ;
        s0_dec(caso, "move_rc", DosMove(from, path(dir, "Z4.TXT")));
    } else if (what == 5) {
        ULONG bad = 0;
        for (i = 0; i < 70; i++) {
            f[1] = (char)('0' + i / 10);
            f[2] = (char)('0' + i % 10);
            if (h10_write_file(path(dir, f), f, 0) != 0)
                bad++;
        }
        s0_dec(caso, "create_failed", bad);
    } else if (what == 6) {
        for (i = 0; i < sizeof last - 1 && i < fb[FF_CCH]; i++)
            last[i] = (char)fb[FF_NAME + i];
        last[i] = 0;
        s0_texto(caso, "delete_name", last, sizeof last);
        s0_dec(caso, "delete_rc", DosDelete(path(dir, last)));
    }
}

static void search(const char *caso, const char *dir, ULONG what, ULONG after)
{
    ULONG h = HDIR_CREATE, cnt = 1, k = 0;
    APIRET rc;
    prepare(caso, dir);
    rc = DosFindFirst(path(dir, "*"), &h, FILE_DIRECTORY, fb, sizeof fb, &cnt, FIL_STANDARD);
    s0_dec(caso, "first_rc", rc);
    while (rc == 0 && cnt == 1) {
        name_line(caso, ++k);
        if (k == after)
            change(caso, dir, what);
        cnt = 1;
        rc = DosFindNext(h, fb, sizeof fb, &cnt);
    }
    s0_dec(caso, "end_rc", rc);
    s0_dec(caso, "count", k);
    s0_dec(caso, "close_rc", DosFindClose(h));
    listing(caso, dir);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    (void)e;
    h10_screen("H10BUS: start (no keys needed)");
    s0_ini("H10BUS");
    s0_dec("prep", "mkdir_rc", DosCreateDir("E:\\H10S", 0));
    search("s1.nuevo", "S1", 1, 3);
    search("s2.borra_pendiente", "S2", 2, 3);
    search("s3.borra_devuelto", "S3", 3, 5);
    search("s4.renombra", "S4", 4, 3);
    search("s5.crece", "S5", 5, 3);
    search("s6.borra_ultimo", "S6", 6, 4);
    s0_dec("fin", "ok", 1);
    h10_screen("H10BUS: end");
    return 0;
}
