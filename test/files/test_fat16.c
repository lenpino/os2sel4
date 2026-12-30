/*
 * Host tests of the FAT16 PFS (lib/files/fat16.c) and of the error path of
 * pfs.h through the LFS (Spec H9, «H9b», R2; D-318, D-321, D-330, D-332).
 *
 * The disk is the template of test/fixtures/h9/plantilla/ in RAM, opened
 * with blq_particion_abrir as files will open it in R3, so the PFS sees the
 * view of the partition only. The disk counts the reads, refuses every write
 * (the PFS must never write) and can inject BLQ_ERROR_DISPOSITIVO or
 * BLQ_LIMITE on the reads of one absolute LBA.
 *
 * Covered: the six cases of the H9b R1 probe with their neutral statuses
 * (the three known files read whole in the read sizes of H9BOS2.EXE, with
 * the same number of reads as the ArcaOS manifest), the 8.3 names, the
 * entries the directory skips, one mutation per mount rule with its edges,
 * mutations of the directory entries and of the FAT chain (CORRUPT),
 * failures of the device (IO_ERROR with the record of the device kept) and,
 * since H9c R1, a subdirectory in the root (skipped, NOT_FOUND).
 *
 * Layout of the template (fuentes.md, «Regions of the volume…»): the
 * partition starts at disk LBA 63 (the boot sector), FAT1 at 64, the root
 * directory at 566 and the data at 598; 4 sectors per cluster, 64 110
 * clusters. Root entries: 0 H9A.TXT (cluster 2, 40 bytes), 1 VARIOS.TXT
 * (clusters 3 to 13, 22 400 bytes), 2 NOMBRE-L.TXT (cluster 14, 42 bytes),
 * 3 «EA DATA. SF» (cluster 15, 4096 bytes), 4 the end.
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
#ifndef CONOCIDOS
#define CONOCIDOS "test/fixtures/h9/conocidos"
#endif

#define DISCO 257040u
#define PART 256977u
#define BOOT 63u
#define FAT1 64u
#define RAIZ 566u
#define DATOS 598u
#define CLUSTERS 64110u

#define PIDS 4u
#define RANURAS 2u
#define R GEN_OBJREF_MODE_READ
#define W GEN_OBJREF_MODE_WRITE
#define ABRE GEN_OBJREF_OPEN_EXISTING
#define CREA (GEN_OBJREF_OPEN_EXISTING | GEN_OBJREF_OPEN_CREATE)

/* Spec H10, H10a: the identifier and the file of the last hold. */
static uint32_t ret_id;
static uint64_t ret_archivo, ret_tam;

static const os_procid_t P1 = { 0x100000001ull };

/* ---- disk in RAM */

struct ram {
    uint8_t *d;
    unsigned lecturas, escrituras;
    uint64_t falla_lba;        /* reads that include this LBA fail; UINT64_MAX: none */
    enum blq_resultado falla;
};

static struct ram ram;
static uint8_t *plantilla;

static void ram_info(void *ctx, struct blq_info *info)
{
    (void)ctx;
    info->sectores = DISCO;
    info->bytes = BLQ_SECTOR;
}

/* The record of an injected failure: every field recognizable. */
static void diag_inyectado(struct blq_diagnostico *d, uint64_t lba, uint32_t n)
{
    blq_diagnosticar(d, ram.falla, BLQ_OP_LEER, lba, n, BLQ_FASE_DISPOSITIVO + 3, 0x51, 0x40, 1);
}

static enum blq_resultado ram_leer(void *ctx, uint64_t lba, uint32_t n, uint8_t *buf, struct blq_diagnostico *diag)
{
    struct ram *r = ctx;
    enum blq_resultado res;

    r->lecturas++;
    if (r->falla_lba >= lba && r->falla_lba - lba < n) {
        diag_inyectado(diag, lba, n);
        return r->falla;
    }
    res = blq_rango(DISCO, BLQ_OP_LEER, lba, n, diag);
    if (res == BLQ_OK)
        memcpy(buf, r->d + lba * BLQ_SECTOR, (size_t)n * BLQ_SECTOR);
    return res;
}

static enum blq_resultado ram_escribir(void *ctx, uint64_t lba, uint32_t n, const uint8_t *buf,
                                       struct blq_diagnostico *diag)
{
    struct ram *r = ctx;

    (void)buf;
    r->escrituras++;
    blq_diagnosticar(diag, BLQ_ERROR_DISPOSITIVO, BLQ_OP_ESCRIBIR, lba, n, BLQ_FASE_DISPOSITIVO, 0, 0, 0);
    return BLQ_ERROR_DISPOSITIVO;
}

static enum blq_resultado ram_vaciar(void *ctx, struct blq_diagnostico *diag)
{
    struct ram *r = ctx;

    r->escrituras++;
    blq_diagnosticar(diag, BLQ_ERROR_DISPOSITIVO, BLQ_OP_VACIAR, 0, 0, BLQ_FASE_DISPOSITIVO, 0, 0, 0);
    return BLQ_ERROR_DISPOSITIVO;
}

static const struct blq_dispositivo disco = {&ram, ram_info, ram_leer, ram_escribir, ram_vaciar};

static void leer_plantilla(void)
{
    char ruta[1024], linea[256];
    unsigned long long total = 0, a, n;
    FILE *idx, *bin;

    plantilla = ASIGNADO((uint8_t *)calloc(DISCO, BLQ_SECTOR));
    snprintf(ruta, sizeof ruta, "%s/indice.txt", PLANTILLA);
    idx = fopen(ruta, "r");
    snprintf(ruta, sizeof ruta, "%s/sectores.bin", PLANTILLA);
    bin = fopen(ruta, "rb");
    if (idx == NULL || bin == NULL) {
        fprintf(stderr, "no se pudo abrir la plantilla en %s\n", PLANTILLA);
        exit(2);
    }
    while (fgets(linea, sizeof linea, idx) != NULL) {
        if (linea[0] == '#' || sscanf(linea, "sectores %llu", &total) == 1)
            continue;
        if (sscanf(linea, "%llu %llu", &a, &n) == 2 &&
            (total != DISCO || a + n > DISCO || fread(plantilla + a * BLQ_SECTOR, BLQ_SECTOR, n, bin) != n)) {
            fprintf(stderr, "plantilla inválida\n");
            exit(2);
        }
    }
    fclose(idx);
    fclose(bin);
}

/* ---- known files */

struct conocido {
    const char *archivo;
    uint8_t *d;
    size_t n;
};

static struct conocido h9a = {"H9A.TXT", 0, 0}, varios = {"VARIOS.TXT", 0, 0},
                       largo = {"NOMBRE-LARGO-H9A.TXT", 0, 0};

