/*
 * Host tests of the volumes of lib/files (Spec H7, R1; D-280 to D-283, D-288,
 * D-289): the mounts and the paths, the name rules of ram (the form written at
 * creation, compared ignoring ASCII case; Spec H7, «Decisiones de
 * implementación aceptadas (R1)»), the read-only volume bootfs over a CPIO,
 * the holds of D-289 and the invariant of D-280 (2): the loader and DosOpen
 * read the same bytes of every file of the bootfs.
 *
 * The bootfs of the tests is a CPIO newc built here. With an argument, the
 * invariant is also checked on that CPIO file (the archive of an image:
 * scripts/test-h7.sh passes it).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bootfs.h"
#include "cpio.h"
#include "files.h"
#include "prueba.h"
#include "ram.h"

int prueba_fallas;
int prueba_checks;

#define PIDS 8u
#define RANURAS 4u
#define LIMITE 0x8000u

#define RW (GEN_OBJREF_MODE_READ | GEN_OBJREF_MODE_WRITE)
#define R GEN_OBJREF_MODE_READ
#define W GEN_OBJREF_MODE_WRITE
#define DR GEN_OBJREF_MODE_DENY_READ
#define DW GEN_OBJREF_MODE_DENY_WRITE
#define ABRE GEN_OBJREF_OPEN_EXISTING
#define CREA (GEN_OBJREF_OPEN_EXISTING | GEN_OBJREF_OPEN_CREATE)
#define SOLO_CREA GEN_OBJREF_OPEN_CREATE
#define REEMPLAZA (GEN_OBJREF_OPEN_REPLACE | GEN_OBJREF_OPEN_CREATE)

/* Spec H10, H10a: the identifier and the file of the last hold. */
static uint32_t ret_id;
static uint64_t ret_archivo, ret_tam;

static uint8_t datos[FILES_BLOQUES(LIMITE) * FILES_BLOQUE];
static uint32_t sig[FILES_BLOQUES(LIMITE)];
static uint32_t vigente[PIDS];
static struct files_reserva reserva[PIDS * RANURAS];
static struct files_fs fs;

/* files_libre, which must answer OK here (BUG-022). */
static uint64_t free_bytes(uint32_t v)
{
    uint64_t bytes = 0;

    CHECK_EQ(files_libre(&fs, v, &bytes), OS_OK);
    return bytes;
}
static struct files_ram ram;
static struct files_bootfs bootfs;
static uint32_t vol_ram, vol_boot;

/* PID index 1 to 3, generation 1 (D-132). */
static const os_procid_t P1 = { 0x100000001ull }, P2 = { 0x100000002ull }, P3 = { 0x100000003ull };

/* --- A CPIO newc ---------------------------------------------------------------------- */

static uint8_t cpio[4096];
static size_t cpio_len;

static void campo8(uint8_t *p, uint32_t v)
{
    static const char hex[] = "0123456789ABCDEF";
    int i;

    for (i = 7; i >= 0; i--) {
        p[i] = (uint8_t)hex[v & 0xFu];
        v >>= 4;
    }
}

static void entrada_cpio(const char *nombre, const char *contenido, uint32_t n)
{
    uint32_t nl = (uint32_t)strlen(nombre) + 1, i;
    uint8_t *h = cpio + cpio_len;

    memcpy(h, "070701", 6);
    for (i = 0; i < 13; i++)
        campo8(h + 6 + 8 * i, i == 6 ? n : i == 11 ? nl : 0);
    memcpy(h + 110, nombre, nl);
    cpio_len += (110 + nl + 3) & ~3u;
    memcpy(cpio + cpio_len, contenido, n);
    cpio_len += (n + 3) & ~3u;
}

static void armar_cpio(void)
{
    cpio_len = 0;
    entrada_cpio("hello.exe", "MZ hola desde el bootfs", 23);
    entrada_cpio("WTOUCH.EXE", "MZ wtouch", 9);
    entrada_cpio("lib/OCULTO.DLL", "MZ oculto", 9);   /* not in the root: no file of the volume */
    entrada_cpio("VACIO.DAT", "", 0);
    entrada_cpio("z", "Z", 1);   /* a name of one byte, and the last letter */
    entrada_cpio("TRAILER!!!", "", 0);
}

/* --- Setup ----------------------------------------------------------------------------- */

static void preparar(void)
{
    struct files_pfs pfs;

    files_init(&fs, vigente, reserva, PIDS, RANURAS);
    files_ram_init(&ram, LIMITE, datos, sig);
    files_ram_pfs(&ram, &pfs);
    CHECK_EQ(files_montar(&fs, "ram", 3, &pfs, &vol_ram), OS_OK);
    armar_cpio();
    files_bootfs_init(&bootfs, cpio, cpio_len);
    files_bootfs_pfs(&bootfs, &pfs);
    CHECK_EQ(files_montar(&fs, "bootfs", 6, &pfs, &vol_boot), OS_OK);
}

static os_handle_t hd(uint32_t i)
{
    return os_handle_make(i, 1);
}

