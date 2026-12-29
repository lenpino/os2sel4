/*
 * Host tests of lib/os2name/os2path.c (Spec H10, H10b; D-344, 1 and 2): the
 * resolution of OS/2 names against the drives of a process, with the cases
 * of H10 R1 (docs/investigacion/h10/2026-12-17-r1/arcaos/salida/DIR.TXT) as
 * the oracle; relative names, «.», «..», «E:name», «/» as a separator, going
 * up from the root; the neutral path of files; DosSetDefaultDisk,
 * DosQueryCurrentDisk and DosQueryCurrentDir; the map of letters (two
 * letters on one volume); and the inheritance and independence of the
 * drives of a parent and a child (a copy at DosExecPgm).
 */

#include <string.h>

#include "os2path.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

/* D-288: C: ram, D: bootfs, E: disk. */
static const char *const default_volumes[OS2PATH_DRIVES] = { 0, 0, "ram", "bootfs", "disk" };
static const struct os2path_map default_map = { default_volumes };
/* The contrast image of H10b: C: and E: on the FAT volume, D: bootfs. */
static const char *const contrast_volumes[OS2PATH_DRIVES] = { 0, 0, "disk", "bootfs", "disk" };
static const struct os2path_map contrast_map = { contrast_volumes };

static struct os2path_cwd cwd;
static char out[OS2PATH_FULL_MAX + 1];
static uint32_t out_len;

static enum os2name_motivo r(const char *s, enum os2path_use use)
{
    enum os2name_motivo m;

    out_len = 0xFFFFFFFFu;
    m = os2path_resolve(&contrast_map, &cwd, s, (uint32_t)strlen(s), use, out, &out_len);
    if (m == OS2NAME_OK)
        out[out_len] = 0;
    return m;
}

/* s resolves (as use) to the full path expected. */
static int is(const char *s, enum os2path_use use, const char *expected)
{
    return r(s, use) == OS2NAME_OK && strcmp(out, expected) == 0;
}

/* DosSetCurrentDir as os2 does it, without the check of files: resolve, then set. */
static enum os2name_motivo cd(const char *s)
{
    enum os2name_motivo m = r(s, OS2PATH_DIRECTORY);

    if (m == OS2NAME_OK)
        os2path_set_dir(&cwd, out, out_len);
    return m;
}

static int dir_is(uint32_t disk, const char *expected)
{
    const char *d = 0;
    uint32_t n = 0;

    return os2path_query_dir(&cwd, disk, &d, &n) == 0 && n == strlen(expected) && memcmp(d, expected, n) == 0;
}

static void initial(void)
{
    const char *d;
    uint32_t n;

    CHECK_EQ(os2path_cwd_init(&cwd, &default_map), 0);
    CHECK_EQ(os2path_query_disk(&cwd), 3);   /* C: (D-339, 4) */
    CHECK(dir_is(0, ""));
    CHECK(dir_is(3, ""));
    CHECK(dir_is(26, ""));                    /* observed: Z: gives "" and 0 */
    CHECK_EQ(os2path_query_dir(&cwd, 27, &d, &n), 15);   /* observed: 27 gives 15 */
    /* A map without C:, or with more letters than a process keeps. */
    {
        static const char *const no_c[OS2PATH_DRIVES] = { 0, 0, 0, "bootfs" };
        static const char *const many[OS2PATH_DRIVES] = { "a", "b", "c", "d", "e", "f", "g", "h", "i" };
        const struct os2path_map m1 = { no_c }, m2 = { many };
        struct os2path_cwd c2;

        CHECK_EQ(os2path_cwd_init(&c2, &m1), 1);
        CHECK_EQ(os2path_cwd_init(&c2, &m2), 1);
    }
}