static void leer_conocido(struct conocido *c)
{
    char ruta[1024];
    FILE *f;

    snprintf(ruta, sizeof ruta, "%s/%s", CONOCIDOS, c->archivo);
    f = fopen(ruta, "rb");
    if (f == NULL) {
        fprintf(stderr, "no se pudo abrir %s\n", ruta);
        exit(2);
    }
    c->d = ASIGNADO((uint8_t *)malloc(65536));
    c->n = fread(c->d, 1, 65536, f);
    fclose(f);
}

/* ---- setup */

static struct blq_particion part;
static struct blq_mbr_entrada mbr;
static struct blq_diagnostico diag;
static struct files_fat16 fat;
static uint32_t vigente[PIDS];
static struct files_reserva reserva[PIDS * RANURAS];
static struct files_fs fs;

/* The template again, no failure injected, counters at zero. */
static void reiniciar(void)
{
    if (ram.d == NULL)
        ram.d = ASIGNADO((uint8_t *)malloc((size_t)DISCO * BLQ_SECTOR));
    memcpy(ram.d, plantilla, (size_t)DISCO * BLQ_SECTOR);
    ram.lecturas = ram.escrituras = 0;
    ram.falla_lba = UINT64_MAX;
    ram.falla = BLQ_OK;
}

static void poner16(uint64_t lba, uint32_t off, uint32_t v)
{
    ram.d[lba * BLQ_SECTOR + off] = (uint8_t)v;
    ram.d[lba * BLQ_SECTOR + off + 1] = (uint8_t)(v >> 8);
}

static void poner32(uint64_t lba, uint32_t off, uint32_t v)
{
    poner16(lba, off, v & 0xFFFFu);
    poner16(lba, off + 2, v >> 16);
}

/* FAT1 entry of cluster c (fuentes.md, «FAT16 entries»). */
static void fat_poner(uint32_t c, uint32_t v)
{
    poner16(FAT1 + c * 2u / BLQ_SECTOR, c * 2u % BLQ_SECTOR, v);
}

/* Byte off of root entry e. */
static uint8_t *dir(uint32_t e, uint32_t off)
{
    return ram.d + (uint64_t)RAIZ * BLQ_SECTOR + e * 32u + off;
}

/* Opens the partition of the RAM disk and mounts its volume. */
static enum fat16_montaje montar(void)
{
    if (blq_particion_abrir(&part, &disco, &mbr, &diag) != BLQ_MBR_OK) {
        printf("la partición de la plantilla no se abrió\n");
        exit(2);
    }
    return files_fat16_montar(&fat, &part.vista, &diag);
}

/* Mounts the volume as /disk in a fresh LFS. */
static void preparar(void)
{
    struct files_pfs pfs;
    uint32_t v;

    reiniciar();
    CHECK_EQ(montar(), FAT16_OK);
    files_init(&fs, vigente, reserva, PIDS, RANURAS);
    files_fat16_pfs(&fat, FAT16_MODO_LECTURA, &pfs);   /* D-334 (12): read-only until R3 of H9c */
    CHECK_EQ(files_montar(&fs, "disk", 4, &pfs, &v), OS_OK);
}

static os_handle_t hd(uint32_t i)
{
    return os_handle_make(i, 1);
}

static enum os_status abrir(uint32_t h, const char *ruta, uint32_t d, uint32_t modo)
{
    os_objid_t obj;
    uint32_t der, acc;

    return files_abrir(&fs, P1, hd(h), ruta, (uint32_t)strlen(ruta), d, modo, 0, 0, &obj, &der, &acc);
}

static enum os_status existe(const char *ruta)
{
    uint32_t d;

    return files_existe(&fs, ruta, (uint32_t)strlen(ruta), &d);
}

static uint8_t leido[65536 + 8];

/*
 * Empties the read cache of the PFS (Spec SC, 4.3; D-351, 4): it does not see a
 * disk changed by the test, or a device that starts to fail, behind the
 * mounted volume while it holds a copy. As a new mount of the volume does.
 */
static void forget_copies(void)
{
    uint32_t i;

    for (i = 0; i < FAT16_CACHE_SECTORS; i++)
        fat.cache[i].lba = fat.cache[i].used = 0;
    fat.last_data.lba = 0;
}

/* Reads handle h whole in pieces of cap bytes, as H9BOS2.EXE does: *lecturas
 * counts every io.read, the last one (0 bytes or a failure) included. */
static enum os_status leer_todo(uint32_t h, uint32_t cap, size_t *total, unsigned *lecturas)
{
    uint64_t n;
    enum os_status st;
    static uint8_t trozo[65536];

    *total = 0;
    *lecturas = 0;
    for (;;) {
        st = files_leer(&fs, os_procid_index(P1), hd(h), trozo, cap, &n);
        (*lecturas)++;
        if (st != OS_OK || n == 0)
            return st;
        if (*total + n > 65536)
            return OS_INTERNAL;
        memcpy(leido + *total, trozo, (size_t)n);
        *total += (size_t)n;
    }
}

/* ---- case 1: the known files read whole */

static void caso1_conocidos(void)
{
    static const uint32_t tamanos[6] = {512, 2047, 2048, 2049, 4097, 65536};
    /* Reads of the ArcaOS manifest (docs/investigacion/h9/2026-12-11-h9b-r1/H9B-A.TXT). */
    static const unsigned lect_varios[6] = {45, 12, 12, 12, 7, 2};
    struct {
        const char *ruta;
        const struct conocido *c;
    } casos[3] = {{"/disk/H9A.TXT", &h9a}, {"/disk/VARIOS.TXT", &varios}, {"/disk/NOMBRE-L.TXT", &largo}};
    uint32_t i, t;
    size_t total;
    unsigned lect;

    preparar();
    for (i = 0; i < 3; i++) {
        for (t = 0; t < 6; t++) {
            CHECK_EQ(abrir(1, casos[i].ruta, ABRE, R), OS_OK);
            CHECK_EQ(leer_todo(1, tamanos[t], &total, &lect), OS_OK);
            CHECK_EQ(total, casos[i].c->n);
            CHECK(memcmp(leido, casos[i].c->d, casos[i].c->n) == 0);
            CHECK_EQ(lect, i == 1 ? lect_varios[t] : 2u);
            /* End of the file: another read gives OK with 0 bytes. */
            {
                uint64_t n = 99;

                CHECK_EQ(files_leer(&fs, os_procid_index(P1), hd(1), leido, 16, &n), OS_OK);
                CHECK_EQ(n, 0);
            }
            files_cerrar(&fs, P1, hd(1));
        }
    }
    /* A read from the middle of a cluster across two cluster boundaries. */
    {
        int64_t pos;
        uint64_t n;

        CHECK_EQ(abrir(2, "/disk/VARIOS.TXT", ABRE, R), OS_OK);
        CHECK_EQ(files_mover(&fs, os_procid_index(P1), hd(2), 2047, 0, &pos), OS_OK);
        CHECK_EQ(files_leer(&fs, os_procid_index(P1), hd(2), leido, 4100, &n), OS_OK);
        CHECK_EQ(n, 4100);
        CHECK(memcmp(leido, varios.d + 2047, 4100) == 0);
        /* The last byte, then past the end. */
        CHECK_EQ(files_mover(&fs, os_procid_index(P1), hd(2), -1, 2, &pos), OS_OK);
        CHECK_EQ(files_leer(&fs, os_procid_index(P1), hd(2), leido, 100, &n), OS_OK);
        CHECK_EQ(n, 1);
        CHECK_EQ(leido[0], varios.d[varios.n - 1]);
        CHECK_EQ(files_mover(&fs, os_procid_index(P1), hd(2), 10, 2, &pos), OS_OK);
        CHECK_EQ(files_leer(&fs, os_procid_index(P1), hd(2), leido, 100, &n), OS_OK);
        CHECK_EQ(n, 0);
        files_cerrar(&fs, P1, hd(2));
    }
    CHECK_EQ(ram.escrituras, 0);
    CHECK(memcmp(ram.d, plantilla, (size_t)DISCO * BLQ_SECTOR) == 0);
}