static enum os_status abrir(os_procid_t p, uint32_t h, const char *ruta, uint32_t d, uint32_t modo, uint64_t cb,
                            uint32_t *accion)
{
    os_objid_t obj;
    uint32_t der, acc;

    return files_abrir(&fs, p, hd(h), ruta, (uint32_t)strlen(ruta), d, modo, cb, 0, &obj, &der, accion ? accion : &acc);
}

static enum os_status retener(os_procid_t p, const char *ruta, uint32_t modo)
{
    return files_retener(&fs, p, ruta, (uint32_t)strlen(ruta), modo, &ret_id, &ret_archivo, &ret_tam);
}

/* --- Mounts and paths ----------------------------------------------------------------- */

static void montajes(void)
{
    struct files_pfs pfs;
    uint32_t v;

    preparar();
    files_ram_pfs(&ram, &pfs);
    CHECK_EQ(files_montar(&fs, "", 0, &pfs, &v), OS_INVALID_ARGUMENT);
    CHECK_EQ(files_montar(&fs, "a/b", 3, &pfs, &v), OS_INVALID_ARGUMENT);
    CHECK_EQ(files_montar(&fs, "abcdefghijklmnop", 16, &pfs, &v), OS_INVALID_ARGUMENT);
    CHECK_EQ(files_montar(&fs, "ram", 3, &pfs, &v), OS_INVALID_ARGUMENT);   /* already mounted */
    CHECK_EQ(files_montar(&fs, "abcdefghijklmno", 15, &pfs, &v), OS_OK);
    CHECK_EQ(v, 2);
    CHECK_EQ(files_montar(&fs, "otro", 4, &pfs, &v), OS_OK);
    CHECK_EQ(files_montar(&fs, "mas", 3, &pfs, &v), OS_QUOTA_EXCEEDED);
    CHECK_EQ(vol_ram, 0);
    CHECK_EQ(vol_boot, 1);
}

static void rutas(void)
{
    preparar();
    CHECK_EQ(abrir(P1, 1, "/ram/X", CREA, RW, 0, 0), OS_OK);
    CHECK_EQ(abrir(P1, 2, "/ram", ABRE, R, 0, 0), OS_INVALID_ARGUMENT);
    CHECK_EQ(abrir(P1, 2, "ram/X", ABRE, R, 0, 0), OS_INVALID_ARGUMENT);
    CHECK_EQ(abrir(P1, 2, "//X", ABRE, R, 0, 0), OS_INVALID_ARGUMENT);
    CHECK_EQ(abrir(P1, 2, "/ram/", ABRE, R, 0, 0), OS_INVALID_ARGUMENT);
    /* Spec H10, H10b: a path has components; ram has no directory A. */
    CHECK_EQ(abrir(P1, 2, "/ram/A/B", CREA, RW, 0, 0), OS_PATH_NOT_FOUND);
    CHECK_EQ(abrir(P1, 2, "/ram/X/B", CREA, RW, 0, 0), OS_PATH_NOT_FOUND);   /* X is a file */
    CHECK_EQ(abrir(P1, 2, "/ram//X", ABRE, R, 0, 0), OS_INVALID_ARGUMENT);   /* an empty component */
    CHECK_EQ(abrir(P1, 2, "/nada/X", ABRE, R, 0, 0), OS_NO_VOLUME);   /* H9b R2: was NOT_FOUND */
    CHECK_EQ(abrir(P1, 2, "/RAM/X", ABRE, R, 0, 0), OS_NO_VOLUME);   /* volume names are exact; H9b R2: was NOT_FOUND */
    CHECK_EQ(files_abrir(&fs, P1, hd(2), "/ram/X\0Y", 8, ABRE, R, 0, 0, &(os_objid_t){ 0 }, &(uint32_t){ 0 },
                         &(uint32_t){ 0 }),
             OS_INVALID_ARGUMENT);   /* a zero byte in the name */
    CHECK_EQ(abrir(P1, 2, "/ram/X", ABRE, 0, 0, 0), OS_INVALID_ARGUMENT);   /* no access */
    CHECK_EQ(abrir(P1, 2, "/ram/X", ABRE | GEN_OBJREF_OPEN_REPLACE, R, 0, 0), OS_INVALID_ARGUMENT);
    CHECK_EQ(abrir(P1, 2, "/ram/X", ABRE, R | 0x40u, 0, 0), OS_INVALID_ARGUMENT);
    CHECK_EQ(abrir(P1, 2, "/ram/X", ABRE, R | GEN_OBJREF_MODE_DEVICE, 0, 0), OS_NOT_SUPPORTED);
    CHECK_EQ(abrir(P1, 2, "/ram/X", 0, R, 0, 0), OS_ALREADY_EXISTS);
    CHECK_EQ(abrir(P1, 2, "/ram/Y", 0, R, 0, 0), OS_NOT_FOUND);
    CHECK_EQ(fs.refs.n, 1);
}