/* The sequence of case a of H10DIR (R1), from C:\H10R1. */
static void observed_sequence(void)
{
    CHECK_EQ(os2path_cwd_init(&cwd, &contrast_map), 0);
    CHECK_EQ(cd("C:\\H10R1"), OS2NAME_OK);
    CHECK(dir_is(3, "H10R1"));
    CHECK(dir_is(5, ""));
    CHECK_EQ(cd("c:\\h10r1\\a\\SUB"), OS2NAME_OK);
    CHECK(dir_is(3, "h10r1\\a\\SUB"));        /* the case of the call */
    CHECK_EQ(cd("C:\\H10R1\\a\\sub"), OS2NAME_OK);
    CHECK(dir_is(3, "H10R1\\a\\sub"));
    CHECK_EQ(cd("."), OS2NAME_OK);
    CHECK(dir_is(3, "H10R1\\a\\sub"));
    CHECK_EQ(cd(".."), OS2NAME_OK);
    CHECK(dir_is(3, "H10R1\\a"));
    CHECK_EQ(cd("Sub"), OS2NAME_OK);
    CHECK(dir_is(3, "H10R1\\a\\Sub"));
    /* «..\..\H10R1\A» resolves to C:\H10R1\H10R1\A, which files does not find (3, observed). */
    CHECK(is("..\\..\\H10R1\\A", OS2PATH_DIRECTORY, "C:\\H10R1\\H10R1\\A"));
    CHECK_EQ(cd("\\"), OS2NAME_OK);
    CHECK(dir_is(3, ""));
    CHECK_EQ(cd(".."), OS2NAME_RUTA);         /* observed: 3 at the root */
    CHECK(dir_is(3, ""));
    CHECK_EQ(cd("C:/H10R1/A"), OS2NAME_OK);
    CHECK(dir_is(3, "H10R1\\A"));
    CHECK_EQ(cd("C:\\H10R1\\A\\"), OS2NAME_RUTA);   /* observed: 3 */
    CHECK_EQ(cd(""), OS2NAME_RUTA);                 /* observed: 3 */
    CHECK(dir_is(3, "H10R1\\A"));
    CHECK_EQ(cd("E:\\H10A"), OS2NAME_OK);
    CHECK(dir_is(3, "H10R1\\A"));
    CHECK(dir_is(5, "H10A"));
    CHECK_EQ(cd("E:.."), OS2NAME_OK);
    CHECK(dir_is(5, ""));
    CHECK_EQ(cd("E:H10A"), OS2NAME_OK);
    CHECK(dir_is(5, "H10A"));
    CHECK_EQ(os2path_query_disk(&cwd), 3);
    /* DosSetDefaultDisk: observed 5, 0 (15), 27 (15), 3. */
    CHECK_EQ(os2path_set_disk(&cwd, &contrast_map, 5), 0);
    CHECK_EQ(os2path_query_disk(&cwd), 5);
    CHECK_EQ(os2path_set_disk(&cwd, &contrast_map, 0), 15);
    CHECK_EQ(os2path_set_disk(&cwd, &contrast_map, 27), 15);
    CHECK_EQ(os2path_set_disk(&cwd, &contrast_map, 26), 15);   /* Z: has no volume (inferred) */
    CHECK_EQ(os2path_query_disk(&cwd), 5);
    CHECK(dir_is(0, "H10A"));
    CHECK_EQ(os2path_set_disk(&cwd, &contrast_map, 3), 0);
    CHECK(dir_is(0, "H10R1\\A"));
}