/* ---- cases 2 to 6 of the probe, with their neutral statuses */

static void casos_2_a_6(void)
{
    size_t total;
    unsigned lect;

    preparar();
    /* 2: lower case opens the known file (H9b R1, case 2). */
    CHECK_EQ(abrir(1, "/disk/h9a.txt", ABRE, R), OS_OK);
    CHECK_EQ(leer_todo(1, 512, &total, &lect), OS_OK);
    CHECK_EQ(total, h9a.n);
    CHECK(memcmp(leido, h9a.d, h9a.n) == 0);
    files_cerrar(&fs, P1, hd(1));
    CHECK_EQ(abrir(1, "/disk/Nombre-L.Txt", ABRE, R), OS_OK);
    files_cerrar(&fs, P1, hd(1));
    /* 3: a name over 8.3 (the long name kept in EA DATA. SF): NAME_RANGE, 206
     * in R1; a missing file: NOT_FOUND. */
    CHECK_EQ(abrir(1, "/disk/NOMBRE-LARGO-H9A.TXT", ABRE, R), OS_NAME_RANGE);
    CHECK_EQ(existe("/disk/NOMBRE-LARGO-H9A.TXT"), OS_NAME_RANGE);
    CHECK_EQ(abrir(1, "/disk/FALTA.TXT", ABRE, R), OS_NOT_FOUND);
    CHECK_EQ(existe("/disk/FALTA.TXT"), OS_NOT_FOUND);
    /* 4: EA DATA. SF is BUSY in open, exists and hold, in any case, and its
     * data are never read (D-330; precision of D-332 of 12 December 2026). */
    forget_copies();
    ram.lecturas = 0;
    CHECK_EQ(abrir(1, "/disk/EA DATA. SF", ABRE, R), OS_BUSY);
    CHECK_EQ(ram.lecturas, 1);   /* the root sector, nothing else */
    CHECK_EQ(abrir(1, "/disk/ea data. sf", ABRE, R), OS_BUSY);
    CHECK_EQ(existe("/disk/EA DATA. SF"), OS_BUSY);
    CHECK_EQ(files_retener(&fs, P1, "/disk/EA DATA. SF", 17, R, &ret_id, &ret_archivo, &ret_tam), OS_BUSY);
    /* 5: write access on the read-only volume: ACCESS_DENIED (D-289, 4); the
     * expected difference with ArcaOS, where the volume is writable. */
    CHECK_EQ(abrir(1, "/disk/H9A.TXT", ABRE, W), OS_ACCESS_DENIED);
    CHECK_EQ(abrir(1, "/disk/H9A.TXT", ABRE, R | W), OS_ACCESS_DENIED);
    CHECK_EQ(abrir(1, "/disk/NUEVO.TXT", CREA, R), OS_ACCESS_DENIED);
    /* 6: a volume that is not mounted: NO_VOLUME (15 in R1). */
    CHECK_EQ(abrir(1, "/otro/H9A.TXT", ABRE, R), OS_NO_VOLUME);
    CHECK_EQ(existe("/otro/H9A.TXT"), OS_NO_VOLUME);
    CHECK_EQ(ram.escrituras, 0);
    CHECK(memcmp(ram.d, plantilla, (size_t)DISCO * BLQ_SECTOR) == 0);
}

/* ---- 8.3 names (fuentes.md, «Short names»; H9b R1, case 3) */

static void nombres(void)
{
    preparar();
    /* The edges of 8.3: 8 + 3 and 12 bytes are names; one more is NAME_RANGE. */
    CHECK_EQ(existe("/disk/ABCDEFGH.TXT"), OS_NOT_FOUND);
    CHECK_EQ(existe("/disk/ABCDEFGH"), OS_NOT_FOUND);
    CHECK_EQ(existe("/disk/A.TXT"), OS_NOT_FOUND);
    CHECK_EQ(existe("/disk/A"), OS_NOT_FOUND);
    CHECK_EQ(existe("/disk/ABCDEFGHI"), OS_NAME_RANGE);
    CHECK_EQ(existe("/disk/ABCDEFGHI.TX"), OS_NAME_RANGE);
    CHECK_EQ(existe("/disk/A.TXTX"), OS_NAME_RANGE);
    CHECK_EQ(existe("/disk/ABCDEFGH.TXTX"), OS_NAME_RANGE);   /* 13 bytes: the PFS since H9c R2 */
    CHECK_EQ(existe("/disk/NOMBRE-LARGO-H9C.TXT"), OS_NAME_RANGE);   /* H9c R1, case c: 206 */
    /* Other invalid names: INVALID_NAME (D-334, 2; H9c R1, case f: 123). */
    CHECK_EQ(existe("/disk/A.B.C"), OS_INVALID_NAME);
    CHECK_EQ(existe("/disk/A.B.TXT"), OS_INVALID_NAME);
    CHECK_EQ(existe("/disk/.TXT"), OS_INVALID_NAME);
    CHECK_EQ(existe("/disk/ H9A.TXT"), OS_INVALID_NAME);
    CHECK_EQ(existe("/disk/."), OS_INVALID_NAME);
    /* One final dot is dropped (D-334, 3; H9c R1, «VACIA.»); two stay invalid. */
    CHECK_EQ(existe("/disk/H9A."), OS_NOT_FOUND);
    CHECK_EQ(existe("/disk/VACIA."), OS_NOT_FOUND);
    CHECK_EQ(existe("/disk/H9A.TXT."), OS_OK);
    CHECK_EQ(existe("/disk/h9a.txt."), OS_OK);
    CHECK_EQ(existe("/disk/H9A.TXT.."), OS_INVALID_NAME);
    CHECK_EQ(existe("/disk/H9A.."), OS_INVALID_NAME);
    CHECK_EQ(existe("/disk/ABCDEFGHI."), OS_NAME_RANGE);
    {
        static const char ilegales[] = "\"*+,:;<=>?[\\]|\x01\x1f";
        char ruta[] = "/disk/A?.TXT";
        uint32_t i;

        for (i = 0; ilegales[i] != 0; i++) {
            ruta[7] = ilegales[i];
            CHECK_EQ(existe(ruta), OS_INVALID_NAME);
        }
        /* Legal bytes around them: space inside, «-», «!», 0x7F and 0xE5. */
        ruta[7] = '-';
        CHECK_EQ(existe(ruta), OS_NOT_FOUND);
        ruta[7] = ' ';
        CHECK_EQ(existe(ruta), OS_NOT_FOUND);
        ruta[7] = '!';
        CHECK_EQ(existe(ruta), OS_NOT_FOUND);
        ruta[7] = 0x7F;
        CHECK_EQ(existe(ruta), OS_NOT_FOUND);
        /* An illegal byte in a name too long: INVALID_NAME first, also past
         * 12 bytes (D-334, 2; H9c R1: ABCDEFG+H.TX and NOMBRE+LARGO.TXT give 123). */
        CHECK_EQ(existe("/disk/ABCDEFGH+.TX"), OS_INVALID_NAME);
        CHECK_EQ(existe("/disk/ABCDEFG+H.TX"), OS_INVALID_NAME);
        CHECK_EQ(existe("/disk/NOMBRE+LARGO.TXT"), OS_INVALID_NAME);
        CHECK_EQ(existe("/disk/NOMBRE.LARGO.TXT"), OS_INVALID_NAME);
    }
    /* 0x05 in byte 0 of DIR_Name stands for 0xE5 (p. 23). */
    *dir(0, 0) = 0x05;
    forget_copies();
    CHECK_EQ(existe("/disk/\xe5" "9A.TXT"), OS_OK);
    CHECK_EQ(existe("/disk/H9A.TXT"), OS_NOT_FOUND);
}