/* The edges of a path (264 bytes, FILES_RUTA_MAX) and of the size a PFS declares (tam_max). */
static void bordes(void)
{
    static const struct files_capacidades chica = { 0, FILES_CONSERVA_ESCRITO, FILES_COMPARA_ASCII, 255, 100, 0 };
    static char ruta[300];
    struct files_pfs pfs;
    uint32_t v;
    os_objid_t obj;
    uint32_t der, acc;

    preparar();
    files_ram_pfs(&ram, &pfs);
    pfs.cap = &chica;
    CHECK_EQ(files_montar(&fs, "abcdefghijklmno", 15, &pfs, &v), OS_OK);
    /* «/» + 15 + «/» + 247 = 264 bytes: admitted; 265 (a name of 248): INVALID_ARGUMENT. */
    memcpy(ruta, "/abcdefghijklmno/", 17);
    memset(ruta + 17, 'n', sizeof ruta - 17);
    CHECK_EQ(files_abrir(&fs, P1, hd(1), ruta, 264, CREA, RW, 0, 0, &obj, &der, &acc), OS_OK);
    CHECK_EQ(files_abrir(&fs, P1, hd(2), ruta, 265, CREA, RW, 0, 0, &obj, &der, &acc), OS_INVALID_ARGUMENT);
    /* cbFile up to tam_max (100) and not one more. */
    CHECK_EQ(abrir(P1, 3, "/abcdefghijklmno/T", CREA, RW, 100, 0), OS_OK);
    CHECK_EQ(abrir(P1, 4, "/abcdefghijklmno/U", CREA, RW, 101, 0), OS_NO_MEMORY);
    CHECK_EQ(abrir(P1, 4, "/abcdefghijklmno/T", REEMPLAZA, RW, 101, 0), OS_NO_MEMORY);
    /* A hold with the path of 264 bytes (the file of handle 1); 265, INVALID_ARGUMENT. */
    files_cerrar(&fs, P1, hd(1));
    CHECK_EQ(files_retener(&fs, P2, ruta, 264, R | DW, &ret_id, &ret_archivo, &ret_tam), OS_OK);
    CHECK_EQ(files_retener(&fs, P2, ruta, 265, R | DW, &ret_id, &ret_archivo, &ret_tam), OS_INVALID_ARGUMENT);
    /* files.exists (Spec H7, R2) with the same edges. */
    CHECK_EQ(files_existe(&fs, ruta, 264, &v), OS_OK);
    CHECK_EQ(files_existe(&fs, ruta, 265, &v), OS_INVALID_ARGUMENT);
    /* H9b R2 (D-332, precision of 12 December 2026): a name of 256 bytes on a
     * volume of 255 is NAME_RANGE in open, hold and exists; 255 is admitted.
     * A path over FILES_RUTA_MAX stays INVALID_ARGUMENT (above). */
    {
        char larga[5 + 256];

        memcpy(larga, "/ram/", 5);
        memset(larga + 5, 'L', 256);
        CHECK_EQ(files_abrir(&fs, P1, hd(7), larga, 5 + 256, CREA, RW, 0, 0, &obj, &der, &acc), OS_NAME_RANGE);
        CHECK_EQ(files_retener(&fs, P2, larga, 5 + 256, R, &ret_id, &ret_archivo, &ret_tam), OS_NAME_RANGE);
        CHECK_EQ(files_existe(&fs, larga, 5 + 256, &v), OS_NAME_RANGE);
        CHECK_EQ(files_abrir(&fs, P1, hd(7), larga, 5 + 255, CREA, RW, 0, 0, &obj, &der, &acc), OS_OK);
        files_cerrar(&fs, P1, hd(7));
        /* Without «/» or a zero byte first: INVALID_ARGUMENT before the length. */
        larga[5 + 100] = 0;
        CHECK_EQ(files_existe(&fs, larga, 5 + 256, &v), OS_INVALID_ARGUMENT);
    }
    /* «z» and «Z» are the same name: the edge of the ASCII letters (D-282). */
    CHECK_EQ(abrir(P1, 5, "/ram/z", CREA, RW, 0, 0), OS_OK);
    CHECK_EQ(abrir(P1, 6, "/ram/Z", SOLO_CREA, RW, 0, 0), OS_ALREADY_EXISTS);
    CHECK_EQ(abrir(P1, 6, "/bootfs/Z", ABRE, R, 0, 0), OS_OK);
}

/* --- Names of ram (D-282) --------------------------------------------------------------- */