/* The names of case b of H10DIR (R1), from C:\H10R1\A and E:\H10A. */
static void observed_files(void)
{
    CHECK_EQ(os2path_cwd_init(&cwd, &contrast_map), 0);
    CHECK_EQ(cd("C:\\H10R1\\A"), OS2NAME_OK);
    CHECK_EQ(cd("E:\\H10A"), OS2NAME_OK);
    CHECK(is("FILE.TXT", OS2PATH_FILE, "C:\\H10R1\\A\\FILE.TXT"));
    CHECK(is(".\\FILE.TXT", OS2PATH_FILE, "C:\\H10R1\\A\\FILE.TXT"));
    CHECK(is("..\\B.TXT", OS2PATH_FILE, "C:\\H10R1\\B.TXT"));
    CHECK(is("E:E.TXT", OS2PATH_FILE, "E:\\H10A\\E.TXT"));
    CHECK(is("E:..\\E0.TXT", OS2PATH_FILE, "E:\\E0.TXT"));
    CHECK(is("E:\\E0.TXT", OS2PATH_FILE, "E:\\E0.TXT"));
    CHECK(is("C:/H10R1/B.TXT", OS2PATH_FILE, "C:\\H10R1\\B.TXT"));
    CHECK(is("../B.TXT", OS2PATH_FILE, "C:\\H10R1\\B.TXT"));
    CHECK(is("\\H10R1\\B.TXT", OS2PATH_FILE, "C:\\H10R1\\B.TXT"));
    CHECK(is("C:\\H10R1\\.\\A\\..\\B.TXT", OS2PATH_FILE, "C:\\H10R1\\B.TXT"));
    CHECK_EQ(r("\\..\\H10R1\\B.TXT", OS2PATH_FILE), OS2NAME_RUTA);      /* observed: 3 */
    CHECK_EQ(r("C:\\H10R1\\B.TXT\\", OS2PATH_FILE), OS2NAME_RUTA);      /* observed: 3 */
    CHECK(is("C:\\H10R1\\A", OS2PATH_FILE, "C:\\H10R1\\A"));            /* a directory: files gives 5 */
    CHECK(is("file.txt", OS2PATH_FILE, "C:\\H10R1\\A\\file.txt"));
}

/* The reasons of os2name_canonico keep their meaning for a file (Spec S12, R4). */
static void reasons(void)
{
    char longc[300];

    CHECK_EQ(os2path_cwd_init(&cwd, &contrast_map), 0);
    CHECK_EQ(r("", OS2PATH_FILE), OS2NAME_VACIO);
    CHECK_EQ(r("C:", OS2PATH_FILE), OS2NAME_VACIO);
    CHECK_EQ(r("\\", OS2PATH_FILE), OS2NAME_VACIO);
    CHECK_EQ(r("C:\\", OS2PATH_FILE), OS2NAME_VACIO);
    CHECK_EQ(r("F:X", OS2PATH_FILE), OS2NAME_UNIDAD);
    CHECK_EQ(r("1:X", OS2PATH_FILE), OS2NAME_CARACTER);
    CHECK_EQ(r("A*.TXT", OS2PATH_FILE), OS2NAME_COMODIN);
    CHECK_EQ(r("A*\\X", OS2PATH_FILE), OS2NAME_COMODIN);
    CHECK_EQ(r("A?", OS2PATH_FILE), OS2NAME_COMODIN);
    CHECK_EQ(r("A|B", OS2PATH_FILE), OS2NAME_CARACTER);
    CHECK_EQ(r("X:Y:Z", OS2PATH_FILE), OS2NAME_UNIDAD);
    CHECK_EQ(r("C:Y:Z", OS2PATH_FILE), OS2NAME_CARACTER);
    CHECK_EQ(r(".", OS2PATH_FILE), OS2NAME_DIRECTORIO);
    CHECK_EQ(r("..", OS2PATH_FILE), OS2NAME_DIRECTORIO);   /* at the root as well */
    CHECK_EQ(r("SUB\\..", OS2PATH_FILE), OS2NAME_DIRECTORIO);
    CHECK_EQ(r("A\\\\B", OS2PATH_FILE), OS2NAME_RUTA);
    memset(longc, 'A', sizeof longc);
    longc[256] = 0;
    CHECK_EQ(r(longc, OS2PATH_FILE), OS2NAME_LARGO);       /* a component of 256 */
    longc[255] = 0;
    CHECK_EQ(r(longc, OS2PATH_FILE), OS2NAME_OK);          /* 255: the limit of a component */
    CHECK_EQ(out_len, 3u + 255u);
    longc[255] = 'A';
    longc[100] = '\\';
    longc[200] = '\\';
    longc[256] = 0;
    CHECK_EQ(r(longc, OS2PATH_FILE), OS2NAME_OK);          /* «C:\\» and 256: CCHMAXPATH - 1 */
    CHECK_EQ(out_len, 259);
    longc[256] = 'A';
    longc[257] = 0;
    CHECK_EQ(r(longc, OS2PATH_FILE), OS2NAME_LARGO);       /* one more */
    longc[257] = 'A';
    longc[260] = 0;
    CHECK_EQ(r(longc, OS2PATH_FILE), OS2NAME_LARGO);       /* CCHMAXPATH bytes */
    /* The full path past CCHMAXPATH - 1 through the current directory. */
    longc[100] = 'A';
    longc[200] = 'A';
    longc[150] = 0;
    CHECK_EQ(cd(longc), OS2NAME_OK);
    longc[150] = 'A';
    longc[120] = 0;
    CHECK_EQ(r(longc, OS2PATH_FILE), OS2NAME_LARGO);
    /* Patterns: a wildcard in the last component only. */
    CHECK_EQ(os2path_cwd_init(&cwd, &contrast_map), 0);
    CHECK(is("H10R1\\*.*", OS2PATH_PATTERN, "C:\\H10R1\\*.*"));
    CHECK(is("SUB\\.", OS2PATH_PATTERN, "C:\\SUB"));
    CHECK_EQ(r("H1*\\*.*", OS2PATH_PATTERN), OS2NAME_RUTA);
    CHECK_EQ(r("\\", OS2PATH_PATTERN), OS2NAME_VACIO);
    CHECK_EQ(r("A*", OS2PATH_DIRECTORY), OS2NAME_RUTA);
}