/* ---- entries the directory skips (p. 23, 26 and 33) */

static void entradas(void)
{
    /* A free entry (0xE5): skipped, and the next ones are still found. */
    preparar();
    *dir(0, 0) = 0xE5;
    CHECK_EQ(existe("/disk/H9A.TXT"), OS_NOT_FOUND);
    CHECK_EQ(existe("/disk/VARIOS.TXT"), OS_OK);
    /* 0 in byte 0 ends the directory: later entries are not seen. */
    preparar();
    *dir(1, 0) = 0;
    CHECK_EQ(existe("/disk/H9A.TXT"), OS_OK);
    CHECK_EQ(existe("/disk/VARIOS.TXT"), OS_NOT_FOUND);
    CHECK_EQ(existe("/disk/NOMBRE-L.TXT"), OS_NOT_FOUND);
    /* Volume label, long-name and invalid entries with the name of
     * H9A.TXT: none is a file, and they are skipped. A directory with the
     * name gives ACCESS_DENIED (D-334, 5) on an open; since Spec H10, H10b it
     * exists, as a directory. A label with the name of
     * VARIOS.TXT before it does not hide the file. */
    {
        static const uint8_t attrs[] = {0x08, 0x28, 0x0F, 0x3F, 0x18};
        static const uint8_t dirs[] = {0x10, 0x30};
        uint32_t i;

        for (i = 0; i < sizeof attrs; i++) {
            preparar();
            *dir(0, 11) = attrs[i];
            CHECK_EQ(existe("/disk/H9A.TXT"), OS_NOT_FOUND);
            CHECK_EQ(existe("/disk/VARIOS.TXT"), OS_OK);
        }
        for (i = 0; i < sizeof dirs; i++) {
            preparar();
            *dir(0, 11) = dirs[i];
            CHECK_EQ(existe("/disk/H9A.TXT"), OS_OK);
            CHECK_EQ(abrir(1, "/disk/H9A.TXT", ABRE, R), OS_ACCESS_DENIED);
            CHECK_EQ(existe("/disk/VARIOS.TXT"), OS_OK);
        }
        /* Attributes that leave a file: read only, hidden, system, archive. */
        preparar();
        *dir(0, 11) = 0x27;
        CHECK_EQ(existe("/disk/H9A.TXT"), OS_OK);
        preparar();
        memcpy(dir(0, 0), "VARIOS  TXT", 11);
        *dir(0, 11) = 0x08;
        CHECK_EQ(abrir(1, "/disk/VARIOS.TXT", ABRE, R), OS_OK);
        CHECK_EQ(files_leer(&fs, os_procid_index(P1), hd(1), leido, 100, &(uint64_t){0}), OS_OK);
        CHECK(memcmp(leido, varios.d, 100) == 0);
    }
    /* Word 0x14 is not read (D-330): any value leaves NOMBRE-L.TXT as it is. */
    {
        size_t total;
        unsigned lect;

        preparar();
        poner16(RAIZ, 2u * 32u + 0x14u, 0xFFFFu);
        CHECK_EQ(abrir(1, "/disk/NOMBRE-L.TXT", ABRE, R), OS_OK);
        CHECK_EQ(leer_todo(1, 512, &total, &lect), OS_OK);
        CHECK_EQ(total, largo.n);
        CHECK(memcmp(leido, largo.d, largo.n) == 0);
    }
    /* A full root (512 entries, no 0 in byte 0): the last entry is found,
     * and a missing name reads the 32 sectors of the root and nothing more. */
    {
        uint32_t e;
        char nombre[12];

        preparar();
        for (e = 0; e < 512; e++) {
            snprintf(nombre, sizeof nombre, "F%07uTXT", e);
            memcpy(dir(e, 0), e == 511 ? "ULTIMO  TXT" : nombre, 11);
            *dir(e, 11) = 0x20;
            poner16(RAIZ, e * 32u + 26u, 0);
            poner32(RAIZ, e * 32u + 28u, 0);
        }
        CHECK_EQ(existe("/disk/ULTIMO.TXT"), OS_OK);
        CHECK_EQ(existe("/disk/F0000016.TXT"), OS_OK);
        CHECK_EQ(existe("/disk/F0000015.TXT"), OS_OK);
        forget_copies();
        ram.lecturas = 0;
        CHECK_EQ(existe("/disk/FALTA.TXT"), OS_NOT_FOUND);
        CHECK_EQ(ram.lecturas, 32);
    }
    /* The cache (D-351, 3; it replaces «No cache», D-332, 6): a repeated request reads nothing. */
    {
        uint64_t n;
        unsigned antes;

        preparar();
        ram.lecturas = 0;
        CHECK_EQ(existe("/disk/H9A.TXT"), OS_OK);
        CHECK_EQ(existe("/disk/H9A.TXT"), OS_OK);
        CHECK_EQ(ram.lecturas, 1);
        CHECK_EQ(abrir(1, "/disk/H9A.TXT", ABRE, R), OS_OK);
        antes = ram.lecturas;
        CHECK_EQ(files_leer(&fs, os_procid_index(P1), hd(1), leido, 10, &n), OS_OK);
        CHECK_EQ(ram.lecturas - antes, 2);   /* one data sector and one FAT sector */
        CHECK_EQ(files_leer(&fs, os_procid_index(P1), hd(1), leido, 10, &n), OS_OK);
        CHECK_EQ(ram.lecturas - antes, 2);   /* the second one reads nothing */
    }
}