static void nombres_ram(void)
{
    const struct files_archivo *a;
    uint32_t acc = 0, i, n = 0;

    preparar();
    CHECK_EQ(abrir(P1, 1, "/ram/MiArchivo.Txt", CREA, RW, 0, &acc), OS_OK);
    CHECK_EQ(acc, GEN_OBJREF_ACTION_CREATED);
    files_cerrar(&fs, P1, hd(1));
    CHECK_EQ(abrir(P1, 1, "/ram/MIARCHIVO.TXT", ABRE, R, 0, &acc), OS_OK);
    CHECK_EQ(acc, GEN_OBJREF_ACTION_EXISTED);
    files_cerrar(&fs, P1, hd(1));
    CHECK_EQ(abrir(P1, 1, "/ram/miarchivo.txt", REEMPLAZA, RW, 0, &acc), OS_OK);
    CHECK_EQ(acc, GEN_OBJREF_ACTION_REPLACED);
    files_cerrar(&fs, P1, hd(1));
    CHECK_EQ(abrir(P1, 1, "/ram/mIaRcHiVo.tXt", SOLO_CREA, RW, 0, 0), OS_ALREADY_EXISTS);
    /* One file, with the name as it was written when it was created. */
    for (i = 0; i < FILES_MAX_ARCHIVOS; i++)
        n += files_ram_archivo(&ram, i) != 0;
    CHECK_EQ(n, 1);
    a = files_ram_archivo(&ram, 0);
    CHECK(a != 0);
    if (a != 0) {
        CHECK_EQ(a->largo, 13);
        CHECK(memcmp(a->nombre, "MiArchivo.Txt", 13) == 0);
    }
    CHECK(files_ram_archivo(&ram, 1) == 0);
    CHECK(files_ram_archivo(&ram, FILES_MAX_ARCHIVOS) == 0);
    /* Only ASCII letters fold: «é» (0xE9) and «É» (0xC9) are two names. */
    CHECK_EQ(abrir(P1, 1, "/ram/\xE9", CREA, RW, 0, 0), OS_OK);
    CHECK_EQ(abrir(P1, 2, "/ram/\xC9", SOLO_CREA, RW, 0, 0), OS_OK);
    CHECK_EQ(abrir(P1, 3, "/ram/[", SOLO_CREA, RW, 0, 0), OS_OK);
    CHECK_EQ(abrir(P1, 4, "/ram/{", SOLO_CREA, RW, 0, 0), OS_OK);   /* 0x5B and 0x7B are not a pair */
    CHECK_EQ(abrir(P1, 5, "/ram/@", SOLO_CREA, RW, 0, 0), OS_OK);
    CHECK_EQ(abrir(P1, 6, "/ram/`", SOLO_CREA, RW, 0, 0), OS_OK);
}

/* --- The volume bootfs (D-280, D-288; D-289, 4) ---------------------------------------- */

static void bootfs_solo_lectura(void)
{
    uint8_t b[64];
    uint64_t n = 0;
    int64_t fin = 0;
    uint32_t acc = 0;

    preparar();
    CHECK_EQ(abrir(P1, 1, "/bootfs/HELLO.EXE", ABRE, R | DW, 0, &acc), OS_OK);
    CHECK_EQ(acc, GEN_OBJREF_ACTION_EXISTED);
    CHECK_EQ(files_leer(&fs, os_procid_index(P1), hd(1), b, sizeof b, &n), OS_OK);
    CHECK_EQ(n, 23);
    CHECK(memcmp(b, "MZ hola desde el bootfs", 23) == 0);
    CHECK_EQ(files_mover(&fs, os_procid_index(P1), hd(1), 0, 2, &fin), OS_OK);
    CHECK_EQ(fin, 23);
    CHECK_EQ(files_escribir(&fs, os_procid_index(P1), 0, hd(1), b, 1, 1, 0, &n), OS_ACCESS_DENIED);
    /* An existing file: the sharing first (handle 1 denies write: 32), then the
     * read-only volume (write access or replace: 5); read with create, the existing file. */
    CHECK_EQ(abrir(P1, 2, "/bootfs/hello.exe", ABRE, RW, 0, 0), OS_BUSY);
    CHECK_EQ(abrir(P1, 2, "/bootfs/hello.exe", ABRE, W, 0, 0), OS_BUSY);
    CHECK_EQ(abrir(P1, 2, "/bootfs/WTOUCH.EXE", ABRE, RW, 0, 0), OS_ACCESS_DENIED);
    CHECK_EQ(abrir(P1, 2, "/bootfs/wtouch.exe", ABRE, W, 0, 0), OS_ACCESS_DENIED);
    CHECK_EQ(abrir(P1, 2, "/bootfs/hello.exe", REEMPLAZA, R, 0, 0), OS_ACCESS_DENIED);
    CHECK_EQ(abrir(P1, 2, "/bootfs/hello.exe", CREA, R | DR | DW, 0, 0), OS_BUSY);   /* handle 1 holds read */
    CHECK_EQ(abrir(P1, 2, "/bootfs/Hello.Exe", CREA, R, 0, &acc), OS_OK);
    CHECK_EQ(acc, GEN_OBJREF_ACTION_EXISTED);
    /* A missing file: create, 5; open, not found. A file outside the root is not in the volume. */
    CHECK_EQ(abrir(P1, 3, "/bootfs/NUEVO", CREA, RW, 0, 0), OS_ACCESS_DENIED);
    CHECK_EQ(abrir(P1, 3, "/bootfs/NUEVO", ABRE, R, 0, 0), OS_NOT_FOUND);
    CHECK_EQ(abrir(P1, 3, "/bootfs/OCULTO.DLL", ABRE, R, 0, 0), OS_NOT_FOUND);
    /* Spec H10, H10b: the archive directory lib is no directory of the volume. */
    CHECK_EQ(abrir(P1, 3, "/bootfs/lib/OCULTO.DLL", ABRE, R, 0, 0), OS_PATH_NOT_FOUND);
    CHECK_EQ(abrir(P1, 3, "/bootfs/VACIO.DAT", ABRE, R, 0, 0), OS_OK);
    CHECK_EQ(files_leer(&fs, os_procid_index(P1), hd(3), b, sizeof b, &n), OS_OK);
    CHECK_EQ(n, 0);
    CHECK_EQ(free_bytes(vol_boot), 0);
    /* The ram is another volume: the same name is another file. */
    CHECK_EQ(abrir(P1, 4, "/ram/HELLO.EXE", ABRE, R, 0, 0), OS_NOT_FOUND);
}