static void neutral(void)
{
    char n[OS2PATH_NEUTRAL_MAX];
    uint32_t len;

    len = os2path_to_neutral(&default_map, "C:\\", 3, n);
    CHECK(len == 4 && memcmp(n, "/ram", 4) == 0);
    len = os2path_to_neutral(&default_map, "E:\\H10A\\E.TXT", 13, n);
    CHECK(len == 16 && memcmp(n, "/disk/H10A/E.TXT", 16) == 0);
    len = os2path_to_neutral(&default_map, "D:\\HELLO.EXE", 12, n);
    CHECK(len == 17 && memcmp(n, "/bootfs/HELLO.EXE", 17) == 0);
    CHECK_EQ(os2path_to_neutral(&default_map, "F:\\X", 4, n), 0);
    CHECK_EQ(os2path_to_neutral(&default_map, "C:X", 3, n), 0);
    /* Two letters on one volume give the same neutral path (D-344, precision 7). */
    len = os2path_to_neutral(&contrast_map, "C:\\H10R1\\B.TXT", 14, n);
    CHECK(len == 17 && memcmp(n, "/disk/H10R1/B.TXT", 17) == 0);
    len = os2path_to_neutral(&contrast_map, "E:\\H10R1\\B.TXT", 14, n);
    CHECK(len == 17 && memcmp(n, "/disk/H10R1/B.TXT", 17) == 0);
}

/* A child copies the drives of its parent at DosExecPgm; later changes of either do not reach the other. */
static void inheritance(void)
{
    struct os2path_cwd parent, child;

    CHECK_EQ(os2path_cwd_init(&cwd, &contrast_map), 0);
    CHECK_EQ(cd("C:\\H10R1\\A"), OS2NAME_OK);
    CHECK_EQ(cd("E:\\H10A"), OS2NAME_OK);
    CHECK_EQ(os2path_set_disk(&cwd, &contrast_map, 5), 0);
    parent = cwd;
    child = parent;   /* what os2 does at DosExecPgm */
    cwd = child;
    CHECK_EQ(os2path_query_disk(&cwd), 5);
    CHECK(dir_is(3, "H10R1\\A"));
    CHECK(dir_is(5, "H10A"));
    CHECK_EQ(cd("C:Sub"), OS2NAME_OK);
    CHECK_EQ(cd("E:\\"), OS2NAME_OK);
    CHECK_EQ(os2path_set_disk(&cwd, &contrast_map, 3), 0);
    child = cwd;
    cwd = parent;
    CHECK_EQ(os2path_query_disk(&cwd), 5);
    CHECK(dir_is(3, "H10R1\\A"));
    CHECK(dir_is(5, "H10A"));
    cwd = child;
    CHECK(dir_is(3, "H10R1\\A\\Sub"));
    CHECK(dir_is(5, ""));
}