/* ---- mount: one mutation per rule, and the edges */

static enum fat16_montaje montar_con(uint32_t off, uint32_t ancho, uint32_t v)
{
    reiniciar();
    if (ancho == 1)
        ram.d[(uint64_t)BOOT * BLQ_SECTOR + off] = (uint8_t)v;
    else if (ancho == 2)
        poner16(BOOT, off, v);
    else
        poner32(BOOT, off, v);
    return montar();
}

static void montaje(void)
{
    reiniciar();
    CHECK_EQ(montar(), FAT16_OK);
    CHECK_EQ(fat.clusters, CLUSTERS);
    CHECK_EQ(fat.raiz_inicio, RAIZ - BOOT);
    CHECK_EQ(fat.datos_inicio, DATOS - BOOT);
    CHECK_EQ(fat.reservados, FAT1 - BOOT);
    /* Signature (p. 13). */
    CHECK_EQ(montar_con(510, 1, 0x54), FAT16_FIRMA);
    CHECK_EQ(montar_con(511, 1, 0xAB), FAT16_FIRMA);
    /* BS_jmpBoot (p. 9): EB ?? 90 or E9 ?? ??. */
    CHECK_EQ(montar_con(0, 1, 0x00), FAT16_SALTO);
    CHECK_EQ(montar_con(0, 1, 0xEA), FAT16_SALTO);
    CHECK_EQ(montar_con(2, 1, 0x91), FAT16_SALTO);
    CHECK_EQ(montar_con(0, 1, 0xE9), FAT16_OK);
    /* Bytes per sector: only 512 (D-321). */
    CHECK_EQ(montar_con(11, 2, 1024), FAT16_BYTES_SECTOR);
    CHECK_EQ(montar_con(11, 2, 511), FAT16_BYTES_SECTOR);
    CHECK_EQ(montar_con(11, 2, 513), FAT16_BYTES_SECTOR);
    /* Sectors per cluster: a power of 2 (p. 9). */
    CHECK_EQ(montar_con(13, 1, 0), FAT16_SEC_POR_CLUSTER);
    CHECK_EQ(montar_con(13, 1, 3), FAT16_SEC_POR_CLUSTER);
    CHECK_EQ(montar_con(13, 1, 6), FAT16_SEC_POR_CLUSTER);
    CHECK_EQ(montar_con(13, 1, 255), FAT16_SEC_POR_CLUSTER);
    /* FAT12 and FAT32 by the count of clusters (p. 15): 128 sectors per
     * cluster give 2003 clusters; 1 gives 256 442. */
    CHECK_EQ(montar_con(13, 1, 128), FAT16_ES_FAT12);
    CHECK_EQ(montar_con(13, 1, 1), FAT16_ES_FAT32);
    CHECK_EQ(montar_con(13, 1, 2), FAT16_ES_FAT32);   /* 128 221 */
    CHECK_EQ(montar_con(13, 1, 8), FAT16_OK);         /* 32 055 */
    /* The edges of the rule, through BPB_TotSec32: 535 + 4 × 4085 sectors give
     * 4085 clusters (FAT16), one sector less 4084 (FAT12). */
    CHECK_EQ(montar_con(32, 4, 535u + 4u * 4085u), FAT16_OK);
    CHECK_EQ(fat.clusters, 4085);
    CHECK_EQ(montar_con(32, 4, 535u + 4u * 4085u - 1u), FAT16_ES_FAT12);
    /* With 2 sectors per cluster: 65 525 clusters is FAT32, 65 524 is FAT16,
     * refused then because the FAT of 251 sectors holds 64 256 entries. */
    reiniciar();
    ram.d[(uint64_t)BOOT * BLQ_SECTOR + 13] = 2;
    poner32(BOOT, 32, 535u + 2u * 65525u);
    CHECK_EQ(montar(), FAT16_ES_FAT32);
    poner32(BOOT, 32, 535u + 2u * 65525u - 1u);
    CHECK_EQ(montar(), FAT16_FAT_CORTA);
    /* The FAT holds CountofClusters + 2 entries: 64 254 clusters fit, 64 255 not. */
    poner32(BOOT, 32, 535u + 2u * 64254u);
    CHECK_EQ(montar(), FAT16_OK);
    poner32(BOOT, 32, 535u + 2u * 64255u);
    CHECK_EQ(montar(), FAT16_FAT_CORTA);
    /* BUG-019 (test/review/h9_disco.c): a FAT32 BPB, with BPB_RootEntCnt 0
     * and BPB_FATSz16 0, is refused as FAT32 by the type rule, not by the
     * checks of a FAT16 root. 70 000 sectors, 32 reserved, two FATs of 600
     * sectors (BPB_FATSz32), one sector per cluster: 68 768 clusters. */
    {
        uint32_t k;

        reiniciar();
        for (k = 11; k < 90; k++)
            ram.d[(uint64_t)BOOT * BLQ_SECTOR + k] = 0;
        poner16(BOOT, 11, 512);
        ram.d[(uint64_t)BOOT * BLQ_SECTOR + 13] = 1;
        poner16(BOOT, 14, 32);
        ram.d[(uint64_t)BOOT * BLQ_SECTOR + 16] = 2;
        ram.d[(uint64_t)BOOT * BLQ_SECTOR + 21] = 0xF8;
        poner32(BOOT, 32, 70000);
        poner32(BOOT, 36, 600);   /* BPB_FATSz32 */
        poner32(BOOT, 44, 2);     /* BPB_RootClus */
        poner16(BOOT, 48, 1);     /* BPB_FSInfo */
        poner16(BOOT, 50, 6);     /* BPB_BkBootSec */
        CHECK_EQ(montar(), FAT16_ES_FAT32);
        CHECK_EQ(fat.clusters, 68768);
        /* The same geometry with a root of 512 entries: still FAT32 (32 root
         * sectors less, 68 736 clusters). */
        poner16(BOOT, 17, 512);
        CHECK_EQ(montar(), FAT16_ES_FAT32);
        CHECK_EQ(fat.clusters, 68736);
        /* A FAT12 count with a root of 0 entries: FAT12 first, too. */
        poner16(BOOT, 17, 0);
        poner32(BOOT, 32, 32u + 1200u + 4000u);
        CHECK_EQ(montar(), FAT16_ES_FAT12);
        /* The control (as test/review/h9_disco.c): a FAT16 BPB of 60 000
         * sectors, one reserved, two FATs of 240 sectors and 512 root
         * entries mounts. */
        reiniciar();
        for (k = 11; k < 90; k++)
            ram.d[(uint64_t)BOOT * BLQ_SECTOR + k] = 0;
        poner16(BOOT, 11, 512);
        ram.d[(uint64_t)BOOT * BLQ_SECTOR + 13] = 1;
        poner16(BOOT, 14, 1);
        ram.d[(uint64_t)BOOT * BLQ_SECTOR + 16] = 2;
        poner16(BOOT, 17, 512);
        poner16(BOOT, 19, 60000);
        ram.d[(uint64_t)BOOT * BLQ_SECTOR + 21] = 0xF8;
        poner16(BOOT, 22, 240);
        CHECK_EQ(montar(), FAT16_OK);
        CHECK_EQ(fat.clusters, 60000u - 1u - 480u - 32u);
    }
    /* Reserved sectors (p. 9) and FATs (p. 10). */
    CHECK_EQ(montar_con(14, 2, 0), FAT16_RESERVADOS);
    CHECK_EQ(montar_con(14, 2, 2), FAT16_OK);
    CHECK_EQ(fat.raiz_inicio, RAIZ - BOOT + 1);
    CHECK_EQ(montar_con(16, 1, 0), FAT16_NUM_FATS);
    CHECK_EQ(montar_con(16, 1, 1), FAT16_OK);
    CHECK_EQ(fat.raiz_inicio, 1u + 251u);
    /* Root entries (p. 10): 0, or times 32 not a multiple of 512; above 512, too large. */
    CHECK_EQ(montar_con(17, 2, 0), FAT16_RAIZ);
    CHECK_EQ(montar_con(17, 2, 513), FAT16_RAIZ);
    CHECK_EQ(montar_con(17, 2, 8), FAT16_RAIZ);
    CHECK_EQ(montar_con(17, 2, 16), FAT16_OK);
    CHECK_EQ(fat.raiz_sectores, 1);
    CHECK_EQ(montar_con(17, 2, 496), FAT16_OK);
    CHECK_EQ(montar_con(17, 2, 528), FAT16_RAIZ_GRANDE);
    /* Total sectors (p. 10 and 13): both counts 0; more than the partition. */
    CHECK_EQ(montar_con(32, 4, 0), FAT16_TOTAL);
    CHECK_EQ(montar_con(32, 4, PART + 1u), FAT16_TOTAL_FUERA);
    CHECK_EQ(montar_con(32, 4, PART - 3u), FAT16_OK);
    reiniciar();
    poner16(BOOT, 19, 535u + 4u * 4085u);   /* BPB_TotSec16 wins over BPB_TotSec32 */
    poner32(BOOT, 32, 0xFFFFFFFFu);
    CHECK_EQ(montar(), FAT16_OK);
    CHECK_EQ(fat.clusters, 4085);
    CHECK_EQ(fat.total, 535u + 4u * 4085u);
    /* Size of the FAT (p. 14): BPB_FATSz16 0 takes the word at 36, which on
     * FAT16 is BS_DrvNum and the next bytes. */
    reiniciar();
    poner16(BOOT, 22, 0);
    CHECK_EQ(montar(), FAT16_REGIONES);
    poner32(BOOT, 36, 0);
    CHECK_EQ(montar(), FAT16_TAM_FAT);
    poner32(BOOT, 36, 251);
    CHECK_EQ(montar(), FAT16_FATSZ16);
    /* Regions (p. 14): no data sector left. */
    CHECK_EQ(montar_con(32, 4, 535), FAT16_REGIONES);
    CHECK_EQ(montar_con(32, 4, 536), FAT16_ES_FAT12);
    /* The boot sector cannot be read: the record of the view, unchanged. */
    reiniciar();
    CHECK_EQ(blq_particion_abrir(&part, &disco, &mbr, &diag), BLQ_MBR_OK);
    ram.falla_lba = BOOT;
    ram.falla = BLQ_LIMITE;
    memset(&diag, 0, sizeof diag);
    CHECK_EQ(files_fat16_montar(&fat, &part.vista, &diag), FAT16_ERROR_DISPOSITIVO);
    CHECK_EQ(diag.resultado, BLQ_LIMITE);
    CHECK_EQ(diag.fase, BLQ_FASE_DISPOSITIVO + 3);
    CHECK_EQ(diag.error, 0x40);
    CHECK_EQ(ram.escrituras, 0);
}