/* --- Holds (D-289) ------------------------------------------------------------------------- */

static void retenciones(void)
{
    uint32_t i;

    preparar();
    CHECK_EQ(retener(P1, "/bootfs/HELLO.EXE", R | DW), OS_OK);
    /* What ABREEXE saw in ArcaOS: read with deny write or deny none; the rest, 32. */
    CHECK_EQ(abrir(P2, 1, "/bootfs/HELLO.EXE", ABRE, R | DW, 0, 0), OS_OK);
    CHECK_EQ(abrir(P2, 2, "/bootfs/HELLO.EXE", ABRE, R, 0, 0), OS_OK);
    CHECK_EQ(abrir(P2, 3, "/bootfs/HELLO.EXE", ABRE, R | DR, 0, 0), OS_BUSY);
    CHECK_EQ(abrir(P2, 3, "/bootfs/HELLO.EXE", ABRE, R | DR | DW, 0, 0), OS_BUSY);
    CHECK_EQ(abrir(P2, 3, "/bootfs/HELLO.EXE", ABRE, W, 0, 0), OS_BUSY);
    CHECK_EQ(abrir(P2, 3, "/bootfs/HELLO.EXE", ABRE, RW, 0, 0), OS_BUSY);
    /* The hold is of the file, not of the text: another case does not elude it (D-289, 2). */
    CHECK_EQ(abrir(P2, 3, "/bootfs/hello.exe", ABRE, W, 0, 0), OS_BUSY);
    CHECK_EQ(abrir(P2, 3, "/bootfs/HeLLo.ExE", ABRE, R | DR, 0, 0), OS_BUSY);
    /* A file without a hold: write on the read-only volume, 5 (D-289, 4). */
    CHECK_EQ(abrir(P2, 3, "/bootfs/WTOUCH.EXE", ABRE, W, 0, 0), OS_ACCESS_DENIED);
    CHECK_EQ(abrir(P2, 3, "/bootfs/WTOUCH.EXE", ABRE, R | DR, 0, 0), OS_OK);
    /* A second hold of the same EXE (two processes run it). */
    CHECK_EQ(retener(P3, "/bootfs/hello.EXE", R | DW), OS_OK);
    /* A hold against an open object: in both directions (D-254, 2). */
    CHECK_EQ(retener(P3, "/bootfs/WTOUCH.EXE", R | DW), OS_BUSY);   /* handle 3 of P2 denies read */
    CHECK_EQ(abrir(P1, 5, "/ram/DATOS", CREA, RW, 0, 0), OS_OK);
    CHECK_EQ(retener(P3, "/ram/datos", R | DW), OS_BUSY);              /* handle 5 of P1 writes */
    CHECK_EQ(retener(P3, "/ram/datos", R), OS_OK);
    CHECK_EQ(abrir(P2, 6, "/ram/DATOS", ABRE, R | DR, 0, 0), OS_BUSY);  /* the hold reads */
    /* Errors. */
    CHECK_EQ(retener(P1, "/bootfs/HELLO.EXE", RW), OS_ACCESS_DENIED);
    CHECK_EQ(retener(P1, "/bootfs/NADA.EXE", R | DW), OS_NOT_FOUND);
    CHECK_EQ(retener(P1, "/bootfs/HELLO.EXE", DW), OS_INVALID_ARGUMENT);
    CHECK_EQ(retener(P1, "/bootfs/HELLO.EXE", R | GEN_OBJREF_MODE_DEVICE), OS_INVALID_ARGUMENT);
    CHECK_EQ(retener(P1, "", R), OS_INVALID_ARGUMENT);
    CHECK_EQ(retener(P1, "bootfs/HELLO.EXE", R), OS_INVALID_ARGUMENT);
    CHECK_EQ(retener(P1, "/nada/HELLO.EXE", R), OS_NO_VOLUME);   /* H9b R2: was NOT_FOUND */
    /* objref.drop_all does not free a hold; proclife.exit does (D-289, 3). */
    files_cerrar_proceso(&fs, P1);
    files_cerrar_proceso(&fs, P2);
    files_cerrar_proceso(&fs, P3);
    CHECK_EQ(fs.refs.n, 0);
    CHECK_EQ(abrir(P2, 1, "/bootfs/HELLO.EXE", ABRE, R | DR, 0, 0), OS_BUSY);
    files_fin_proceso(&fs, P1);
    CHECK_EQ(abrir(P2, 1, "/bootfs/HELLO.EXE", ABRE, R | DR, 0, 0), OS_BUSY);   /* P3 still holds it */
    files_fin_proceso(&fs, P3);
    CHECK_EQ(abrir(P2, 1, "/bootfs/HELLO.EXE", ABRE, R | DR, 0, 0), OS_OK);
    for (i = 0; i < FILES_MAX_RETENCIONES; i++)
        CHECK(fs.ret[i].usado == 0);
    /* Every hold in use: QUOTA_EXCEEDED, and the end of the process frees them all. */
    files_cerrar(&fs, P2, hd(1));
    for (i = 0; i < FILES_MAX_RETENCIONES; i++)
        CHECK_EQ(retener(P1, "/bootfs/HELLO.EXE", R | DW), OS_OK);
    CHECK_EQ(retener(P2, "/bootfs/HELLO.EXE", R | DW), OS_QUOTA_EXCEEDED);
    files_fin_proceso(&fs, P1);
    CHECK_EQ(retener(P2, "/bootfs/HELLO.EXE", R | DW), OS_OK);
}