/* ---- an object of either kind: DosDelete and DosQueryPathInfo (Spec SG, R2) */

static void objects(void)
{
    CHECK_EQ(os2path_cwd_init(&cwd, &contrast_map), 0);
    /* The root and a directory have a name, as for DosSetCurrentDir. */
    CHECK(is("\\", OS2PATH_OBJECT, "C:\\"));
    CHECK(is("C:\\", OS2PATH_OBJECT, "C:\\"));
    CHECK(is("H10R1\\..", OS2PATH_OBJECT, "C:\\"));
    CHECK(is("H10R1\\.", OS2PATH_OBJECT, "C:\\H10R1"));
    CHECK(is("H10R1/A.TXT", OS2PATH_OBJECT, "C:\\H10R1\\A.TXT"));
    /* The reasons that Spec SG, 5, tells apart. */
    CHECK_EQ(r("", OS2PATH_OBJECT), OS2NAME_VACIO);
    CHECK_EQ(r("*.TXT", OS2PATH_OBJECT), OS2NAME_COMODIN);
    CHECK_EQ(r("A?\\B", OS2PATH_OBJECT), OS2NAME_COMODIN);
    CHECK_EQ(r("H10R1\\", OS2PATH_OBJECT), OS2NAME_RUTA);
    CHECK_EQ(r("..", OS2PATH_OBJECT), OS2NAME_RUTA);
    CHECK_EQ(r("Q:\\A", OS2PATH_OBJECT), OS2NAME_UNIDAD);
    CHECK_EQ(r("A|B", OS2PATH_OBJECT), OS2NAME_CARACTER);
    CHECK(os2path_is_device("con", 3));
    CHECK(!os2path_is_device("CON.", 4));
    CHECK(!os2path_is_device("COM", 3));
    CHECK(!os2path_is_device("CO", 2));
}

/* What os2 asks after a refusal of files (Spec SG, R4). */
static void below_and_dots(void)
{
#define BELOW(a, top) os2path_below(a, (uint32_t)strlen(a), top, (uint32_t)strlen(top))
#define DOTS(s) os2path_ends_in_dots(s, (uint32_t)strlen(s))
    CHECK(BELOW("/disk/A", "/disk/A"));
    CHECK(BELOW("/disk/a/B/C", "/DISK/A/b"));
    CHECK(BELOW("/disk/A./B", "/disk/A"));
    CHECK(BELOW("/disk/A", "/disk/A."));
    CHECK(BELOW("/disk/A", "/disk"));
    CHECK(!BELOW("/disk/AB", "/disk/A"));
    CHECK(!BELOW("/disk/A", "/disk/A/B"));
    CHECK(!BELOW("/disk", "/disk/A"));
    CHECK(!BELOW("/ram/A", "/disk/A"));
    CHECK(!BELOW("/disk/A.B", "/disk/A"));
    CHECK(DOTS("."));
    CHECK(DOTS(".."));
    CHECK(DOTS("E:."));
    CHECK(DOTS("E:\\D\\.."));
    CHECK(DOTS("D/."));
    CHECK(!DOTS("D."));
    CHECK(!DOTS("D.."));
    CHECK(!DOTS("..."));
    CHECK(!DOTS("D"));
    CHECK(!DOTS(""));
}

int main(void)
{
    PRUEBA(initial);
    PRUEBA(observed_sequence);
    PRUEBA(observed_files);
    PRUEBA(reasons);
    PRUEBA(neutral);
    PRUEBA(inheritance);
    PRUEBA(objects);
    PRUEBA(below_and_dots);
    return PRUEBA_FIN();
}