/* ---- directory entries that contradict the volume: CORRUPT at the lookup */

static void entradas_corruptas(void)
{
    uint64_t n;

    /* First cluster of a file with data: 0, 1 and CountofClusters + 2 are not clusters. */
    {
        static const uint32_t malos[] = {0, 1, CLUSTERS + 2u, 0xFFF7u, 0xFFFFu};
        uint32_t i;

        for (i = 0; i < sizeof malos / sizeof malos[0]; i++) {
            preparar();
            poner16(RAIZ, 26, malos[i]);
            CHECK_EQ(abrir(1, "/disk/H9A.TXT", ABRE, R), OS_CORRUPT);
            CHECK_EQ(existe("/disk/H9A.TXT"), OS_CORRUPT);
            CHECK_EQ(existe("/disk/VARIOS.TXT"), OS_OK);
        }
    }
    /* The last cluster is a cluster: the lookup accepts it; its FAT entry is
     * free, so the read finds the chain broken. */
    preparar();
    poner16(RAIZ, 26, CLUSTERS + 1u);
    CHECK_EQ(abrir(1, "/disk/H9A.TXT", ABRE, R), OS_OK);
    CHECK_EQ(files_leer(&fs, os_procid_index(P1), hd(1), leido, 40, &n), OS_CORRUPT);
    CHECK_EQ(n, 0);
    /* An empty file needs no cluster (p. 17): size 0 with cluster 0 opens and reads 0 bytes. */
    preparar();
    poner16(RAIZ, 26, 0);
    poner32(RAIZ, 28, 0);
    CHECK_EQ(abrir(1, "/disk/H9A.TXT", ABRE, R), OS_OK);
    CHECK_EQ(files_leer(&fs, os_procid_index(P1), hd(1), leido, 40, &n), OS_OK);
    CHECK_EQ(n, 0);
    /* A size larger than the volume: CORRUPT; the size of every cluster: admitted. */
    preparar();
    poner32(RAIZ, 32 + 28, CLUSTERS * 2048u + 1u);
    CHECK_EQ(abrir(1, "/disk/VARIOS.TXT", ABRE, R), OS_CORRUPT);
    preparar();
    poner32(RAIZ, 32 + 28, CLUSTERS * 2048u);
    CHECK_EQ(abrir(1, "/disk/VARIOS.TXT", ABRE, R), OS_OK);
    CHECK_EQ(ram.escrituras, 0);
}