/* --- D-280 (2): the loader and DosOpen read the same bytes ------------------------------------ */

static char mayusculas(char c)
{
    return c >= 'a' && c <= 'z' ? (char)(c - 'a' + 'A') : c;
}

/*
 * Every file of the root of the archive a (len bytes): the bytes that the
 * loader reads (the CPIO entry that bootfs_next gives, D-68) against those
 * that files reads through «/bootfs/<NAME>», with the name in upper case as
 * the loader writes the path (lib/os2exec, canonica). Returns the files compared.
 */
static uint32_t mismos_bytes(const uint8_t *a, size_t len)
{
    static uint8_t leido[1 << 20];
    struct files_pfs pfs;
    struct cpio_entry e;
    char ruta[8 + 256];
    size_t pos = 0, i;
    uint32_t vol, comparados = 0, h = 1;
    uint64_t n = 0, total;

    files_init(&fs, vigente, reserva, PIDS, RANURAS);
    files_bootfs_init(&bootfs, a, len);
    files_bootfs_pfs(&bootfs, &pfs);
    CHECK_EQ(files_montar(&fs, "bootfs", 6, &pfs, &vol), OS_OK);
    while (cpio_next(a, len, &pos, &e) == 1) {
        if (e.name_len > 255 || memchr(e.name, '/', e.name_len) != 0)
            continue;
        memcpy(ruta, "/bootfs/", 8);
        for (i = 0; i < e.name_len; i++)
            ruta[8 + i] = mayusculas(e.name[i]);
        CHECK_EQ(files_abrir(&fs, P1, hd(h), ruta, (uint32_t)(8 + e.name_len), ABRE, R | DW, 0, 0, &(os_objid_t){ 0 },
                             &(uint32_t){ 0 }, &(uint32_t){ 0 }),
                 OS_OK);
        total = 0;
        do {
            CHECK_EQ(files_leer(&fs, os_procid_index(P1), hd(h), leido + total,
                                (uint32_t)(sizeof leido - total < 65536 ? sizeof leido - total : 65536), &n),
                     OS_OK);
            total += n;
        } while (n != 0 && total < sizeof leido);
        CHECK_EQ(total, e.size < sizeof leido ? e.size : sizeof leido);
        CHECK(memcmp(leido, e.data, (size_t)total) == 0);
        files_cerrar(&fs, P1, hd(h));
        h = h % 200 + 1;
        comparados++;
    }
    return comparados;
}

/* --- files.exists (Spec H7, R2; D-291, 3) ------------------------------------------ */

static enum os_status existe(const char *ruta, uint32_t *dir)
{
    *dir = 0xEEu;
    return files_existe(&fs, ruta, (uint32_t)strlen(ruta), dir);
}

static void existencia(void)
{
    uint32_t d, acc;

    preparar();
    /* bootfs: the CPIO, with the rule of names of the volume (ASCII case, D-282). */
    CHECK_EQ(existe("/bootfs/hello.exe", &d), OS_OK);
    CHECK_EQ(d, 0);
    CHECK_EQ(existe("/bootfs/HELLO.EXE", &d), OS_OK);
    CHECK_EQ(existe("/bootfs/WTOUCH.EXE", &d), OS_OK);
    CHECK_EQ(existe("/bootfs/NADA.EXE", &d), OS_NOT_FOUND);
    CHECK_EQ(existe("/bootfs/OCULTO.DLL", &d), OS_NOT_FOUND);   /* not in the root */
    CHECK_EQ(existe("/bootfs/lib/OCULTO.DLL", &d), OS_PATH_NOT_FOUND);   /* Spec H10, H10b */
    /* Spec H10, H10b: the root of a volume exists, and is a directory. */
    CHECK_EQ(existe("/bootfs", &d), OS_OK);
    CHECK_EQ(d, 1);
    /* ram: empty, then a file created by an open; a close does not remove it. */
    CHECK_EQ(existe("/ram/HIJOS.EXE", &d), OS_NOT_FOUND);
    CHECK_EQ(abrir(P1, 1, "/ram/Hijos.Exe", CREA, R | W | DW, 0, &acc), OS_OK);
    CHECK_EQ(existe("/ram/HIJOS.EXE", &d), OS_OK);
    files_cerrar(&fs, P1, hd(1));
    CHECK_EQ(existe("/ram/hijos.exe", &d), OS_OK);
    /* Paths that files does not take, and a volume that is not mounted. */
    CHECK_EQ(existe("", &d), OS_INVALID_ARGUMENT);
    CHECK_EQ(existe("bootfs/hello.exe", &d), OS_INVALID_ARGUMENT);
    CHECK_EQ(existe("/bootfs/", &d), OS_INVALID_ARGUMENT);
    CHECK_EQ(existe("/fat/hello.exe", &d), OS_NO_VOLUME);   /* H9b R2: was NOT_FOUND */
    /* It holds nothing: a write-deny open of the same file still works. */
    CHECK_EQ(abrir(P2, 2, "/ram/HIJOS.EXE", GEN_OBJREF_OPEN_EXISTING, R | W | DW, 0, &acc), OS_OK);
}