/* ---- the chain in FAT1: CORRUPT at the read */

/* Opens VARIOS.TXT (clusters 3 to 13) and reads n bytes from pos. */
static enum os_status leer_varios(uint64_t pos, uint32_t cap, uint64_t *n)
{
    int64_t p;

    files_cerrar(&fs, P1, hd(1));
    if (abrir(1, "/disk/VARIOS.TXT", ABRE, R) != OS_OK)
        return OS_INTERNAL;
    files_mover(&fs, os_procid_index(P1), hd(1), (int64_t)pos, 0, &p);
    return files_leer(&fs, os_procid_index(P1), hd(1), leido, cap, n);
}

static void cadenas(void)
{
    uint64_t n = UINT64_MAX;   /* no result: leer_varios leaves it as it was if the open fails */
    int64_t p;

    /* A loop (7 → 3): CORRUPT from any position, also before the loop. */
    preparar();
    fat_poner(7, 3);
    CHECK_EQ(leer_varios(0, 10, &n), OS_CORRUPT);
    CHECK_EQ(n, 0);
    CHECK_EQ(leer_varios(20000, 10, &n), OS_CORRUPT);
    /* The position did not move with the failure. */
    CHECK_EQ(files_mover(&fs, os_procid_index(P1), hd(1), 0, 1, &p), OS_OK);
    CHECK_EQ(p, 20000);
    /* A cluster that points to itself. */
    preparar();
    fat_poner(13, 13);
    CHECK_EQ(leer_varios(0, 10, &n), OS_CORRUPT);
    /* A chain that ends early: the end mark on cluster 7 (5 of 11 clusters),
     * with every end mark (p. 17 and 18). */
    {
        static const uint32_t fines[] = {0xFFF8u, 0xFFFCu, 0xFFFFu};
        uint32_t i;

        for (i = 0; i < 3; i++) {
            preparar();
            fat_poner(7, fines[i]);
            CHECK_EQ(leer_varios(0, 10, &n), OS_CORRUPT);
            /* The same mark on the last cluster is the normal end. */
            preparar();
            fat_poner(13, fines[i]);
            CHECK_EQ(leer_varios(0, 10, &n), OS_OK);
            CHECK_EQ(n, 10);
        }
        /* One cluster short: the mark on cluster 12. */
        preparar();
        fat_poner(12, 0xFFFFu);
        CHECK_EQ(leer_varios(0, 10, &n), OS_CORRUPT);
    }
    /* Numbers that are not clusters in the chain: free, reserved, bad and out of the volume. */
    {
        static const uint32_t malos[] = {0, 1, 0xFFF7u, CLUSTERS + 2u, 0xFFF0u};
        uint32_t i;

        for (i = 0; i < sizeof malos / sizeof malos[0]; i++) {
            preparar();
            fat_poner(7, malos[i]);
            CHECK_EQ(leer_varios(0, 10, &n), OS_CORRUPT);
        }
    }
    /* The last cluster of the volume is a valid link: 7 → 64 111 → 8. */
    preparar();
    fat_poner(7, CLUSTERS + 1u);
    fat_poner(CLUSTERS + 1u, 8);
    CHECK_EQ(leer_varios(0, 22400, &n), OS_OK);
    CHECK_EQ(n, 22400);
    CHECK(memcmp(leido, varios.d, 5 * 2048) == 0);
    /* A chain longer than the size is read up to the size (tolerated: H9b R2 report). */
    preparar();
    fat_poner(13, 20);
    fat_poner(20, 0xFFFFu);
    CHECK_EQ(leer_varios(0, 22400, &n), OS_OK);
    CHECK(memcmp(leido, varios.d, 22400) == 0);
    /* The bound of the chain is the number of clusters of the volume: on a
     * volume of 4085 clusters, a chain of all 4085 is read, and one that
     * revisits a cluster after them is CORRUPT. */
    {
        uint32_t c;

        preparar();
        poner32(BOOT, 32, 535u + 4u * 4085u);
        CHECK_EQ(montar(), FAT16_OK);
        for (c = 2; c < 4086u; c++)
            fat_poner(c, c + 1u);
        fat_poner(4086u, 0xFFFFu);
        poner32(RAIZ, 28, 4085u * 2048u);   /* H9A.TXT: cluster 2, every cluster */
        CHECK_EQ(abrir(3, "/disk/H9A.TXT", ABRE, R), OS_OK);
        CHECK_EQ(files_mover(&fs, os_procid_index(P1), hd(3), 4085 * 2048 - 4, 0, &p), OS_OK);
        CHECK_EQ(files_leer(&fs, os_procid_index(P1), hd(3), leido, 10, &n), OS_OK);
        CHECK_EQ(n, 4);
        files_cerrar(&fs, P1, hd(3));
        fat_poner(4086u, 2);   /* the last cluster back to the first */
        forget_copies();
        CHECK_EQ(abrir(3, "/disk/H9A.TXT", ABRE, R), OS_OK);
        CHECK_EQ(files_leer(&fs, os_procid_index(P1), hd(3), leido, 10, &n), OS_CORRUPT);
        files_cerrar(&fs, P1, hd(3));
    }
    CHECK_EQ(ram.escrituras, 0);
}

/* ---- failures of the device: IO_ERROR, the record kept, distinct from CORRUPT */