static void invariante(const char *archivo)
{
    FILE *f;
    uint8_t *a;
    long len;
    uint32_t n;

    armar_cpio();
    CHECK_EQ(mismos_bytes(cpio, cpio_len), 4);   /* hello.exe, WTOUCH.EXE, VACIO.DAT and z */
    if (archivo == 0)
        return;
    f = fopen(archivo, "rb");
    CHECK(f != 0);
    if (f == 0)
        return;
    fseek(f, 0, SEEK_END);
    len = ftell(f);
    fseek(f, 0, SEEK_SET);
    a = malloc((size_t)len);
    CHECK(a != 0 && fread(a, 1, (size_t)len, f) == (size_t)len);
    fclose(f);
    n = mismos_bytes(a, (size_t)len);
    printf("invariante de D-280 (2): %u archivos de %s con los mismos bytes\n", n, archivo);
    CHECK(n > 0);
    free(a);
}

/* --- Reads by hold (Spec H10, H10a; D-343, 1 and 2) --------------------------------- */

/* A PFS whose reads fail: the bootfs of the tests with leer replaced. */
static struct files_pfs pfs_falla_base;
static enum os_status estado_falla = OS_IO_ERROR;

static enum os_status leer_falla(void *ctx, uint32_t id, uint64_t pos, uint8_t *buf, uint32_t n)
{
    (void)ctx;
    (void)id;
    (void)pos;
    (void)buf;
    (void)n;
    return estado_falla;
}

static enum os_status leer_r(os_procid_t p, uint32_t r, uint64_t desde, uint8_t *buf, uint32_t cap, uint64_t *n)
{
    *n = 0xEEEEu;
    return files_leer_retenido(&fs, p, r, desde, buf, cap, n);
}