static void fallas_dispositivo(void)
{
    static const enum blq_resultado resultados[2] = {BLQ_ERROR_DISPOSITIVO, BLQ_LIMITE};
    uint32_t i;
    uint64_t n;
    int64_t p;

    for (i = 0; i < 2; i++) {
        /* The root directory: the lookup fails. */
        preparar();
        ram.falla = resultados[i];
        ram.falla_lba = RAIZ;
        CHECK_EQ(abrir(1, "/disk/H9A.TXT", ABRE, R), OS_IO_ERROR);
        CHECK_EQ(existe("/disk/H9A.TXT"), OS_IO_ERROR);
        CHECK_EQ(fat.fallas, 2);
        CHECK_EQ(fat.diag.resultado, resultados[i]);
        CHECK_EQ(fat.diag.lba, RAIZ);   /* the view forwards the record of the disk unchanged */
        CHECK_EQ(fat.diag.fase, BLQ_FASE_DISPOSITIVO + 3);
        CHECK_EQ(fat.diag.estado, 0x51);
        /* The first sector of cluster 4 of VARIOS.TXT (LBA 606): the read fails with 0
         * bytes and the position unchanged; without the failure it reads. */
        preparar();
        CHECK_EQ(abrir(1, "/disk/VARIOS.TXT", ABRE, R), OS_OK);
        CHECK_EQ(files_mover(&fs, os_procid_index(P1), hd(1), 2040, 0, &p), OS_OK);
        ram.falla = resultados[i];
        ram.falla_lba = DATOS + 8u;
        CHECK_EQ(files_leer(&fs, os_procid_index(P1), hd(1), leido, 100, &n), OS_IO_ERROR);
        CHECK_EQ(n, 0);
        CHECK_EQ(fat.diag.resultado, resultados[i]);
        CHECK_EQ(fat.diag.lba, DATOS + 8u);
        CHECK_EQ(files_mover(&fs, os_procid_index(P1), hd(1), 0, 1, &p), OS_OK);
        CHECK_EQ(p, 2040);
        /* Before the failing sector, the read succeeds. */
        CHECK_EQ(files_leer(&fs, os_procid_index(P1), hd(1), leido, 8, &n), OS_OK);
        CHECK_EQ(n, 8);
        ram.falla_lba = UINT64_MAX;
        CHECK_EQ(files_leer(&fs, os_procid_index(P1), hd(1), leido, 100, &n), OS_OK);
        CHECK_EQ(n, 100);
        CHECK(memcmp(leido, varios.d + 2048, 100) == 0);
        /* The sector of FAT1. */
        ram.falla = resultados[i];
        ram.falla_lba = FAT1;
        forget_copies();
        CHECK_EQ(files_leer(&fs, os_procid_index(P1), hd(1), leido, 1, &n), OS_IO_ERROR);
        CHECK_EQ(fat.diag.lba, FAT1);
        ram.falla_lba = UINT64_MAX;
        /* IO_ERROR and CORRUPT stay apart: a loop after the failing sector
         * gives IO_ERROR while the device fails and CORRUPT once it does not. */
        fat_poner(13, 3);
        ram.falla_lba = DATOS + 8u;
        forget_copies();
        CHECK_EQ(leer_varios(0, 4096, &n), OS_IO_ERROR);
        ram.falla_lba = UINT64_MAX;
        CHECK_EQ(leer_varios(0, 4096, &n), OS_CORRUPT);
        CHECK_EQ(ram.escrituras, 0);
    }
}

/* ---- a subdirectory in the root (H9c R1; the case of «MD E:\H9CDIR»)
 *
 * The mutation adds what a subdirectory is made of (fatspec.pdf, p. 23 and
 * 25): root entry 4 «H9CDIR» with ATTR_DIRECTORY, size 0 and first cluster
 * 17 (the first free cluster of the template); 0xFFFF for cluster 17 in both
 * FATs; and, in cluster 17, the «.» entry (cluster 17) and the «..» entry
 * (cluster 0, the parent being the root). Since H9c R2 (D-334, 5; observed:
 * H9c R1, case f, 5 on lookup and creation), the name of a directory is
 * ACCESS_DENIED; the other files are still found and read, and nothing is
 * written. Since Spec H10, H10b (D-344, 3), the directory exists, as a
 * directory, and a path goes through it; it is still never opened. */

static void subdirectorio(void)
{
    uint64_t c17 = DATOS + (17u - 2u) * 4u;
    uint64_t n;

    preparar();
    memcpy(dir(4, 0), "H9CDIR     ", 11);
    *dir(4, 11) = 0x10;
    poner16(RAIZ, 4u * 32u + 26u, 17);
    poner32(RAIZ, 4u * 32u + 28u, 0);
    fat_poner(17, 0xFFFFu);
    poner16(FAT1 + 251u + 17u * 2u / BLQ_SECTOR, 17u * 2u % BLQ_SECTOR, 0xFFFFu); /* FAT2 */
    memcpy(ram.d + c17 * BLQ_SECTOR, ".          ", 11);
    ram.d[c17 * BLQ_SECTOR + 11] = 0x10;
    poner16(c17, 26, 17);
    memcpy(ram.d + c17 * BLQ_SECTOR + 32, "..         ", 11);
    ram.d[c17 * BLQ_SECTOR + 32 + 11] = 0x10;
    poner16(c17, 32 + 26, 0);

    {
        uint32_t d = 0;

        CHECK_EQ(files_existe(&fs, "/disk/H9CDIR", 12, &d), OS_OK);
        CHECK_EQ(d, 1);
    }
    CHECK_EQ(existe("/disk/h9cdir"), OS_OK);
    CHECK_EQ(existe("/disk/H9CDIR."), OS_OK);
    CHECK_EQ(abrir(1, "/disk/H9CDIR", ABRE, R), OS_ACCESS_DENIED);
    CHECK_EQ(abrir(1, "/disk/H9CDIR", ABRE, W), OS_ACCESS_DENIED);
    CHECK_EQ(abrir(1, "/disk/H9CDIR", CREA, W), OS_ACCESS_DENIED);
    /* A path through the directory (Spec H10, H10b): X is not there, and the
     * volume is read-only. «.» and «..» are entries of the directory. */
    CHECK_EQ(existe("/disk/H9CDIR/X"), OS_NOT_FOUND);
    CHECK_EQ(abrir(1, "/disk/H9CDIR/X", CREA, W), OS_ACCESS_DENIED);
    CHECK_EQ(existe("/disk/H9A.TXT/X"), OS_PATH_NOT_FOUND);   /* a file is no directory */
    CHECK_EQ(existe("/disk/FALTA/X"), OS_PATH_NOT_FOUND);
    /* The entries before and after it are untouched. */
    CHECK_EQ(existe("/disk/H9A.TXT"), OS_OK);
    CHECK_EQ(abrir(2, "/disk/VARIOS.TXT", ABRE, R), OS_OK);
    CHECK_EQ(files_leer(&fs, os_procid_index(P1), hd(2), leido, 22400, &n), OS_OK);
    CHECK_EQ(n, 22400);
    CHECK(memcmp(leido, varios.d, 22400) == 0);
    CHECK_EQ(existe("/disk/FALTA.TXT"), OS_NOT_FOUND);
    CHECK_EQ(ram.escrituras, 0);
}

int main(void)
{
    leer_plantilla();
    leer_conocido(&h9a);
    leer_conocido(&varios);
    leer_conocido(&largo);
    PRUEBA(caso1_conocidos);
    PRUEBA(casos_2_a_6);
    PRUEBA(nombres);
    PRUEBA(entradas);
    PRUEBA(montaje);
    PRUEBA(entradas_corruptas);
    PRUEBA(cadenas);
    PRUEBA(fallas_dispositivo);
    PRUEBA(subdirectorio);
    return PRUEBA_FIN();
}