static void lecturas_retenidas(void)
{
    uint8_t buf[64];
    uint64_t n = 0, archivo;
    uint32_t r, r2, vol_falla, i;
    struct files_pfs pfs;

    preparar();
    /* The whole file, a short buffer, an offset, the end and past it. */
    CHECK_EQ(retener(P1, "/bootfs/hello.exe", R | DW), OS_OK);
    r = ret_id;
    archivo = ret_archivo;
    CHECK(r != 0);
    CHECK_EQ(archivo >> 32, vol_boot);
    CHECK_EQ(ret_tam, 23u);
    memset(buf, 0, sizeof buf);
    CHECK_EQ(leer_r(P1, r, 0, buf, sizeof buf, &n), OS_OK);
    CHECK_EQ(n, 23u);
    CHECK(memcmp(buf, "MZ hola desde el bootfs", 23) == 0);
    CHECK_EQ(leer_r(P1, r, 0, buf, 5, &n), OS_OK);
    CHECK_EQ(n, 5u);
    CHECK(memcmp(buf, "MZ ho", 5) == 0);
    CHECK_EQ(leer_r(P1, r, 20, buf, sizeof buf, &n), OS_OK);
    CHECK_EQ(n, 3u);
    CHECK(memcmp(buf, "tfs", 3) == 0);
    CHECK_EQ(leer_r(P1, r, 23, buf, sizeof buf, &n), OS_OK);
    CHECK_EQ(n, 0u);
    CHECK_EQ(leer_r(P1, r, 0xFFFFFFFFFFFFull, buf, sizeof buf, &n), OS_OK);
    CHECK_EQ(n, 0u);
    CHECK_EQ(leer_r(P1, r, 0, buf, 0, &n), OS_OK);   /* cap 0: nothing */
    CHECK_EQ(n, 0u);
    /* An empty file. */
    CHECK_EQ(retener(P1, "/bootfs/VACIO.DAT", R | DW), OS_OK);
    CHECK_EQ(ret_tam, 0u);
    CHECK_EQ(leer_r(P1, ret_id, 0, buf, sizeof buf, &n), OS_OK);
    CHECK_EQ(n, 0u);
    /* The identity is the file, not the path (D-343, 7). */
    CHECK_EQ(retener(P2, "/bootfs/HELLO.EXE", R | DW), OS_OK);
    CHECK_EQ(ret_archivo, archivo);
    r2 = ret_id;
    CHECK(r2 != r);
    CHECK_EQ(retener(P2, "/bootfs/WTOUCH.EXE", R | DW), OS_OK);
    CHECK(ret_archivo != archivo);
    /* Only the process of the hold reads with it; 0 and out of range are not holds. */
    CHECK_EQ(leer_r(P2, r, 0, buf, sizeof buf, &n), OS_NOT_FOUND);
    CHECK_EQ(n, 0u);
    CHECK_EQ(leer_r(P1, 0, 0, buf, sizeof buf, &n), OS_NOT_FOUND);
    CHECK_EQ(leer_r(P1, FILES_RETENCION_ID(FILES_MAX_RETENCIONES, 1u), 0, buf, sizeof buf, &n), OS_NOT_FOUND);
    CHECK_EQ(leer_r(P1, 0xFFFFu, 0, buf, sizeof buf, &n), OS_NOT_FOUND);
    /* The end of the process frees it; the identifier of a reused entry does not name the new hold. */
    files_fin_proceso(&fs, P1);
    CHECK_EQ(leer_r(P1, r, 0, buf, sizeof buf, &n), OS_NOT_FOUND);
    for (i = 0; i < 4; i++)
        CHECK_EQ(retener(P1, "/bootfs/z", R), OS_OK);
    CHECK_EQ(leer_r(P1, r, 0, buf, sizeof buf, &n), OS_NOT_FOUND);
    CHECK_EQ(leer_r(P2, r2, 0, buf, sizeof buf, &n), OS_OK);   /* the hold of P2 lives on */
    CHECK_EQ(n, 23u);
    /* A hold without read access does not read. */
    CHECK_EQ(abrir(P3, 1, "/ram/solo", CREA, RW, 0, 0), OS_OK);
    files_cerrar(&fs, P3, hd(1));
    CHECK_EQ(retener(P3, "/ram/solo", W), OS_OK);
    CHECK_EQ(leer_r(P3, ret_id, 0, buf, sizeof buf, &n), OS_ACCESS_DENIED);
    CHECK_EQ(n, 0u);
    /* An empty file of ram, held for reading too. */
    CHECK_EQ(retener(P3, "/ram/solo", R), OS_OK);
    CHECK_EQ(leer_r(P3, ret_id, 0, buf, sizeof buf, &n), OS_OK);
    CHECK_EQ(n, 0u);
    /* A failure of the PFS reaches the caller unchanged, with 0 bytes (D-332, 3). */
    files_bootfs_pfs(&bootfs, &pfs_falla_base);
    pfs = pfs_falla_base;
    pfs.leer = leer_falla;
    CHECK_EQ(files_montar(&fs, "falla", 5, &pfs, &vol_falla), OS_OK);
    CHECK_EQ(retener(P3, "/falla/hello.exe", R | DW), OS_OK);
    CHECK_EQ(ret_archivo >> 32, vol_falla);
    CHECK_EQ(leer_r(P3, ret_id, 0, buf, sizeof buf, &n), OS_IO_ERROR);
    CHECK_EQ(n, 0u);
    estado_falla = OS_CORRUPT;
    CHECK_EQ(leer_r(P3, ret_id, 0, buf, sizeof buf, &n), OS_CORRUPT);
    CHECK_EQ(n, 0u);
    /* The end of the file is checked before the PFS: no read, no failure. */
    CHECK_EQ(leer_r(P3, ret_id, 23, buf, sizeof buf, &n), OS_OK);
    CHECK_EQ(n, 0u);
}

/*
 * Enumeration of bootfs (Spec H10, H10b; D-344, 4): the files of the root of
 * the archive in its order, read-only and archive (0x21), with their size;
 * lib/OCULTO.DLL and the trailer are not files of the volume.
 */
static void bootfs_enumeration(void)
{
    struct files_entry e;
    uint32_t cursor = 0, end = 0, n = 0;
    char names[128];
    size_t len = 0;

    preparar();
    names[0] = 0;
    while (files_list(&fs, "/bootfs", 7, &cursor, &e, &end) == OS_OK && !end && n < 10) {
        CHECK_EQ(e.attr, FILES_ATTR_READONLY | FILES_ATTR_ARCHIVE);
        CHECK_EQ(e.allocated, e.size);
        len += (size_t)snprintf(names + len, sizeof names - len, "%s%.*s", n ? " " : "", (int)e.name_len, e.name);
        n++;
    }
    CHECK_EQ(end, 1);
    CHECK(strcmp(names, "hello.exe WTOUCH.EXE VACIO.DAT z") == 0);
    CHECK_EQ(files_list(&fs, "/bootfs/lib", 11, &cursor, &e, &end), OS_PATH_NOT_FOUND);
    CHECK_EQ(files_list(&fs, "/bootfs/z", 9, &cursor, &e, &end), OS_PATH_NOT_FOUND);
}

int main(int argc, char **argv)
{
    montajes();
    rutas();
    bordes();
    nombres_ram();
    bootfs_solo_lectura();
    retenciones();
    existencia();
    lecturas_retenidas();
    bootfs_enumeration();
    invariante(argc > 1 ? argv[1] : 0);
    printf("%d comprobaciones, %d fallas\n", prueba_checks, prueba_fallas);
    return prueba_fallas != 0;
}
