/*
 * Host tests of writing in the FAT16 PFS (lib/files/fat16.c) through the
 * LFS (Spec H9, «H9c», R2; D-255, D-323, D-330, D-333, D-334).
 *
 * The disk is the template of test/fixtures/h9/plantilla/ in RAM, opened
 * with blq_particion_abrir, as in test_fat16.c. Writes reach the RAM disk;
 * the disk records the region of every write (data, FAT1, FAT2, root) and
 * can fail the n-th write with BLQ_ERROR_DISPOSITIVO, writing nothing. After
 * every scenario the volume goes through the host checker of
 * test/comprobador/ (D-333, 6), which shares no code with fat16.c.
 *
 * Covered: the two mount modes (D-334, 12); the write cases of the H9c R1
 * probe, with the SHA-256 that ArcaOS gave for the same content (cases a,
 * b, d and e; the manifest docs/investigacion/h9/2026-12-13-h9c-r1/
 * H9C-AF.TXT); the rules of D-334 (names, directories, extended attributes,
 * zeros, dates, full root); the order data -> FAT1 -> FAT2 -> directory of
 * every PFS request (D-333, 1); a failure of the device at every write of a
 * request, with the state it leaves; CORRUPT before any write (D-334, 13);
 * lack of space and partial transfers (D-255; D-334, 14).
 *
 * Layout (fuentes.md, «Regions of the volume…»): the volume at disk LBA 63,
 * FAT1 at 64, FAT2 at 315, the root at 566, the data at 598; clusters of 4
 * sectors (2048 bytes); 64 110 clusters, 15 in use (2 to 16), so the first
 * free cluster is 17.
 */

#define _POSIX_C_SOURCE 200809L   /* alarm and signal under -std=c11 (pfs_bounds) */

#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "bloques.h"
#include "comprobador.h"
#include "fat16.h"
#include "files.h"
#include "h9bsha.h"
#include "particion.h"
#include "ram.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

#ifndef PLANTILLA
#define PLANTILLA "test/fixtures/h9/plantilla"
#endif

#define DISCO 257040u
#define BOOT 63u
#define FAT1 64u
#define FAT2 315u
#define RAIZ 566u
#define DATOS 598u
#define CLUSTERS 64110u
#define BC 2048u

#define PIDS 4u
#define RANURAS 2u
#define R GEN_OBJREF_MODE_READ
#define W GEN_OBJREF_MODE_WRITE
#define RW (GEN_OBJREF_MODE_READ | GEN_OBJREF_MODE_WRITE)
#define ABRE GEN_OBJREF_OPEN_EXISTING
#define NUEVO GEN_OBJREF_OPEN_CREATE
#define REEMPLAZA GEN_OBJREF_OPEN_REPLACE

/* The attributes that buscar gives; the tests of the root do not look at them. */
static uint32_t found_attr;

static struct files_fat16 fat;

/* The first cluster that the PFS keeps for the identity id in use (Spec H10, H10b). */
static uint32_t first_cluster_of(uint32_t id)
{
    uint32_t k;

    for (k = 0; k < FAT16_IDS_MAX; k++) {
        if (fat.ent[k].uses != 0 && fat.ent[k].id == id)
            return fat.ent[k].primero;
    }
    return 0;
}

static const os_procid_t P1 = { 0x100000001ull };
static const os_procid_t P2 = { 0x100000002ull };

/* ---- disk in RAM, with the record of the writes */

enum zona { Z_OTRA = 0, Z_DATOS = 1, Z_FAT1 = 2, Z_FAT2 = 3, Z_RAIZ = 4 };

#define MAX_REGISTRO 4096u
#define MAX_DIARIO 128u

/* One write of a sector, with the bytes before and after it. */
struct escritura {
    uint64_t lba;
    uint8_t antes[BLQ_SECTOR], despues[BLQ_SECTOR];
};

struct ram {
    uint8_t *d;
    unsigned lecturas, escrituras;
    unsigned falla_n;          /* the falla_n-th write fails (1 is the first); 0: none */
    uint8_t zonas[MAX_REGISTRO];
    unsigned nzonas;
    struct escritura *diario;  /* if not NULL, every write is logged here */
    unsigned ndiario, desborde;
};

static struct ram ram;
static uint8_t *plantilla;

static enum zona zona_de(uint64_t lba)
{
    if (lba >= FAT1 && lba < FAT2)
        return Z_FAT1;
    if (lba >= FAT2 && lba < RAIZ)
        return Z_FAT2;
    if (lba >= RAIZ && lba < DATOS)
        return Z_RAIZ;
    if (lba >= DATOS && lba < DISCO)
        return Z_DATOS;
    return Z_OTRA;
}

static void ram_info(void *ctx, struct blq_info *info)
{
    (void)ctx;
    info->sectores = DISCO;
    info->bytes = BLQ_SECTOR;
}

static enum blq_resultado ram_leer(void *ctx, uint64_t lba, uint32_t n, uint8_t *buf, struct blq_diagnostico *diag)
{
    struct ram *r = ctx;
    enum blq_resultado res = blq_rango(DISCO, BLQ_OP_LEER, lba, n, diag);

    r->lecturas++;
    if (res == BLQ_OK)
        memcpy(buf, r->d + lba * BLQ_SECTOR, (size_t)n * BLQ_SECTOR);
    return res;
}

static enum blq_resultado ram_escribir(void *ctx, uint64_t lba, uint32_t n, const uint8_t *buf,
                                       struct blq_diagnostico *diag)
{
    struct ram *r = ctx;
    enum blq_resultado res;

    r->escrituras++;
    if (r->falla_n != 0 && r->escrituras == r->falla_n) {
        blq_diagnosticar(diag, BLQ_ERROR_DISPOSITIVO, BLQ_OP_ESCRIBIR, lba, n, BLQ_FASE_DISPOSITIVO, 0x51, 0x10, 1);
        return BLQ_ERROR_DISPOSITIVO;
    }
    res = blq_rango(DISCO, BLQ_OP_ESCRIBIR, lba, n, diag);
    if (res != BLQ_OK)
        return res;
    if (r->diario != NULL) {
        if (n == 1 && r->ndiario < MAX_DIARIO) {
            r->diario[r->ndiario].lba = lba;
            memcpy(r->diario[r->ndiario].antes, r->d + lba * BLQ_SECTOR, BLQ_SECTOR);
            memcpy(r->diario[r->ndiario].despues, buf, BLQ_SECTOR);
            r->ndiario++;
        } else {
            r->desborde = 1;
        }
    }
    memcpy(r->d + lba * BLQ_SECTOR, buf, (size_t)n * BLQ_SECTOR);
    if (r->nzonas < MAX_REGISTRO)
        r->zonas[r->nzonas++] = (uint8_t)zona_de(lba);
    return BLQ_OK;
}

static enum blq_resultado ram_vaciar(void *ctx, struct blq_diagnostico *diag)
{
    (void)ctx;
    (void)diag;
    return BLQ_OK;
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

/* ---- setup */

static struct blq_particion part;
static struct blq_mbr_entrada mbr;
static struct blq_diagnostico diag;
static uint32_t vigente[PIDS];
static struct files_reserva reserva[PIDS * RANURAS];
static struct files_fs fs;
static struct files_pfs pfs;
static uint32_t vol;
static struct comp_informe inf;

/* files_libre, which must answer OK here (BUG-022). */
static uint64_t free_bytes(uint32_t v)
{
    uint64_t bytes = 0;

    CHECK_EQ(files_libre(&fs, v, &bytes), OS_OK);
    return bytes;
}

static void reiniciar(void)
{
    if (ram.d == NULL)
        ram.d = ASIGNADO((uint8_t *)malloc((size_t)DISCO * BLQ_SECTOR));
    memcpy(ram.d, plantilla, (size_t)DISCO * BLQ_SECTOR);
    ram.lecturas = ram.escrituras = 0;
    ram.falla_n = 0;
    ram.nzonas = 0;
}

/* Mounts the volume of the RAM disk as /disk, in mode modo, in a fresh LFS. */
static void montar_en(uint32_t modo)
{
    if (blq_particion_abrir(&part, &disco, &mbr, &diag) != BLQ_MBR_OK) {
        printf("la partición de la plantilla no se abrió\n");
        exit(2);
    }
    CHECK_EQ(files_fat16_montar(&fat, &part.vista, &diag), FAT16_OK);
    files_init(&fs, vigente, reserva, PIDS, RANURAS);
    files_fat16_pfs(&fat, modo, &pfs);
    CHECK_EQ(files_montar(&fs, "disk", 4, &pfs, &vol), OS_OK);
    ram.lecturas = ram.escrituras = 0;
    ram.nzonas = 0;
}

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

static void preparar(void)
{
    reiniciar();
    montar_en(FAT16_MODO_ESCRITURA);
}

static void poner16(uint64_t lba, uint32_t off, uint32_t v)
{
    ram.d[lba * BLQ_SECTOR + off] = (uint8_t)v;
    ram.d[lba * BLQ_SECTOR + off + 1] = (uint8_t)(v >> 8);
}

static uint32_t le16(uint64_t lba, uint32_t off)
{
    return (uint32_t)ram.d[lba * BLQ_SECTOR + off] | (uint32_t)ram.d[lba * BLQ_SECTOR + off + 1] << 8;
}

static uint32_t le32(uint64_t lba, uint32_t off)
{
    return le16(lba, off) | le16(lba, off + 2) << 16;
}

/* Entry c in both FATs, or in FAT1 only. */
static void fat_ambas(uint32_t c, uint32_t v)
{
    poner16(FAT1 + c * 2u / BLQ_SECTOR, c * 2u % BLQ_SECTOR, v);
    poner16(FAT2 + c * 2u / BLQ_SECTOR, c * 2u % BLQ_SECTOR, v);
}

static uint32_t fat_de(uint32_t base, uint32_t c)
{
    return le16(base + c * 2u / BLQ_SECTOR, c * 2u % BLQ_SECTOR);
}

static uint8_t *dir(uint32_t e, uint32_t off)
{
    return ram.d + (uint64_t)RAIZ * BLQ_SECTOR + e * 32u + off;
}

static uint8_t *cluster(uint32_t c)
{
    return ram.d + ((uint64_t)DATOS + (uint64_t)(c - 2u) * 4u) * BLQ_SECTOR;
}

/* Root entry whose 11 name bytes are n, or 512. */
static uint32_t entrada(const char *n)
{
    uint32_t e;

    for (e = 0; e < 512; e++) {
        if (memcmp(dir(e, 0), n, 11) == 0)
            return e;
    }
    return 512;
}

/* The disk equals the template, byte for byte. */
static int igual_a_plantilla(void)
{
    return memcmp(ram.d, plantilla, (size_t)DISCO * BLQ_SECTOR) == 0;
}

static uint32_t comprobar(void)
{
    return comp_comprobar(ram.d + (uint64_t)BOOT * BLQ_SECTOR, DISCO - BOOT, &inf);
}

/* The volume is consistent; the findings are printed otherwise. */
#define CONSISTENTE()                                          \
    do {                                                       \
        CHECK_EQ(comprobar(), 0);                              \
        if (inf.total != 0)                                    \
            printf("%s", inf.texto);                           \
    } while (0)

/* The writes recorded since the mark go data -> FAT1 -> FAT2 -> root, the
 * order of an allocation (D-333, 1; D-334, 15). */
static int en_orden(unsigned desde)
{
    unsigned i;

    for (i = desde + 1; i < ram.nzonas; i++) {
        if (ram.zonas[i] < ram.zonas[i - 1] || ram.zonas[i] == Z_OTRA)
            return 0;
    }
    return 1;
}

/* The writes recorded since the mark go root -> FAT1 -> FAT2, the order of a
 * release (D-334, 15), and the first one is the root. */
static int en_orden_liberacion(unsigned desde)
{
    static const int rango[] = {-1, -1, 1, 2, 0};   /* by zone: otra, datos, FAT1, FAT2, raiz */
    unsigned i;

    if (desde >= ram.nzonas || ram.zonas[desde] != Z_RAIZ)
        return 0;
    for (i = desde + 1; i < ram.nzonas; i++) {
        if (rango[ram.zonas[i]] < rango[ram.zonas[i - 1]] || rango[ram.zonas[i]] < 0)
            return 0;
    }
    return 1;
}

static os_handle_t hd(uint32_t i)
{
    return os_handle_make(i, 1);
}

static enum os_status abrir_p(os_procid_t p, uint32_t h, const char *ruta, uint32_t d, uint32_t modo, uint64_t cb,
                              uint32_t *accion)
{
    os_objid_t obj;
    uint32_t der, acc = 0;
    enum os_status st = files_abrir(&fs, p, hd(h), ruta, (uint32_t)strlen(ruta), d, modo, cb, 0, &obj, &der, &acc);

    if (accion)
        *accion = acc;
    return st;
}

static enum os_status abrir(uint32_t h, const char *ruta, uint32_t d, uint32_t modo)
{
    return abrir_p(P1, h, ruta, d, modo, 0, NULL);
}

static void cerrar(uint32_t h)
{
    files_cerrar(&fs, P1, hd(h));
}

/*
 * One io.write of total bytes from buf, as the monitor sends it: chunks of
 * at most trozo bytes, each with the total and its offset (D-255, 2). Stops
 * at the first status other than OK or at a chunk written short; *suma is
 * the sum of the bytes the chunks wrote. It is pcbActual of DosWrite only
 * when the call ends with OK: with another status the monitor writes no
 * output (D-224, 3; D-128), which test_doswrite_fat.c checks through the
 * generated DosWrite.
 */
static enum os_status escribir_p(os_procid_t p, uint32_t ranura, uint32_t h, const uint8_t *buf, uint32_t total,
                                 uint32_t trozo, uint64_t *suma)
{
    uint32_t desde = 0;
    enum os_status st = OS_OK;

    *suma = 0;
    if (total == 0)
        return files_escribir(&fs, os_procid_index(p), ranura, hd(h), buf, 0, 0, 0, suma);
    while (desde < total) {
        uint32_t n = total - desde < trozo ? total - desde : trozo;
        uint64_t e = 0;

        st = files_escribir(&fs, os_procid_index(p), ranura, hd(h), buf + desde, n, total, desde, &e);
        *suma += e;
        if (st != OS_OK || e < n)
            break;
        desde += n;
    }
    return st;
}

static enum os_status escribir(uint32_t h, const uint8_t *buf, uint32_t total, uint64_t *suma)
{
    return escribir_p(P1, 0, h, buf, total, 65536u, suma);
}

static uint64_t posicion(uint32_t h)
{
    int64_t p = -1;

    CHECK_EQ(files_mover(&fs, os_procid_index(P1), hd(h), 0, 1, &p), OS_OK);
    return (uint64_t)p;
}

static enum os_status mover(uint32_t h, int64_t off)
{
    int64_t p;

    return files_mover(&fs, os_procid_index(P1), hd(h), off, 0, &p);
}

static uint8_t leido[65536];

/* Reads handle h whole from 0; *n bytes. */
static enum os_status leer_todo(uint32_t h, uint64_t *n)
{
    uint64_t m = 0;
    enum os_status st;

    *n = 0;
    if ((st = mover(h, 0)) != OS_OK)
        return st;
    do {
        st = files_leer(&fs, os_procid_index(P1), hd(h), leido + *n, 512, &m);
        *n += m;
    } while (st == OS_OK && m > 0 && *n + 512 <= sizeof leido);
    return st;
}

/* ---- the content of H9COS2.EXE (test/h9c/h9cos2.c, llenar) */

static uint8_t fuente[16384];

static void llenar(unsigned char base)
{
    uint32_t i;

    for (i = 0; i < sizeof fuente; i++)
        fuente[i] = (uint8_t)(i % 64 == 63 ? '\n' : base + i % 26);
}

static void sha_hex(const uint8_t *d, uint32_t n, char hex[65])
{
    h9b_sha256 s;
    unsigned char r[32];
    uint32_t i;

    h9b_sha256_ini(&s);
    h9b_sha256_agregar(&s, d, n);
    h9b_sha256_fin(&s, r);
    for (i = 0; i < 32; i++)
        snprintf(hex + 2 * i, 3, "%02x", r[i]);
}

#define CHECK_SHA(d, n, esperado)                              \
    do {                                                       \
        char hex_[65];                                         \
        sha_hex((d), (uint32_t)(n), hex_);                     \
        CHECK(strcmp(hex_, (esperado)) == 0);                  \
        if (strcmp(hex_, (esperado)) != 0)                     \
            printf("  sha256 %s, ArcaOS %s\n", hex_, (esperado)); \
    } while (0)

/* ---- the two mount modes (D-334, 12) */

static void modo_lectura(void)
{
    uint64_t n = 0;
    uint32_t id = 0;

    reiniciar();
    montar_en(FAT16_MODO_LECTURA);
    CHECK_EQ(pfs.cap->solo_lectura, 1);
    CHECK_EQ(abrir(1, "/disk/NUEVO.TXT", NUEVO, W), OS_ACCESS_DENIED);
    CHECK_EQ(abrir(1, "/disk/H9A.TXT", REEMPLAZA, W), OS_ACCESS_DENIED);
    CHECK_EQ(abrir(1, "/disk/H9A.TXT", ABRE, W), OS_ACCESS_DENIED);
    CHECK_EQ(abrir(1, "/disk/H9A.TXT", ABRE, RW), OS_ACCESS_DENIED);
    CHECK_EQ(abrir_p(P1, 1, "/disk/NUEVO.TXT", NUEVO, W, 5000, NULL), OS_ACCESS_DENIED);
    CHECK_EQ(abrir_p(P1, 1, "/disk/H9A.TXT", REEMPLAZA, W, 100, NULL), OS_ACCESS_DENIED);
    /* The operations of the PFS refuse by themselves, below the LFS. */
    CHECK_EQ(files_existe(&fs, "/disk/H9A.TXT", 13, &id), OS_OK);
    CHECK_EQ(pfs.crear(pfs.ctx, FILES_ROOT, "X.TXT", 5, 0, &id), OS_ACCESS_DENIED);
    CHECK_EQ(pfs.quitar(pfs.ctx, 0), OS_ACCESS_DENIED);
    CHECK_EQ(pfs.crecer(pfs.ctx, 0, 5000), OS_ACCESS_DENIED);
    CHECK_EQ(pfs.truncar(pfs.ctx, 0), OS_ACCESS_DENIED);
    CHECK_EQ(pfs.escribir(pfs.ctx, 0, 0, (const uint8_t *)"x", 1), OS_ACCESS_DENIED);
    {
        uint64_t bytes = 1;

        CHECK_EQ(pfs.libre(pfs.ctx, &bytes), OS_OK);
        CHECK_EQ(bytes, 0);
    }
    /* Reading still works. */
    CHECK_EQ(abrir(2, "/disk/H9A.TXT", ABRE, R), OS_OK);
    CHECK_EQ(leer_todo(2, &n), OS_OK);
    CHECK_EQ(n, 40);
    CHECK_EQ(ram.escrituras, 0);
    CHECK(igual_a_plantilla());
}

static void modo_escritura(void)
{
    preparar();
    CHECK_EQ(pfs.cap->solo_lectura, 0);
    CHECK_EQ(pfs.cap->conservacion, FILES_CONSERVA_MAYUSCULAS);
    CHECK_EQ(free_bytes(vol), (uint64_t)(CLUSTERS - 15u) * BC);
    /* Case 5 of h9b in R3: open for writing and close, without writing. */
    CHECK_EQ(abrir(1, "/disk/H9A.TXT", ABRE, W), OS_OK);
    cerrar(1);
    CHECK_EQ(abrir(1, "/disk/H9A.TXT", ABRE, RW), OS_OK);
    {
        uint64_t s;

        CHECK_EQ(escribir(1, (const uint8_t *)"", 0, &s), OS_OK);   /* cbWrite = 0 */
    }
    cerrar(1);
    CHECK_EQ(ram.escrituras, 0);
    CHECK(igual_a_plantilla());
    CONSISTENTE();
    /* A mode that is neither is read-only. */
    reiniciar();
    montar_en(7);
    CHECK_EQ(pfs.cap->solo_lectura, 1);
    CHECK_EQ(abrir(1, "/disk/NUEVO.TXT", NUEVO, W), OS_ACCESS_DENIED);
    CHECK(igual_a_plantilla());
}

/* ---- the cases of the H9c R1 probe (H9C-AF.TXT) */

static void caso_a(void)
{
    static const uint32_t trozos[] = {1, 511, 512, 2047, 2048, 2049, 4097};
    uint32_t t, desde = 0, e;
    uint64_t s, n;

    preparar();
    llenar('A');
    CHECK_EQ(abrir(1, "/disk/H9CA.TXT", NUEVO, RW), OS_OK);
    for (t = 0; t < sizeof trozos / sizeof trozos[0]; t++) {
        CHECK_EQ(escribir(1, fuente + desde, trozos[t], &s), OS_OK);
        CHECK_EQ(s, trozos[t]);
        desde += trozos[t];
    }
    CHECK_EQ(desde, 11265);
    CHECK_EQ(mover(1, 3000), OS_OK);
    llenar('a');
    CHECK_EQ(escribir(1, fuente + 3000, 1500, &s), OS_OK);
    CHECK_EQ(posicion(1), 4500);
    CHECK_EQ(leer_todo(1, &n), OS_OK);
    CHECK_EQ(n, 11265);
    CHECK_SHA(leido, n, "8a732e02d57d4224debd347a74c029b45e89ff00daafd995e40069007ca2ee0d");
    cerrar(1);
    /* The entry: upper case, 0x20, D-325, clusters 17 to 22, first fit. */
    e = entrada("H9CA    TXT");
    CHECK(e < 512);
    if (e < 512) {
        CHECK_EQ(*dir(e, 11), 0x20);
        CHECK_EQ(le16(RAIZ, e * 32u + 26u), 17);
        CHECK_EQ(le32(RAIZ, e * 32u + 28u), 11265);
    }
    for (t = 17; t < 22; t++)
        CHECK_EQ(fat_de(FAT1, t), t + 1u);
    CHECK_EQ(fat_de(FAT1, 22), 0xFFFF);
    CHECK_EQ(fat_de(FAT1, 23), 0);
    /* The rest of the last sector after the size is zero (D-334, 7). */
    {
        const uint8_t *u = cluster(22);
        uint32_t i, ceros = 1;

        for (i = 11265u - 5u * BC; i < 4u * BLQ_SECTOR; i++)
            ceros &= u[i] == 0;
        CHECK(ceros);
    }
    CONSISTENTE();
}

static void caso_b(void)
{
    uint64_t s, n;
    uint32_t e, i, ceros = 1;
    uint8_t creacion[7] = {0};

    preparar();
    llenar('b');
    CHECK_EQ(abrir(1, "/disk/h9cb.txt", NUEVO, W), OS_OK);
    CHECK_EQ(escribir(1, fuente, 10, &s), OS_OK);
    cerrar(1);
    CHECK_EQ(entrada("h9cb    txt"), 512);
    e = entrada("H9CB    TXT");
    CHECK_EQ(e, 4);
    CHECK_EQ(*dir(e, 11), 0x20);                       /* attribute (D-333, 3) */
    CHECK_EQ(*dir(e, 12), 0);                          /* byte 0x0C */
    CHECK(memcmp(dir(e, 13), creacion, 7) == 0);       /* creation and access 0 (D-334, 8) */
    CHECK_EQ(le16(RAIZ, e * 32u + 0x14u), 0);          /* word 0x14 */
    CHECK_EQ(le16(RAIZ, e * 32u + 22u), 0x0000);       /* WrtTime (D-325) */
    CHECK_EQ(le16(RAIZ, e * 32u + 24u), 0x0021);       /* WrtDate (D-325) */
    CHECK_EQ(le16(RAIZ, e * 32u + 26u), 17);
    CHECK_EQ(le32(RAIZ, e * 32u + 28u), 10);
    CHECK_EQ(*dir(5, 0), 0);                           /* the directory still ends after it */
    for (i = 10; i < BC; i++)
        ceros &= cluster(17)[i] == 0;
    CHECK(ceros);
    CHECK_EQ(abrir(2, "/disk/H9CB.TXT", ABRE, R), OS_OK);
    CHECK_EQ(leer_todo(2, &n), OS_OK);
    CHECK_SHA(leido, n, "f156557f4f769465edc6f6bd321d07012dcf2796e268c860b731870084ec0af6");
    CONSISTENTE();
}

/* Case d over clusters that held data (D-334, 7): the region of cbFile is
 * zero on the disk, not only when read. */
static void caso_d(void)
{
    uint64_t n;
    uint32_t c, i, ceros = 1, accion = 0;

    preparar();
    for (c = 17; c < 21; c++)
        memset(cluster(c), 0xAA, BC);
    CHECK_EQ(abrir_p(P1, 1, "/disk/H9CD.TXT", NUEVO, RW, 5000, &accion), OS_OK);
    CHECK_EQ(accion, GEN_OBJREF_ACTION_CREATED);
    CHECK_EQ(leer_todo(1, &n), OS_OK);
    CHECK_EQ(n, 5000);
    CHECK_SHA(leido, n, "7ca5bd879f393d9dd05b14f38add9c0fc6b67928f7f2d261b2e47a32ee8219e3");
    for (c = 17; c < 20; c++) {
        for (i = 0; i < BC; i++)
            ceros &= cluster(c)[i] == 0;
    }
    CHECK(ceros);
    CHECK_EQ(cluster(20)[0], 0xAA);   /* the next free cluster is not touched */
    CHECK_EQ(cluster(20)[BC - 1u], 0xAA);
    CHECK_EQ(fat_de(FAT1, 19), 0xFFFF);
    cerrar(1);
    CONSISTENTE();
}

/* Case e: VARIOS.TXT replaced, NOMBRE-L.TXT (word 0x14 = 1) refused (D-334, 6). */
static void caso_e(void)
{
    uint64_t s, n;
    uint32_t c, accion = 0;
    uint8_t antes[BLQ_SECTOR * 32u];

    preparar();
    llenar('e');
    CHECK_EQ(abrir_p(P1, 1, "/disk/VARIOS.TXT", REEMPLAZA, W, 0, &accion), OS_OK);
    CHECK_EQ(accion, GEN_OBJREF_ACTION_REPLACED);
    CHECK_EQ(escribir(1, fuente, 100, &s), OS_OK);
    cerrar(1);
    CHECK_EQ(le16(RAIZ, 32u + 26u), 3);   /* the first free cluster again, as ArcaOS */
    CHECK_EQ(le32(RAIZ, 32u + 28u), 100);
    CHECK_EQ(fat_de(FAT1, 3), 0xFFFF);
    for (c = 4; c <= 13; c++)
        CHECK_EQ(fat_de(FAT1, c), 0);
    CHECK_EQ(abrir(2, "/disk/VARIOS.TXT", ABRE, R), OS_OK);
    CHECK_EQ(leer_todo(2, &n), OS_OK);
    CHECK_SHA(leido, n, "de6d3b4f08ed845975122a87902afb6ec6fb5190627ad454597313850f643a81");
    cerrar(2);
    CONSISTENTE();
    /* NOMBRE-L.TXT: refused, and nothing written. */
    memcpy(antes, ram.d + (uint64_t)RAIZ * BLQ_SECTOR, sizeof antes);
    ram.escrituras = 0;
    CHECK_EQ(abrir_p(P1, 3, "/disk/NOMBRE-L.TXT", REEMPLAZA, W, 0, NULL), OS_ACCESS_DENIED);
    CHECK_EQ(abrir_p(P1, 3, "/disk/NOMBRE-L.TXT", REEMPLAZA | NUEVO, W, 30, NULL), OS_ACCESS_DENIED);
    CHECK_EQ(ram.escrituras, 0);
    CHECK(memcmp(antes, ram.d + (uint64_t)RAIZ * BLQ_SECTOR, sizeof antes) == 0);
    /* Writing it without a replace is not refused; word 0x14 and EA DATA. SF stay. */
    reiniciar();
    montar_en(FAT16_MODO_ESCRITURA);
    CHECK_EQ(abrir(4, "/disk/NOMBRE-L.TXT", ABRE, RW), OS_OK);
    CHECK_EQ(escribir(4, (const uint8_t *)"OS2SEL4", 7, &s), OS_OK);
    CHECK_EQ(mover(4, 42), OS_OK);
    CHECK_EQ(escribir(4, (const uint8_t *)"+", 1, &s), OS_OK);
    cerrar(4);
    CHECK_EQ(le16(RAIZ, 2u * 32u + 0x14u), 1);
    CHECK_EQ(le32(RAIZ, 2u * 32u + 28u), 43);
    CHECK(memcmp(dir(3, 0), plantilla + (uint64_t)RAIZ * BLQ_SECTOR + 3u * 32u, 32) == 0);
    CHECK(memcmp(cluster(15), plantilla + ((uint64_t)DATOS + 13u * 4u) * BLQ_SECTOR, 2u * BC) == 0);
    CONSISTENTE();
}

/* Names on creation (D-334, 2, 3 and 5; H9c R1, cases c and f). */
static void nombres(void)
{
    uint64_t n;

    preparar();
    CHECK_EQ(abrir(1, "/disk/NOMBRE-LARGO-H9C.TXT", NUEVO, W), OS_NAME_RANGE);
    CHECK_EQ(abrir(1, "/disk/A.B.TXT", NUEVO, W), OS_INVALID_NAME);
    CHECK_EQ(abrir(1, "/disk/.TXT", NUEVO, W), OS_INVALID_NAME);
    CHECK_EQ(abrir(1, "/disk/ABCDEFG+H.TX", NUEVO, W), OS_INVALID_NAME);
    CHECK_EQ(abrir(1, "/disk/NOMBRE+LARGO.TXT", NUEVO, W), OS_INVALID_NAME);
    CHECK_EQ(abrir(1, "/disk/VACIA..", NUEVO, W), OS_INVALID_NAME);
    CHECK_EQ(ram.escrituras, 0);
    CHECK(igual_a_plantilla());
    /* «VACIA.» is created as «VACIA», and both names open it. */
    CHECK_EQ(abrir(1, "/disk/VACIA.", ABRE, R), OS_NOT_FOUND);
    CHECK_EQ(abrir(1, "/disk/VACIA.", NUEVO, W), OS_OK);
    cerrar(1);
    CHECK(entrada("VACIA      ") < 512);
    CHECK_EQ(abrir(2, "/disk/VACIA", ABRE, R), OS_OK);
    CHECK_EQ(leer_todo(2, &n), OS_OK);
    CHECK_EQ(n, 0);
    CHECK_EQ(abrir(3, "/disk/vacia.", ABRE, R), OS_OK);
    CHECK_EQ(abrir(4, "/disk/VACIA", NUEVO, W), OS_ALREADY_EXISTS);
    CONSISTENTE();
    /* A directory: never a file with its name (D-334, 5). */
    preparar();
    memcpy(dir(4, 0), "H9CDIR     ", 11);
    *dir(4, 11) = 0x10;
    poner16(RAIZ, 4u * 32u + 26u, 17);
    fat_ambas(17, 0xFFFF);
    memcpy(cluster(17), ".          \x10", 12);
    poner16(DATOS + 15u * 4u, 26, 17);
    memcpy(cluster(17) + 32, "..         \x10", 12);
    {
        uint8_t *copia = ASIGNADO((uint8_t *)malloc((size_t)DISCO * BLQ_SECTOR));

        memcpy(copia, ram.d, (size_t)DISCO * BLQ_SECTOR);
        CONSISTENTE();
        ram.escrituras = 0;
        CHECK_EQ(abrir(1, "/disk/H9CDIR", NUEVO, W), OS_ACCESS_DENIED);
        CHECK_EQ(abrir(1, "/disk/h9cdir", NUEVO | ABRE, RW), OS_ACCESS_DENIED);
        CHECK_EQ(abrir(1, "/disk/H9CDIR", REEMPLAZA, W), OS_ACCESS_DENIED);
        CHECK_EQ(ram.escrituras, 0);
        CHECK(memcmp(copia, ram.d, (size_t)DISCO * BLQ_SECTOR) == 0);
        free(copia);
    }
}

/* Case g: the full root (D-334, 9; H9c R1: 508 files, then 82). */
static void raiz_llena(void)
{
    char ruta[32];
    uint32_t i;
    enum os_status st = OS_OK;
    uint64_t n;

    preparar();
    for (i = 0; i < 1000; i++) {
        snprintf(ruta, sizeof ruta, "/disk/G%04u.TXT", i);
        if ((st = abrir(1, ruta, NUEVO, W)) != OS_OK)
            break;
        cerrar(1);
    }
    CHECK_EQ(i, 508);
    CHECK_EQ(st, OS_DIRECTORY_FULL);
    CHECK_EQ(abrir(1, "/disk/G0508.TXT", NUEVO, W), OS_DIRECTORY_FULL);
    CHECK_EQ(abrir(1, "/disk/G0000.TXT", ABRE, R), OS_OK);
    CHECK_EQ(leer_todo(1, &n), OS_OK);
    CHECK_EQ(n, 0);
    cerrar(1);
    /* Only the root changed: the FATs are the template's. */
    CHECK(memcmp(ram.d + (uint64_t)FAT1 * BLQ_SECTOR, plantilla + (uint64_t)FAT1 * BLQ_SECTOR,
                 (size_t)(RAIZ - FAT1) * BLQ_SECTOR) == 0);
    CONSISTENTE();
    CHECK_EQ(inf.archivos, 512);
    /* A free entry (0xE5) in a full root is taken again. */
    *dir(100, 0) = 0xE5;
    forget_copies();
    CHECK_EQ(abrir(1, "/disk/OTRO.TXT", NUEVO, W), OS_OK);
    CHECK_EQ(entrada("OTRO    TXT"), 100);
    cerrar(1);
    CHECK_EQ(abrir(1, "/disk/G0097.TXT", ABRE, R), OS_OK);   /* entry 101, untouched */
    cerrar(1);
}

/* A seek past the end, then a write: the gap is zero on the disk (D-334, 7). */
static void hueco(void)
{
    uint64_t s, n;
    uint32_t i, ceros = 1;

    preparar();
    memset(cluster(17), 0x55, 3u * BC);
    CHECK_EQ(abrir(1, "/disk/HUECO.TXT", NUEVO, RW), OS_OK);
    CHECK_EQ(escribir(1, (const uint8_t *)"inicio", 6, &s), OS_OK);
    CHECK_EQ(mover(1, 5000), OS_OK);
    CHECK_EQ(escribir(1, (const uint8_t *)"fin", 3, &s), OS_OK);
    CHECK_EQ(leer_todo(1, &n), OS_OK);
    CHECK_EQ(n, 5003);
    for (i = 6; i < 5000; i++)
        ceros &= leido[i] == 0;
    for (i = 6; i < 5000; i++)
        ceros &= cluster(17)[i] == 0;
    for (i = 5003; i < 3u * BC; i++)
        ceros &= cluster(17)[i] == 0;
    CHECK(ceros);
    CHECK(memcmp(leido + 5000, "fin", 3) == 0);
    /* Growing an old file whose last cluster held other bytes after its size. */
    memset(cluster(2) + 40, 0x77, BC - 40u);
    CHECK_EQ(abrir(2, "/disk/H9A.TXT", ABRE, RW), OS_OK);
    CHECK_EQ(mover(2, 100), OS_OK);
    CHECK_EQ(escribir(2, (const uint8_t *)"x", 1, &s), OS_OK);
    ceros = 1;
    for (i = 40; i < 100; i++)
        ceros &= cluster(2)[i] == 0;
    for (i = 101; i < BC; i++)
        ceros &= cluster(2)[i] == 0;
    CHECK(ceros);
    CONSISTENTE();
}

/* ---- the order of every PFS request (D-333, 1) */

static void orden(void)
{
    uint32_t id = 0;
    unsigned m;

    preparar();
    CHECK_EQ(files_existe(&fs, "/disk/VARIOS.TXT", 16, &id), OS_OK);
    CHECK_EQ(pfs.buscar(pfs.ctx, FILES_ROOT, "VARIOS.TXT", 10, &id, &found_attr), OS_OK);
    m = ram.nzonas;
    CHECK_EQ(pfs.truncar(pfs.ctx, id), OS_OK);
    CHECK(en_orden_liberacion(m));
    CHECK_EQ(ram.zonas[ram.nzonas - 1], Z_FAT2);
    m = ram.nzonas;
    CHECK_EQ(pfs.crecer(pfs.ctx, id, 9000), OS_OK);
    CHECK(en_orden(m));
    CHECK_EQ(ram.zonas[m], Z_DATOS);
    CHECK_EQ(ram.zonas[ram.nzonas - 1], Z_RAIZ);
    m = ram.nzonas;
    CHECK_EQ(pfs.crecer(pfs.ctx, id, 20000), OS_OK);   /* from 5 clusters to 10 */
    CHECK(en_orden(m));
    m = ram.nzonas;
    CHECK_EQ(pfs.escribir(pfs.ctx, id, 100, (const uint8_t *)"datos", 5), OS_OK);
    CHECK(en_orden(m));
    CHECK_EQ(ram.nzonas - m, 1);
    CHECK_EQ(ram.zonas[m], Z_DATOS);
    m = ram.nzonas;
    CHECK_EQ(pfs.crear(pfs.ctx, FILES_ROOT, "NUEVO.TXT", 9, 0, &id), OS_OK);
    CHECK_EQ(ram.nzonas - m, 2);   /* the end mark in the next entry, then the entry (BUG-021) */
    CHECK_EQ(ram.zonas[m], Z_RAIZ);
    CHECK_EQ(ram.zonas[m + 1], Z_RAIZ);
    m = ram.nzonas;
    CHECK_EQ(pfs.crecer(pfs.ctx, id, 1), OS_OK);
    CHECK(en_orden(m));
    CHECK_EQ(ram.nzonas - m, 7);   /* 4 zero sectors, FAT1, FAT2 and the entry: nothing more */
    m = ram.nzonas;
    CHECK_EQ(pfs.quitar(pfs.ctx, id), OS_OK);
    CHECK(en_orden_liberacion(m));
    CHECK_EQ(ram.nzonas - m, 3);   /* the entry, FAT1 and FAT2 */
    CHECK_EQ(pfs.tam(pfs.ctx, id), 0);
    CONSISTENTE();
    /* A chain whose new clusters cross a sector of the FAT (256 entries each):
     * a file grown over clusters 250 to 260. */
    preparar();
    for (id = 17; id < 250; id++)
        fat_ambas(id, 0xFFF7);   /* bad: not free, not lost */
    CHECK_EQ(pfs.buscar(pfs.ctx, FILES_ROOT, "H9A.TXT", 7, &id, &found_attr), OS_OK);
    m = ram.nzonas;
    CHECK_EQ(pfs.crecer(pfs.ctx, id, 12u * BC), OS_OK);
    CHECK(en_orden(m));
    CHECK_EQ(fat_de(FAT1, 2), 250);
    CHECK_EQ(fat_de(FAT1, 255), 256);
    CHECK_EQ(fat_de(FAT1, 260), 0xFFFF);
    CHECK_EQ(fat_de(FAT2, 255), 256);
    CONSISTENTE();
}

/* ---- a failure of the device at every write of a request (D-333, 1; D-334, 15) */

/* The 8.3 name of root entry e, as a name for buscar ("BASE.EXT"). */
static uint32_t nombre_de(uint32_t e, char *n)
{
    uint32_t i, k = 0;

    for (i = 0; i < 8 && *dir(e, i) != ' '; i++)
        n[k++] = (char)*dir(e, i);
    if (*dir(e, 8) != ' ') {
        n[k++] = '.';
        for (i = 8; i < 11 && *dir(e, i) != ' '; i++)
            n[k++] = (char)*dir(e, i);
    }
    n[k] = 0;
    return k;
}

static uint8_t lect_a[65536], lect_b[65536];

/*
 * The state that fat16.c keeps in memory (the first cluster and the size of
 * every entry it has handed out as an id) agrees with the volume (D-334,
 * 15): for every such entry, a fresh mount of the same disk finds the same
 * entry under its name and gives the same size, the same status of a read
 * of the whole file and the same bytes.
 */
static void coherente(void)
{
    static struct files_fat16 fresco;
    struct files_pfs pf;
    struct blq_particion p2;
    struct blq_mbr_entrada m2;
    struct blq_diagnostico d2;
    uint32_t e, id2, largo, t, k;
    char n[13];

    if (blq_particion_abrir(&p2, &disco, &m2, &d2) != BLQ_MBR_OK) {
        CHECK(0);
        return;
    }
    CHECK_EQ(files_fat16_montar(&fresco, &p2.vista, &d2), FAT16_OK);
    files_fat16_pfs(&fresco, FAT16_MODO_LECTURA, &pf);
    /* Every identity in use of the root (Spec H10, H10b: the identity is the
     * first cluster of the directory, 0 for the root, and the index). */
    for (k = 0; k < FAT16_IDS_MAX; k++) {
        if (fat.ent[k].uses == 0 || fat.ent[k].removed || fat.ent[k].id >> 16 != 0)
            continue;
        e = fat.ent[k].id;
        CHECK(*dir(e, 0) != 0 && *dir(e, 0) != 0xE5);   /* an id of fat16.c is a live entry */
        largo = nombre_de(e, n);
        id2 = 999;
        CHECK_EQ(pf.buscar(pf.ctx, FILES_ROOT, n, largo, &id2, &found_attr), OS_OK);
        CHECK_EQ(id2, e);
        t = (uint32_t)pfs.tam(pfs.ctx, e);
        CHECK_EQ(t, pf.tam(pf.ctx, e));
        if (t <= sizeof lect_a) {
            CHECK_EQ(pfs.leer(pfs.ctx, e, 0, lect_a, t), pf.leer(pf.ctx, e, 0, lect_b, t));
            CHECK(memcmp(lect_a, lect_b, t) == 0);
        }
        pf.release(pf.ctx, id2);
    }
}

/* What the operation on another file gave (D-334, 15). */
struct despues {
    enum os_status abrir, escribir, releer;
    uint64_t escritos, leidos;
};

#define BYTE_OTRO 0xA5u   /* the content of the other file; in no file of the template */

static uint8_t otro[5000];

/*
 * After a failure: another file is created and grown by 5000 bytes (3
 * clusters, taken by first fit), then the file of the scenario is read
 * whole. Its bytes go to lect_a.
 */
static void operar_otro(const char *archivo, struct despues *r)
{
    char ruta[32];

    memset(otro, BYTE_OTRO, sizeof otro);
    memset(r, 0, sizeof *r);
    r->escribir = r->releer = OS_INTERNAL;
    r->abrir = abrir(2, "/disk/OTRO.TXT", NUEVO, RW);
    if (r->abrir == OS_OK) {
        r->escribir = escribir(2, otro, sizeof otro, &r->escritos);
        cerrar(2);
    }
    snprintf(ruta, sizeof ruta, "/disk/%s", archivo);
    r->releer = abrir(3, ruta, ABRE, R);
    if (r->releer == OS_OK) {
        uint64_t m = 0;

        do {
            r->releer = files_leer(&fs, os_procid_index(P1), hd(3), lect_a + r->leidos, 512, &m);
            r->leidos += m;
        } while (r->releer == OS_OK && m > 0 && r->leidos + 512 <= sizeof lect_a);
        files_cerrar(&fs, P1, hd(3));
    }
}

static struct escritura diario_a[MAX_DIARIO], diario_b[MAX_DIARIO];

struct escenario {
    const char *nombre;
    void (*antes)(void);            /* on the mounted volume, before the counted writes; or NULL */
    enum os_status (*correr)(void);
    const char *archivo;            /* the file it acts on, read before and after */
    int tamano;                     /* 1: a growth of a file with clusters: its entry may stay behind its
                                       chain, and the file may keep the new size */
};

static enum os_status crear_y_escribir(void)
{
    uint64_t s;
    enum os_status st = abrir(1, "/disk/NUEVO.TXT", NUEVO, W);

    if (st != OS_OK)
        return st;
    st = escribir(1, (const uint8_t *)"0123456789", 10, &s);
    if (st == OS_OK && s != 10)
        st = OS_INTERNAL;
    cerrar(1);
    return st;
}

static enum os_status crear_con_cbfile(void)
{
    enum os_status st = abrir_p(P1, 1, "/disk/NUEVO.TXT", NUEVO, W, 5000, NULL);

    if (st == OS_OK)
        cerrar(1);
    return st;
}

static enum os_status reemplazar(const char *ruta, uint64_t cb)
{
    enum os_status st = abrir_p(P1, 1, ruta, REEMPLAZA, W, cb, NULL);

    if (st == OS_OK)
        cerrar(1);
    return st;
}

static enum os_status reemplazar_varios(void) { return reemplazar("/disk/VARIOS.TXT", 3000); }
static enum os_status reemplazar_varios_0(void) { return reemplazar("/disk/VARIOS.TXT", 0); }
static enum os_status reemplazar_h9a_0(void) { return reemplazar("/disk/H9A.TXT", 0); }

static enum os_status quitar_nombre(const char *n)
{
    uint32_t id = 0;
    enum os_status st = pfs.buscar(pfs.ctx, FILES_ROOT, n, (uint32_t)strlen(n), &id, &found_attr);

    return st != OS_OK ? st : pfs.quitar(pfs.ctx, id);
}

static enum os_status quitar_varios(void) { return quitar_nombre("VARIOS.TXT"); }
static enum os_status quitar_h9a(void) { return quitar_nombre("H9A.TXT"); }

static enum os_status crecer_h9a(void)
{
    uint64_t s, pos;
    enum os_status st = abrir(1, "/disk/H9A.TXT", ABRE, W);

    if (st != OS_OK)
        return st;
    mover(1, 40);
    st = escribir(1, fuente, 4000, &s);
    pos = posicion(1);
    if (st != OS_OK && (s != 0 || pos != 40))
        st = OS_INTERNAL;   /* a failed chunk: 0 bytes and the position where it was */
    cerrar(1);
    return st;
}

/* H9A.TXT grown to 12 clusters, 2 and 250 to 260 (17 to 249 bad): its chain
 * crosses the first sector of each FAT (256 entries), so freeing it takes
 * two writes in each FAT. */
static void h9a_en_dos_sectores(void)
{
    uint32_t id = 0, c;

    for (c = 17; c < 250; c++)
        fat_ambas(c, 0xFFF7);
    CHECK_EQ(pfs.buscar(pfs.ctx, FILES_ROOT, "H9A.TXT", 7, &id, &found_attr), OS_OK);
    CHECK_EQ(pfs.crecer(pfs.ctx, id, 12u * BC), OS_OK);
    CHECK_EQ(fat_de(FAT1, 255), 256);
}

static uint8_t original[65536];

static void fallas(void)
{
    static const struct escenario esc[] = {
        {"crear y escribir 10 bytes", NULL, crear_y_escribir, "NUEVO.TXT", 0},
        {"crear con cbFile 5000", NULL, crear_con_cbfile, "NUEVO.TXT", 0},
        {"reemplazar VARIOS.TXT con cbFile 3000", NULL, reemplazar_varios, "VARIOS.TXT", 0},
        {"reemplazar VARIOS.TXT con cbFile 0", NULL, reemplazar_varios_0, "VARIOS.TXT", 0},
        {"reemplazar H9A.TXT de 12 clusteres en dos sectores de FAT con cbFile 0", h9a_en_dos_sectores,
         reemplazar_h9a_0, "H9A.TXT", 0},
        {"quitar VARIOS.TXT", NULL, quitar_varios, "VARIOS.TXT", 0},
        {"quitar H9A.TXT de 12 clusteres en dos sectores de FAT", h9a_en_dos_sectores, quitar_h9a, "H9A.TXT", 0},
        {"crecer H9A.TXT de 40 a 4040 bytes", NULL, crecer_h9a, "H9A.TXT", 1},
    };
    static const char *const zonas[] = {"otra", "datos", "FAT1", "FAT2", "raiz"};
    uint32_t i, n, k, t, id;
    unsigned corruptos = 0, otros_ok = 0;

    llenar('F');
    for (i = 0; i < sizeof esc / sizeof esc[0]; i++) {
        unsigned total, base;
        uint8_t registro[MAX_REGISTRO];

        preparar();
        if (esc[i].antes)
            esc[i].antes();
        base = ram.escrituras;
        CHECK_EQ(ram.nzonas, base);
        CHECK_EQ(esc[i].correr(), OS_OK);
        CONSISTENTE();
        total = ram.escrituras - base;
        memcpy(registro, ram.zonas + base, MAX_REGISTRO - base);
        printf("  fallas: %s: %u escrituras\n", esc[i].nombre, total);
        for (n = 1; n <= total; n++) {
            uint64_t tam_original = 0;
            struct despues r1, r2;
            unsigned j;

            preparar();
            if (esc[i].antes)
                esc[i].antes();
            base = ram.escrituras;
            /* The file of the scenario before the request, read by the PFS. */
            if (pfs.buscar(pfs.ctx, FILES_ROOT, esc[i].archivo, (uint32_t)strlen(esc[i].archivo), &id, &found_attr) == OS_OK) {
                tam_original = pfs.tam(pfs.ctx, id);
                CHECK_EQ(pfs.leer(pfs.ctx, id, 0, original, (uint32_t)tam_original), OS_OK);
            }
            ram.falla_n = base + n;
            CHECK_EQ(esc[i].correr(), OS_IO_ERROR);
            CHECK_EQ(fat.diag.operacion, BLQ_OP_ESCRIBIR);
            comprobar();
            printf("    falla en la escritura %u (%s)%s: hallazgos=%u", n, zonas[registro[n - 1]],
                   ram.nzonas - base == n ? ", luego quitar" : "", inf.total);
            for (t = 0; t < COMP_TIPOS; t++) {
                if (inf.cuenta[t])
                    printf(" %s=%u", comp_nombre((enum comp_tipo)t), inf.cuenta[t]);
            }
            /* D-334 (15): a failure may leave lost clusters and FAT copies
             * that differ, never a chain that reaches a free or bad cluster,
             * a cluster reached twice or an entry that breaks the rules. Only
             * the growth of a file that has clusters may leave its entry
             * behind its chain (the order of an allocation, D-333, 1). */
            CHECK_EQ(inf.cuenta[COMP_CADENA], 0);
            CHECK_EQ(inf.cuenta[COMP_COMPARTIDO], 0);
            CHECK_EQ(inf.cuenta[COMP_VALOR], 0);
            CHECK_EQ(inf.cuenta[COMP_BPB], 0);
            CHECK_EQ(inf.cuenta[COMP_FAT0], 0);
            CHECK_EQ(inf.cuenta[COMP_ENTRADA], 0);
            CHECK_EQ(inf.cuenta[COMP_REPETIDA], 0);
            if (!esc[i].tamano)
                CHECK_EQ(inf.cuenta[COMP_TAMANO], 0);
            if (registro[n - 1] == Z_DATOS)
                CHECK_EQ(inf.total, 0);
            for (k = 0; k < n - 1; k++)
                CHECK_EQ(ram.zonas[base + k], registro[k]);   /* the same writes up to the failure */
            /* Nothing after it, but the undo of crear: one write of the root. */
            CHECK(ram.nzonas - base == n - 1 || (ram.nzonas - base == n && ram.zonas[base + n - 1] == Z_RAIZ));
            ram.falla_n = 0;
            /* c. The memory of the mounted instance agrees with the volume. */
            coherente();
            /* b. Another file takes free clusters, on the mounted instance;
             * then the same on a fresh mount of the same disk. Both give the
             * same answers and the same writes. */
            ram.diario = diario_a;
            ram.ndiario = ram.desborde = 0;
            operar_otro(esc[i].archivo, &r1);
            ram.diario = NULL;
            comprobar();
            CHECK_EQ(inf.cuenta[COMP_COMPARTIDO], 0);
            CHECK_EQ(inf.cuenta[COMP_CADENA], 0);
            printf("; otro archivo: %s", r1.escribir == OS_OK ? "OK" : r1.escribir == OS_CORRUPT ? "CORRUPT" : "?");
            CHECK(r1.abrir == OS_OK);
            CHECK((r1.escribir == OS_OK && r1.escritos == sizeof otro) ||
                  (r1.escribir == OS_CORRUPT && r1.escritos == 0));
            corruptos += r1.escribir == OS_CORRUPT;
            otros_ok += r1.escribir == OS_OK;
            /* The file of the scenario never shows the other file: its old
             * bytes, or none (truncated or removed); a growth keeps its old
             * bytes and adds zeros or the bytes it wrote. */
            if (r1.releer == OS_OK && r1.leidos > 0 && tam_original > 0) {
                CHECK(r1.leidos >= tam_original);
                if (!esc[i].tamano)
                    CHECK_EQ(r1.leidos, tam_original);
                CHECK(memcmp(lect_a, original, (size_t)tam_original) == 0);
            }
            for (k = 0; k < r1.leidos; k++)
                CHECK(lect_a[k] != BYTE_OTRO);
            CHECK(r1.releer == OS_OK || r1.releer == OS_NOT_FOUND);
            printf(", %s releido %llu bytes\n", esc[i].archivo, (unsigned long long)r1.leidos);
            CHECK_EQ(ram.desborde, 0);
            for (j = ram.ndiario; j-- > 0;)
                memcpy(ram.d + diario_a[j].lba * BLQ_SECTOR, diario_a[j].antes, BLQ_SECTOR);
            k = ram.ndiario;
            montar_en(FAT16_MODO_ESCRITURA);
            ram.diario = diario_b;
            ram.ndiario = 0;
            operar_otro(esc[i].archivo, &r2);
            ram.diario = NULL;
            CHECK_EQ(r2.abrir, r1.abrir);
            CHECK_EQ(r2.escribir, r1.escribir);
            CHECK_EQ(r2.escritos, r1.escritos);
            CHECK_EQ(r2.releer, r1.releer);
            CHECK_EQ(r2.leidos, r1.leidos);
            CHECK_EQ(ram.ndiario, k);
            for (j = 0; j < k && j < ram.ndiario; j++) {
                CHECK_EQ(diario_b[j].lba, diario_a[j].lba);
                CHECK(memcmp(diario_b[j].despues, diario_a[j].despues, BLQ_SECTOR) == 0);
            }
        }
    }
    printf("  fallas: el otro archivo crecio en %u casos y dio CORRUPT en %u\n", otros_ok, corruptos);
}

/* ---- FAT1 and FAT2 that differ (D-334, 15) */

/*
 * What lookup, read, allocation and release do when FAT1 and FAT2 differ,
 * as a failure between the two can leave them. Two kinds: a cluster free in
 * FAT1 but in use in FAT2 (a release stopped between FAT1 and FAT2), and a
 * cluster in use in FAT1 but free in FAT2 (an allocation stopped there).
 */
static void copias_distintas(void)
{
    uint64_t s, n;
    uint32_t id = 0;
    unsigned antes;

    /* 1. Clusters 17 and 18 free in FAT1, a lost chain in FAT2. */
    preparar();
    poner16(FAT2, 17u * 2u, 18);
    poner16(FAT2, 18u * 2u, 0xFFFF);
    comprobar();
    CHECK_EQ(inf.cuenta[COMP_COPIAS], 1);
    /* Lookup and read do not use FAT2: unchanged. */
    CHECK_EQ(abrir(1, "/disk/VARIOS.TXT", ABRE, R), OS_OK);
    CHECK_EQ(leer_todo(1, &n), OS_OK);
    CHECK_EQ(n, le32(RAIZ, entrada("VARIOS  TXT") * 32u + 28u));
    cerrar(1);
    /* The free space counts FAT1: the two clusters count as free. */
    CHECK_EQ(free_bytes(vol), (uint64_t)(CLUSTERS - 15u) * BC);
    /* Allocation: the first fit is 17, free in FAT1 but not in FAT2:
     * CORRUPT, with nothing written. */
    CHECK_EQ(abrir(1, "/disk/H9A.TXT", ABRE, W), OS_OK);
    CHECK_EQ(mover(1, 3000), OS_OK);
    antes = ram.escrituras;
    CHECK_EQ(escribir(1, (const uint8_t *)"x", 1, &s), OS_CORRUPT);
    CHECK_EQ(s, 0);
    CHECK_EQ(ram.escrituras, antes);
    cerrar(1);
    CHECK_EQ(abrir_p(P1, 1, "/disk/NUEVO.TXT", NUEVO, W, 1, NULL), OS_CORRUPT);
    CHECK_EQ(entrada("NUEVO   TXT"), 512);   /* the undo removed the entry */
    /* Creating an empty file needs no cluster. */
    CHECK_EQ(abrir(1, "/disk/VACIO.TXT", NUEVO, W), OS_OK);
    cerrar(1);
    /* Release of a file whose own chain agrees: done. Its clusters, before
     * 17, are then the first fit, so an allocation works again. */
    CHECK_EQ(reemplazar("/disk/VARIOS.TXT", 0), OS_OK);
    CHECK_EQ(abrir(1, "/disk/H9A.TXT", ABRE, W), OS_OK);
    CHECK_EQ(mover(1, 3000), OS_OK);
    CHECK_EQ(escribir(1, (const uint8_t *)"x", 1, &s), OS_OK);
    CHECK_EQ(s, 1);
    cerrar(1);
    CHECK(fat_de(FAT1, 2) < 17u);
    comprobar();
    CHECK_EQ(inf.cuenta[COMP_COPIAS], 1);
    CHECK_EQ(inf.cuenta[COMP_COMPARTIDO], 0);
    CHECK_EQ(inf.cuenta[COMP_CADENA], 0);

    /* 2. Cluster 17 in use in FAT1 (lost), free in FAT2. */
    preparar();
    poner16(FAT1, 17u * 2u, 0xFFFF);
    comprobar();
    CHECK_EQ(inf.cuenta[COMP_COPIAS], 1);
    CHECK_EQ(inf.cuenta[COMP_PERDIDO], 1);
    CHECK_EQ(free_bytes(vol), (uint64_t)(CLUSTERS - 16u) * BC);
    /* Allocation skips 17, in use in FAT1, and takes 18. */
    CHECK_EQ(abrir(1, "/disk/H9A.TXT", ABRE, W), OS_OK);
    CHECK_EQ(mover(1, 3000), OS_OK);
    CHECK_EQ(escribir(1, (const uint8_t *)"x", 1, &s), OS_OK);
    CHECK_EQ(s, 1);
    cerrar(1);
    CHECK_EQ(fat_de(FAT1, 2), 18);
    CHECK_EQ(fat_de(FAT2, 2), 18);
    CHECK_EQ(fat_de(FAT2, 17), 0);
    comprobar();
    CHECK_EQ(inf.cuenta[COMP_COMPARTIDO], 0);
    CHECK_EQ(inf.cuenta[COMP_CADENA], 0);
    CHECK_EQ(inf.cuenta[COMP_PERDIDO], 1);

    /* 3. The chain of a file differs: VARIOS.TXT links to 17 in FAT1 only
     * (a growth stopped after FAT1). Read follows FAT1 and stops at the
     * size; writing, replacing and removing it are CORRUPT, with nothing
     * written. */
    preparar();
    CHECK_EQ(pfs.buscar(pfs.ctx, FILES_ROOT, "VARIOS.TXT", 10, &id, &found_attr), OS_OK);
    {
        uint32_t c = first_cluster_of(id), v;

        while ((v = fat_de(FAT1, c)) < 0xFFF8u)
            c = v;
        poner16(FAT1 + c * 2u / BLQ_SECTOR, c * 2u % BLQ_SECTOR, 17);
        poner16(FAT1, 17u * 2u, 0xFFFF);
    }
    CHECK_EQ(abrir(1, "/disk/VARIOS.TXT", ABRE, RW), OS_OK);
    CHECK_EQ(leer_todo(1, &n), OS_OK);
    CHECK_EQ(n, pfs.tam(pfs.ctx, id));
    antes = ram.escrituras;
    CHECK_EQ(mover(1, 0), OS_OK);
    CHECK_EQ(escribir(1, (const uint8_t *)"x", 1, &s), OS_CORRUPT);
    cerrar(1);
    CHECK_EQ(reemplazar("/disk/VARIOS.TXT", 0), OS_CORRUPT);
    CHECK_EQ(pfs.quitar(pfs.ctx, id), OS_CORRUPT);
    CHECK_EQ(ram.escrituras, antes);
}

/* ---- CORRUPT before any write (D-334, 13) */

static void corrupto_sin_escribir(void (*mutar)(void), const char *que)
{
    uint8_t *copia = ASIGNADO((uint8_t *)malloc((size_t)DISCO * BLQ_SECTOR));
    uint64_t s = 99;
    enum os_status st;

    preparar();
    mutar();
    memcpy(copia, ram.d, (size_t)DISCO * BLQ_SECTOR);
    ram.escrituras = 0;
    CHECK_EQ(abrir(1, "/disk/VARIOS.TXT", ABRE, RW), OS_OK);
    CHECK_EQ(mover(1, 100), OS_OK);
    st = escribir(1, (const uint8_t *)"abc", 3, &s);
    CHECK_EQ(st, OS_CORRUPT);
    CHECK_EQ(s, 0);
    CHECK_EQ(posicion(1), 100);
    CHECK_EQ(mover(1, 22400), OS_OK);
    CHECK_EQ(escribir(1, (const uint8_t *)"abc", 3, &s), OS_CORRUPT);   /* a growth */
    CHECK_EQ(posicion(1), 22400);
    cerrar(1);
    CHECK_EQ(abrir(2, "/disk/VARIOS.TXT", REEMPLAZA, W), OS_CORRUPT);
    CHECK_EQ(ram.escrituras, 0);
    CHECK(memcmp(copia, ram.d, (size_t)DISCO * BLQ_SECTOR) == 0);
    comprobar();
    printf("  corrupto (%s): hallazgos del comprobador=%u\n", que, inf.total);
    CHECK(inf.total > 0);
    free(copia);
}

static void corta(void) { fat_ambas(12, 0xFFFF); }
static void larga(void) { fat_ambas(13, 17); fat_ambas(17, 0xFFFF); }
static void bucle(void) { fat_ambas(13, 5); }
static void libre_dentro(void) { fat_ambas(8, 0); }
static void fuera(void) { fat_ambas(8, 64200); }
static void copias(void) { poner16(FAT2 + 0, 9u * 2u, 11); }

static void corrupto(void)
{
    corrupto_sin_escribir(corta, "cadena corta");
    corrupto_sin_escribir(larga, "cadena larga, como la copia X");
    corrupto_sin_escribir(bucle, "bucle");
    corrupto_sin_escribir(libre_dentro, "cluster libre dentro");
    corrupto_sin_escribir(fuera, "cluster fuera del volumen");
    corrupto_sin_escribir(copias, "FAT2 distinta en la cadena");
    /* A cluster free in FAT1 but not in FAT2 where a growth would take it. */
    {
        uint64_t s;

        preparar();
        poner16(FAT2, 17u * 2u, 0xFFFF);
        CHECK_EQ(abrir(1, "/disk/H9A.TXT", ABRE, W), OS_OK);
        CHECK_EQ(mover(1, 3000), OS_OK);
        ram.escrituras = 0;
        CHECK_EQ(escribir(1, (const uint8_t *)"x", 1, &s), OS_CORRUPT);
        CHECK_EQ(ram.escrituras, 0);
        cerrar(1);
    }
}

/* ---- lack of space and partial transfers (D-255; D-334, 14) */

/* Leaves `libres` free clusters: 17 to 16 + libres; the rest bad. */
static void dejar_libres(uint32_t libres)
{
    uint32_t c;

    for (c = 17u + libres; c <= CLUSTERS + 1u; c++)
        fat_ambas(c, 0xFFF7);
}

static void espacio(void)
{
    uint64_t s, n;
    uint8_t datos[3u * BC + 10u];

    memset(datos, 'z', sizeof datos);
    /* a. One writer: growth equal to the free space, one byte more, the last cluster. */
    reiniciar();
    dejar_libres(2);
    montar_en(FAT16_MODO_ESCRITURA);
    CHECK_EQ(free_bytes(vol), 2u * BC);
    CHECK_EQ(abrir(1, "/disk/A.TXT", NUEVO, RW), OS_OK);
    CHECK_EQ(escribir(1, datos, 2u * BC + 1u, &s), OS_OK);   /* D-255 (1): nothing */
    CHECK_EQ(s, 0);
    CHECK_EQ(posicion(1), 0);
    CHECK_EQ(fat_de(FAT1, 17), 0);
    CHECK_EQ(escribir(1, datos, 2u * BC, &s), OS_OK);
    CHECK_EQ(s, 2u * BC);
    CHECK_EQ(free_bytes(vol), 0);
    CHECK_EQ(escribir(1, datos, 1, &s), OS_OK);
    CHECK_EQ(s, 0);
    CHECK_EQ(abrir_p(P1, 2, "/disk/B.TXT", NUEVO, W, 1, NULL), OS_NO_MEMORY);
    CHECK_EQ(abrir(2, "/disk/B.TXT", NUEVO, W), OS_OK);   /* an empty file needs no cluster */
    cerrar(2);
    cerrar(1);
    CONSISTENTE();
    /* Crossing a cluster boundary with the last free cluster. */
    reiniciar();
    dejar_libres(1);
    montar_en(FAT16_MODO_ESCRITURA);
    CHECK_EQ(abrir(1, "/disk/H9A.TXT", ABRE, RW), OS_OK);
    CHECK_EQ(mover(1, 2040), OS_OK);
    CHECK_EQ(escribir(1, datos, 20, &s), OS_OK);
    CHECK_EQ(s, 20);
    CHECK_EQ(fat_de(FAT1, 2), 17);
    CHECK_EQ(escribir(1, datos, 2048, &s), OS_OK);
    CHECK_EQ(s, 0);
    cerrar(1);
    CONSISTENTE();

    /* b. Two writers on different files whose byte reservations would fit
     * but whose clusters do not. One free cluster (2048 bytes). A (process
     * P1, H9A.TXT of 40 bytes) starts a call of 3 bytes at 2046 in chunks of
     * 1 and 2: the growth from 40 to 2049 bytes takes one cluster, which it
     * reserves (D-255, 3, precision of 24 December 2026). B (process P2, a
     * new file) asks 2046 bytes, one cluster: none is left, so B is refused
     * whole (D-255, 1). A's second chunk takes its reserved cluster. Before,
     * the reservation counted 2 bytes, B took the cluster and A ended
     * partial with NO_MEMORY (D-334, 14). */
    reiniciar();
    dejar_libres(1);
    montar_en(FAT16_MODO_ESCRITURA);
    CHECK_EQ(abrir_p(P1, 1, "/disk/H9A.TXT", ABRE, RW, 0, NULL), OS_OK);
    CHECK_EQ(abrir_p(P2, 1, "/disk/B.TXT", NUEVO, RW, 0, NULL), OS_OK);
    CHECK_EQ(mover(1, 2046), OS_OK);
    {
        uint64_t e = 0;

        /* A, first chunk: 1 byte at 2046 of a call of 3 bytes; it reserves one cluster. */
        CHECK_EQ(files_escribir(&fs, os_procid_index(P1), 0, hd(1), datos, 1, 3, 0, &e), OS_OK);
        CHECK_EQ(e, 1);
        CHECK_EQ(fs.vol[vol].reservado, BC);
        CHECK_EQ(fat_de(FAT1, 17), 0);
        /* B, a call of 2046 bytes: 2048 free bytes - 2048 reserved = 0. */
        CHECK_EQ(files_escribir(&fs, os_procid_index(P2), 0, hd(1), datos, 2046, 2046, 0, &e), OS_OK);
        CHECK_EQ(e, 0);
        CHECK_EQ(fat_de(FAT1, 17), 0);
        /* A, second chunk: 2 bytes at 2047 and 2048; byte 2048 takes the reserved cluster. */
        CHECK_EQ(files_escribir(&fs, os_procid_index(P1), 0, hd(1), datos + 1, 2, 3, 1, &e), OS_OK);
        CHECK_EQ(e, 2);
        printf("  espacio b: B se rechaza entero y A escribe sus 3 bytes; "
               "reservado del volumen=%llu\n", (unsigned long long)fs.vol[vol].reservado);
    }
    CHECK_EQ(posicion(1), 2049);
    CHECK_EQ(le32(RAIZ, 28u), 2049);
    CHECK_EQ(fat_de(FAT1, 2), 17);
    CHECK_EQ(fat_de(FAT1, 17), 0xFFFF);
    CHECK_EQ(le32(RAIZ, entrada("B       TXT") * 32u + 28u), 0);
    /* c. The reservations are released: none is left. With no free cluster,
     * a growth inside the last cluster of the file takes no unit and works,
     * as in ArcaOS (LIB2.TXT, k1 to k3); one that needs a new cluster writes
     * nothing (D-255, 1). Before, the first one was refused too. */
    CHECK_EQ(fs.vol[vol].reservado, 0);
    CHECK_EQ(free_bytes(vol), 0);
    CHECK_EQ(escribir(1, datos, 1, &s), OS_OK);
    CHECK_EQ(s, 1);
    CHECK_EQ(le32(RAIZ, 28u), 2050);
    CHECK_EQ(escribir(1, datos, BC, &s), OS_OK);
    CHECK_EQ(s, 0);
    CHECK_EQ(posicion(1), 2050);
    CHECK_EQ(le32(RAIZ, 28u), 2050);
    CHECK_EQ(fs.vol[vol].reservado, 0);
    printf("  espacio c: sin clusteres libres, 1 byte dentro del ultimo cluster de H9A.TXT se escribe; "
           "un cluster nuevo da 0 bytes (D-255, 1)\n");
    CONSISTENTE();
    files_cerrar(&fs, P2, hd(1));
    cerrar(1);
    /* After a failed write of the device, the reservation is released too. */
    reiniciar();
    dejar_libres(4);
    montar_en(FAT16_MODO_ESCRITURA);
    CHECK_EQ(abrir(1, "/disk/C.TXT", NUEVO, RW), OS_OK);
    ram.falla_n = ram.escrituras + 1;
    CHECK_EQ(escribir_p(P1, 0, 1, datos, 3u * BC, 2048, &s), OS_IO_ERROR);
    CHECK_EQ(s, 0);
    CHECK_EQ(fs.vol[vol].reservado, 0);
    ram.falla_n = 0;
    CHECK_EQ(escribir_p(P1, 0, 1, datos, 3u * BC, 2048, &s), OS_OK);
    CHECK_EQ(s, 3u * BC);
    CHECK_EQ(leer_todo(1, &n), OS_OK);
    CHECK_EQ(n, 3u * BC);
    cerrar(1);
    CONSISTENTE();
    /* A partial transfer: the device fails in the third chunk; the first two stay. */
    reiniciar();
    montar_en(FAT16_MODO_ESCRITURA);
    CHECK_EQ(abrir(1, "/disk/D.TXT", NUEVO, RW), OS_OK);
    {
        unsigned antes;

        CHECK_EQ(escribir_p(P1, 0, 1, datos, 1024, 512, &s), OS_OK);
        antes = ram.escrituras;
        CHECK_EQ(mover(1, 0), OS_OK);
        CHECK_EQ(escribir_p(P1, 0, 1, datos, 1024, 512, &s), OS_OK);   /* overwrite: 2 writes */
        CHECK_EQ(ram.escrituras - antes, 2);
        ram.falla_n = ram.escrituras + 3;
        CHECK_EQ(mover(1, 0), OS_OK);
        CHECK_EQ(escribir_p(P1, 0, 1, datos, 3u * 512u, 512, &s), OS_IO_ERROR);
        CHECK_EQ(s, 1024);   /* in the file; not in pcbActual (D-224, 3) */
        CHECK_EQ(posicion(1), 1024);
        ram.falla_n = 0;
    }
    cerrar(1);
    CONSISTENTE();
    /* D-255 (5) in a later chunk: another thread moves the shared position
     * past the reservation, and the chunk needs clusters that are not free:
     * NO_MEMORY, never IO_ERROR (D-334, 14, precision of 14 December 2026). */
    reiniciar();
    dejar_libres(1);
    montar_en(FAT16_MODO_ESCRITURA);
    CHECK_EQ(abrir(1, "/disk/E.TXT", NUEVO, RW), OS_OK);
    {
        uint64_t e = 0;

        /* A call of 2 bytes in chunks of 1: it reserves one cluster, which
         * the first chunk takes (cluster 17); nothing stays reserved. */
        CHECK_EQ(files_escribir(&fs, os_procid_index(P1), 0, hd(1), datos, 1, 2, 0, &e), OS_OK);
        CHECK_EQ(e, 1);
        CHECK_EQ(fs.vol[vol].reservado, 0);
        CHECK_EQ(mover(1, 5000), OS_OK);   /* another thread seeks */
        CHECK_EQ(files_escribir(&fs, os_procid_index(P1), 0, hd(1), datos + 1, 1, 2, 1, &e), OS_NO_MEMORY);
        CHECK_EQ(e, 0);
        CHECK_EQ(fs.vol[vol].reservado, 0);
        CHECK_EQ(posicion(1), 5000);
        CHECK_EQ(le32(RAIZ, entrada("E       TXT") * 32u + 28u), 1);
    }
    cerrar(1);
    CONSISTENTE();
}

/* The first chunk when crecer answers NO_MEMORY although the free bytes
 * admitted it (D-334, 14): reachable only if the free space of the PFS
 * overstates its clusters, which fat16.c does not; a PFS whose libre lies
 * shows the answer of the LFS and that crecer changes nothing. */
static enum os_status libre_falso(void *ctx, uint64_t *bytes)
{
    (void)ctx;
    *bytes = 1ull << 40;
    return OS_OK;
}

static void primer_trozo_sin_clusteres(void)
{
    struct files_pfs falso;
    uint64_t s;
    uint32_t v2;

    reiniciar();
    dejar_libres(1);
    montar_en(FAT16_MODO_ESCRITURA);
    falso = pfs;
    falso.libre = libre_falso;
    files_init(&fs, vigente, reserva, PIDS, RANURAS);
    CHECK_EQ(files_montar(&fs, "disk", 4, &falso, &v2), OS_OK);
    CHECK_EQ(abrir(1, "/disk/H9A.TXT", ABRE, RW), OS_OK);
    CHECK_EQ(mover(1, 40), OS_OK);
    ram.escrituras = 0;
    CHECK_EQ(escribir_p(P1, 0, 1, fuente, 3u * BC, 4096, &s), OS_OK);   /* two chunks; the first needs 3 clusters */
    CHECK_EQ(s, 0);
    CHECK_EQ(posicion(1), 40);
    CHECK_EQ(ram.escrituras, 0);   /* crecer is atomic: nothing written */
    CHECK_EQ(fs.vol[v2].reservado, 0);
    CHECK_EQ(escribir_p(P1, 0, 1, fuente, 1u * BC, 512, &s), OS_OK);   /* fits: one cluster */
    CHECK_EQ(s, BC);
    CHECK_EQ(escribir_p(P1, 0, 1, fuente, 2u * BC, 1024, &s), OS_NO_MEMORY);   /* later chunk */
    CHECK(s > 0 && s < 2u * BC);
    cerrar(1);
    CONSISTENTE();
}

/* A failure of quitar while undoing a create (the device fails during the
 * growth of cbFile, then works): the entry is removed and the volume is
 * consistent. */
static void deshacer(void)
{
    preparar();
    ram.falla_n = 14;   /* the last of the 12 zero sectors, after the end mark and the entry (BUG-021) */
    CHECK_EQ(abrir_p(P1, 1, "/disk/NUEVO.TXT", NUEVO, W, 5000, NULL), OS_IO_ERROR);
    CHECK_EQ(entrada("NUEVO   TXT"), 512);
    CHECK_EQ(*dir(4, 0), 0);
    CONSISTENTE();
}

/*
 * BUG-022: a failed read of FAT1 while the LFS counts the free space gives
 * IO_ERROR, never «no space»: in the first chunk of a write (0 bytes,
 * nothing written, nothing reserved, the position unchanged) and in a create
 * with cbFile (no entry). A real lack of space still gives OK with 0 bytes in
 * the first chunk (D-255, 1; D-334, 14) and NO_MEMORY in a create.
 */
static enum blq_resultado read_failing_fat1(void *ctx, uint64_t lba, uint32_t n, uint8_t *buf,
                                            struct blq_diagnostico *d)
{
    if (lba <= FAT1 && FAT1 < lba + n) {
        blq_diagnosticar(d, BLQ_ERROR_DISPOSITIVO, BLQ_OP_LEER, lba, n, BLQ_FASE_DISPOSITIVO, 0x51, 0x10, 1);
        return BLQ_ERROR_DISPOSITIVO;
    }
    return ram_leer(ctx, lba, n, buf, d);
}

static void free_space_read_failure(void)
{
    static const struct blq_dispositivo failing_disk = {&ram, ram_info, read_failing_fat1, ram_escribir,
                                                        ram_vaciar};
    const uint8_t byte = 0x41;
    uint64_t s = 0, bytes = 1;
    uint32_t k;

    for (k = 0; k < 2; k++) {   /* 0: the read of FAT1 fails; 1: no free cluster */
        reiniciar();
        if (k == 1)
            dejar_libres(0);
        montar_en(FAT16_MODO_ESCRITURA);
        CHECK_EQ(abrir(1, "/disk/NUEVO.TXT", NUEVO, RW), OS_OK);
        if (k == 0)
            part.disco = &failing_disk;
        ram.escrituras = 0;
        fat.fallas = 0;
        CHECK_EQ(escribir_p(P1, 0, 1, &byte, 1, 1, &s), k == 0 ? OS_IO_ERROR : OS_OK);
        CHECK_EQ(s, 0);
        CHECK_EQ(ram.escrituras, 0);
        CHECK_EQ(fs.vol[vol].reservado, 0);
        CHECK_EQ(posicion(1), 0);
        CHECK_EQ(fat.fallas != 0, k == 0);
        CHECK_EQ(files_libre(&fs, vol, &bytes), k == 0 ? OS_IO_ERROR : OS_OK);
        CHECK_EQ(bytes, 0);
        CHECK_EQ(abrir_p(P1, 2, "/disk/CONSIZE.TXT", NUEVO, RW, 1, NULL), k == 0 ? OS_IO_ERROR : OS_NO_MEMORY);
        CHECK_EQ(ram.escrituras, 0);
        CHECK_EQ(entrada("CONSIZE TXT"), 512);
        cerrar(1);
        part.disco = &disco;
        CONSISTENTE();
    }
}

/*
 * BUG-022, second review. A device that fails every read of one sector,
 * failing_lba. a: a later chunk whose position moved past the reservation
 * counts the space, and the failure of FAT1 is IO_ERROR with 0 bytes, no
 * reservation, the position unchanged and no write. b: an overwrite that
 * does not grow the file counts no space, so a failure in a FAT sector
 * outside the chain of the file does not reach it: OK.
 */
static uint64_t failing_lba;

static enum blq_resultado read_failing_lba(void *ctx, uint64_t lba, uint32_t n, uint8_t *buf,
                                           struct blq_diagnostico *d)
{
    if (lba <= failing_lba && failing_lba < lba + n) {
        blq_diagnosticar(d, BLQ_ERROR_DISPOSITIVO, BLQ_OP_LEER, lba, n, BLQ_FASE_DISPOSITIVO, 0x51, 0x10, 1);
        return BLQ_ERROR_DISPOSITIVO;
    }
    return ram_leer(ctx, lba, n, buf, d);
}

static void free_space_read_failure_later(void)
{
    static const struct blq_dispositivo failing_disk = {&ram, ram_info, read_failing_lba, ram_escribir,
                                                        ram_vaciar};
    uint8_t datos[10];
    uint64_t e = 0, s = 0, bytes = 1;

    memset(datos, 'q', sizeof datos);
    /* a. A call of 3 bytes in chunks of 1 and 2: the first reserves one
     * cluster and takes it, writing 1 byte; the position then moves to 100,
     * and the read of FAT1 fails. Since the reservation counts whole units
     * (precision of D-255 of 24 December 2026), byte 102 is in the same
     * cluster: the failure now reaches the chunk through crecer, not through
     * the count of the space. */
    reiniciar();
    montar_en(FAT16_MODO_ESCRITURA);
    CHECK_EQ(abrir(1, "/disk/NUEVO.TXT", NUEVO, RW), OS_OK);
    CHECK_EQ(files_escribir(&fs, os_procid_index(P1), 0, hd(1), datos, 1, 3, 0, &e), OS_OK);
    CHECK_EQ(e, 1);
    CHECK_EQ(fs.vol[vol].reservado, 0);
    CHECK_EQ(mover(1, 100), OS_OK);
    failing_lba = FAT1;
    part.disco = &failing_disk;
    forget_copies();   /* the first chunk read that sector (Spec SC, section 7) */
    ram.escrituras = 0;
    fat.fallas = 0;
    e = 1;
    CHECK_EQ(files_escribir(&fs, os_procid_index(P1), 0, hd(1), datos + 1, 2, 3, 1, &e), OS_IO_ERROR);
    CHECK_EQ(e, 0);
    CHECK_EQ(fs.vol[vol].reservado, 0);
    CHECK_EQ(posicion(1), 100);
    CHECK_EQ(ram.escrituras, 0);
    CHECK(fat.fallas != 0);
    part.disco = &disco;
    cerrar(1);
    CONSISTENTE();

    /* b. 10 bytes at 0 of H9A.TXT (40 bytes, cluster 2, in FAT1 sector 0);
     * the second sector of FAT1 (clusters 256 to 511) fails, which a count
     * of the space would read. */
    reiniciar();
    montar_en(FAT16_MODO_ESCRITURA);
    CHECK_EQ(abrir(1, "/disk/H9A.TXT", ABRE, RW), OS_OK);
    failing_lba = FAT1 + 1u;
    part.disco = &failing_disk;
    CHECK_EQ(files_libre(&fs, vol, &bytes), OS_IO_ERROR);   /* the count reaches the sector */
    fat.fallas = 0;
    CHECK_EQ(escribir(1, datos, sizeof datos, &s), OS_OK);
    CHECK_EQ(s, sizeof datos);
    CHECK_EQ(posicion(1), sizeof datos);
    CHECK_EQ(fat.fallas, 0);
    CHECK_EQ(fs.vol[vol].reservado, 0);
    CHECK_EQ(le32(RAIZ, 28u), 40);
    CHECK(memcmp(ram.d + (uint64_t)(DATOS + (2u - 2u) * (BC / BLQ_SECTOR)) * BLQ_SECTOR, datos, sizeof datos) == 0);
    part.disco = &disco;
    cerrar(1);
    CONSISTENTE();
}


/* ---- The allocation unit (Spec H10, «Maintenance before H10e»; D-255, 3,
 * and D-334, 16, precisions of 24 December 2026). The reservation of a write
 * counts the whole clusters that its growth takes; a growth inside the last
 * cluster of the file takes none. */

/* The PFS of the volume as mounted, and wrappers that fail or count. */
static struct files_pfs real;
static enum os_status fail_libre, fail_crecer, fail_escribir;   /* OS_OK: no failure */
static uint64_t fail_crecer_past;                                /* fail_crecer only past this size */
static unsigned crecer_calls, libre_calls;

static enum os_status libre_wrap(void *ctx, uint64_t *bytes)
{
    libre_calls++;
    if (fail_libre != OS_OK)
        return fail_libre;
    return real.libre(ctx, bytes);
}

static enum os_status crecer_wrap(void *ctx, uint32_t id, uint64_t tam)
{
    crecer_calls++;
    if (fail_crecer != OS_OK && tam > fail_crecer_past)
        return fail_crecer;
    return real.crecer(ctx, id, tam);
}

static enum os_status escribir_wrap(void *ctx, uint32_t id, uint64_t pos, const uint8_t *buf, uint32_t n)
{
    if (fail_escribir != OS_OK)
        return fail_escribir;
    return real.escribir(ctx, id, pos, buf, n);
}

/* The volume with `libres` free clusters (17 on), mounted with the wrappers. */
static void unit_volume(uint32_t libres)
{
    reiniciar();
    dejar_libres(libres);
    montar_en(FAT16_MODO_ESCRITURA);
    real = fs.vol[vol].pfs;
    fs.vol[vol].pfs.libre = libre_wrap;
    fs.vol[vol].pfs.crecer = crecer_wrap;
    fs.vol[vol].pfs.escribir = escribir_wrap;
    fail_libre = fail_crecer = fail_escribir = OS_OK;
    fail_crecer_past = 0;
    crecer_calls = libre_calls = 0;
}

static uint64_t size_of(const char *n11)
{
    return le32(RAIZ, entrada(n11) * 32u + 28u);
}

/* A chunk of a call of P (slot ranura, handle h), as the monitor sends it. */
static enum os_status chunk(os_procid_t p, uint32_t ranura, uint32_t h, const uint8_t *buf, uint32_t n,
                            uint64_t total, uint64_t desde, uint64_t *e)
{
    *e = 0;
    return files_escribir(&fs, os_procid_index(p), ranura, hd(h), buf, n, total, desde, e);
}

static enum os_status seek_p(os_procid_t p, uint32_t h, int64_t off)
{
    int64_t q;

    return files_mover(&fs, os_procid_index(p), hd(h), off, 0, &q);
}

/* k1, k2, k3 and k6 of the ArcaOS session (LIB2.TXT, lines 70 to 117): three
 * files of 100 bytes take the last three clusters, then the volume is full. */
static void unit_arcaos(void)
{
    static uint8_t datos[2000];
    uint64_t s;

    memset(datos, 'k', sizeof datos);
    unit_volume(3);
    CHECK_EQ(abrir(1, "/disk/SL1.DAT", NUEVO, RW), OS_OK);
    CHECK_EQ(abrir(2, "/disk/SL2.DAT", NUEVO, RW), OS_OK);
    CHECK_EQ(abrir(3, "/disk/SL3.DAT", NUEVO, RW), OS_OK);
    CHECK_EQ(escribir(1, datos, 100, &s), OS_OK);
    CHECK_EQ(escribir(2, datos, 100, &s), OS_OK);
    CHECK_EQ(escribir(3, datos, 100, &s), OS_OK);
    CHECK_EQ(free_bytes(vol), 0);
    /* k1: 1 byte at 100 of SL1, inside its cluster: written, size 101. */
    CHECK_EQ(escribir(1, datos, 1, &s), OS_OK);
    CHECK_EQ(s, 1);
    CHECK_EQ(size_of("SL1     DAT"), 101);
    /* k2: 1947 bytes at 101: the cluster exactly full, size 2048. */
    CHECK_EQ(escribir(1, datos, 1947, &s), OS_OK);
    CHECK_EQ(s, 1947);
    CHECK_EQ(size_of("SL1     DAT"), 2048);
    /* k3: 1 byte at 2048 needs a new cluster: 0 bytes, size 2048. */
    CHECK_EQ(escribir(1, datos, 1, &s), OS_OK);
    CHECK_EQ(s, 0);
    CHECK_EQ(size_of("SL1     DAT"), 2048);
    CHECK_EQ(posicion(1), 2048);
    /* k6: 2000 bytes at 100 of SL3 cross its cluster: 0 bytes, size 100. */
    CHECK_EQ(mover(3, 100), OS_OK);
    CHECK_EQ(escribir(3, datos, 2000, &s), OS_OK);
    CHECK_EQ(s, 0);
    CHECK_EQ(size_of("SL3     DAT"), 100);
    CHECK_EQ(posicion(3), 100);
    CHECK_EQ(fs.vol[vol].reservado, 0);
    cerrar(1);
    cerrar(2);
    cerrar(3);
    CONSISTENTE();
}

/* Exact limits of a growth, of the free units and of cbFile. */
static void unit_limits(void)
{
    static uint8_t datos[3u * BC];
    uint64_t s;
    uint32_t a = 0;

    memset(datos, 'l', sizeof datos);
    /* A file of 100 bytes and no free cluster: to one byte less than the
     * unit, to the unit, and to one byte more. */
    unit_volume(1);
    CHECK_EQ(abrir(1, "/disk/L.TXT", NUEVO, RW), OS_OK);
    CHECK_EQ(escribir(1, datos, 100, &s), OS_OK);
    CHECK_EQ(free_bytes(vol), 0);
    CHECK_EQ(escribir(1, datos, BC - 1u - 100u, &s), OS_OK);
    CHECK_EQ(s, BC - 1u - 100u);
    CHECK_EQ(escribir(1, datos, 1, &s), OS_OK);
    CHECK_EQ(s, 1);
    CHECK_EQ(size_of("L       TXT"), BC);
    libre_calls = 0;
    CHECK_EQ(escribir(1, datos, 1, &s), OS_OK);
    CHECK_EQ(s, 0);
    CHECK_EQ(libre_calls, 1);
    CHECK_EQ(size_of("L       TXT"), BC);
    /* An overwrite inside the file takes no unit: the free space is not asked. */
    CHECK_EQ(mover(1, 0), OS_OK);
    libre_calls = 0;
    CHECK_EQ(escribir(1, datos, BC, &s), OS_OK);
    CHECK_EQ(s, BC);
    CHECK_EQ(libre_calls, 0);
    cerrar(1);
    CONSISTENTE();
    /* An empty file that grows by 2 clusters plus 1 byte: 3 units. With
     * exactly 3 free it fits; with one less, nothing is written. */
    unit_volume(3);
    CHECK_EQ(abrir(1, "/disk/M.TXT", NUEVO, RW), OS_OK);
    CHECK_EQ(escribir(1, datos, 2u * BC + 1u, &s), OS_OK);
    CHECK_EQ(s, 2u * BC + 1u);
    CHECK_EQ(free_bytes(vol), 0);
    cerrar(1);
    CONSISTENTE();
    unit_volume(2);
    CHECK_EQ(abrir(1, "/disk/M.TXT", NUEVO, RW), OS_OK);
    CHECK_EQ(escribir(1, datos, 2u * BC + 1u, &s), OS_OK);
    CHECK_EQ(s, 0);
    CHECK_EQ(size_of("M       TXT"), 0);
    CHECK_EQ(fat_de(FAT1, 17), 0);
    /* With 0 free units, an empty write and an empty file stay as they are. */
    unit_volume(0);
    CHECK_EQ(abrir(1, "/disk/N.TXT", NUEVO, RW), OS_OK);
    CHECK_EQ(escribir(1, datos, 0, &s), OS_OK);
    CHECK_EQ(escribir(1, datos, 1, &s), OS_OK);
    CHECK_EQ(s, 0);
    CHECK_EQ(size_of("N       TXT"), 0);
    cerrar(1);
    CONSISTENTE();
    /* A position past the end: H9A.TXT has 40 bytes (cluster 2); 1 byte at
     * 2 * BC grows it to 3 clusters, 2 units. */
    unit_volume(1);
    CHECK_EQ(abrir(1, "/disk/H9A.TXT", ABRE, RW), OS_OK);
    CHECK_EQ(mover(1, 2u * BC), OS_OK);
    CHECK_EQ(escribir(1, datos, 1, &s), OS_OK);
    CHECK_EQ(s, 0);
    CHECK_EQ(size_of("H9A     TXT"), 40);
    cerrar(1);
    unit_volume(2);
    CHECK_EQ(abrir(1, "/disk/H9A.TXT", ABRE, RW), OS_OK);
    CHECK_EQ(mover(1, 2u * BC), OS_OK);
    CHECK_EQ(escribir(1, datos, 1, &s), OS_OK);
    CHECK_EQ(s, 1);
    CHECK_EQ(size_of("H9A     TXT"), 2u * BC + 1u);
    CHECK_EQ(free_bytes(vol), 0);
    cerrar(1);
    CONSISTENTE();
    /* cbFile in a new file: one cluster free admits BC bytes, not BC + 1. */
    unit_volume(1);
    CHECK_EQ(abrir_p(P1, 1, "/disk/C1.TXT", NUEVO, RW, BC + 1u, NULL), OS_NO_MEMORY);
    CHECK_EQ(entrada("C1      TXT"), 512);
    CHECK_EQ(abrir_p(P1, 1, "/disk/C1.TXT", NUEVO, RW, BC, NULL), OS_OK);
    CHECK_EQ(size_of("C1      TXT"), BC);
    CHECK_EQ(free_bytes(vol), 0);
    /* With 0 free, cbFile 1 needs a unit; cbFile 0 needs none. */
    CHECK_EQ(abrir_p(P1, 2, "/disk/C2.TXT", NUEVO, RW, 1, NULL), OS_NO_MEMORY);
    libre_calls = 0;
    CHECK_EQ(abrir_p(P1, 2, "/disk/C2.TXT", NUEVO, RW, 0, NULL), OS_OK);
    CHECK_EQ(libre_calls, 0);
    cerrar(1);
    cerrar(2);
    CONSISTENTE();
    /* cbFile in a replaced file: H9A.TXT has 40 bytes in one cluster, and
     * no cluster is free. BC bytes take the same unit; BC + 1 need another. */
    unit_volume(0);
    CHECK_EQ(abrir_p(P1, 1, "/disk/H9A.TXT", REEMPLAZA, RW, BC + 1u, &a), OS_NO_MEMORY);
    CHECK_EQ(size_of("H9A     TXT"), 40);
    CHECK_EQ(abrir_p(P1, 1, "/disk/H9A.TXT", REEMPLAZA, RW, BC, &a), OS_OK);
    CHECK_EQ(a, GEN_OBJREF_ACTION_REPLACED);
    CHECK_EQ(size_of("H9A     TXT"), BC);
    cerrar(1);
    CONSISTENTE();
}

/* Two writers of different files compete for the last cluster: each call is
 * whole or writes nothing; inside their last clusters both work. */
static void unit_two_writers(void)
{
    static uint8_t datos[BC];
    uint64_t e;

    memset(datos, 'w', sizeof datos);
    /* B first: its call of 1 byte takes the only free cluster; the call of A
     * (3 bytes in chunks of 1 and 2, a new file) is refused at its first chunk. */
    unit_volume(1);
    CHECK_EQ(abrir_p(P1, 1, "/disk/A.TXT", NUEVO, RW, 0, NULL), OS_OK);
    CHECK_EQ(abrir_p(P2, 1, "/disk/B.TXT", NUEVO, RW, 0, NULL), OS_OK);
    CHECK_EQ(chunk(P2, 0, 1, datos, 1, 1, 0, &e), OS_OK);
    CHECK_EQ(e, 1);
    CHECK_EQ(chunk(P1, 0, 1, datos, 1, 3, 0, &e), OS_OK);
    CHECK_EQ(e, 0);
    CHECK_EQ(size_of("A       TXT"), 0);
    CHECK_EQ(fs.vol[vol].reservado, 0);
    /* Both grow inside their last cluster with no cluster free. */
    CHECK_EQ(chunk(P2, 0, 1, datos, 100, 100, 0, &e), OS_OK);
    CHECK_EQ(e, 100);
    CHECK_EQ(size_of("B       TXT"), 101);
    files_cerrar(&fs, P1, hd(1));
    files_cerrar(&fs, P2, hd(1));
    CONSISTENTE();
    /* Interleaved: A reserves the cluster with its first chunk (which takes
     * nothing yet: H9A.TXT has 40 bytes and the chunk ends at 2047); B, a
     * call of 1 byte, is refused; A's second chunk takes the cluster. */
    unit_volume(1);
    CHECK_EQ(abrir_p(P1, 1, "/disk/H9A.TXT", ABRE, RW, 0, NULL), OS_OK);
    CHECK_EQ(abrir_p(P2, 1, "/disk/B.TXT", NUEVO, RW, 0, NULL), OS_OK);
    CHECK_EQ(seek_p(P1, 1, 2046), OS_OK);
    CHECK_EQ(chunk(P1, 0, 1, datos, 1, 3, 0, &e), OS_OK);
    CHECK_EQ(e, 1);
    CHECK_EQ(chunk(P2, 0, 1, datos, 1, 1, 0, &e), OS_OK);
    CHECK_EQ(e, 0);
    CHECK_EQ(chunk(P1, 0, 1, datos + 1, 2, 3, 1, &e), OS_OK);
    CHECK_EQ(e, 2);
    CHECK_EQ(size_of("H9A     TXT"), 2049);
    CHECK_EQ(size_of("B       TXT"), 0);
    CHECK_EQ(fs.vol[vol].reservado, 0);
    files_cerrar(&fs, P1, hd(1));
    files_cerrar(&fs, P2, hd(1));
    CONSISTENTE();
}

/* The same file, with one handle and with two (D-255, 5). */
static void unit_same_file(void)
{
    static uint8_t datos[2u * BC];
    uint64_t e;

    memset(datos, 's', sizeof datos);
    /* One handle, two threads (slots 0 and 1): thread 1 starts a call of
     * BC + 1 bytes (2 units) and its first chunk takes one; thread 2 writes
     * 10 bytes at the shared position, inside the first cluster; thread 1's
     * second chunk takes its reserved unit. */
    unit_volume(2);
    CHECK_EQ(abrir(1, "/disk/S.TXT", NUEVO, RW), OS_OK);
    CHECK_EQ(chunk(P1, 0, 1, datos, 1, BC + 1u, 0, &e), OS_OK);
    CHECK_EQ(e, 1);
    CHECK_EQ(fs.vol[vol].reservado, BC);
    CHECK_EQ(chunk(P1, 1, 1, datos, 10, 10, 0, &e), OS_OK);
    CHECK_EQ(e, 10);
    CHECK_EQ(chunk(P1, 0, 1, datos, BC, BC + 1u, 1, &e), OS_OK);
    CHECK_EQ(e, BC);
    CHECK_EQ(size_of("S       TXT"), BC + 11u);
    CHECK_EQ(fs.vol[vol].reservado, 0);
    CHECK_EQ(free_bytes(vol), 0);
    cerrar(1);
    CONSISTENTE();
    /* Two handles: the call of h1 (2 * BC bytes in chunks of BC) reserves 2
     * units and its first chunk takes one. h2 (another process) writes
     * 2 * BC bytes at 0: it takes one unit from the free space. h1's second
     * chunk finds that growth made: it takes nothing, and its reservation
     * goes back with the last chunk. */
    unit_volume(3);
    CHECK_EQ(abrir_p(P1, 1, "/disk/T.TXT", NUEVO, RW, 0, NULL), OS_OK);
    CHECK_EQ(abrir_p(P2, 1, "/disk/T.TXT", ABRE, RW, 0, NULL), OS_OK);
    CHECK_EQ(chunk(P1, 0, 1, datos, BC, 2u * BC, 0, &e), OS_OK);
    CHECK_EQ(e, BC);
    CHECK_EQ(fs.vol[vol].reservado, BC);
    CHECK_EQ(chunk(P2, 0, 1, datos, 2u * BC, 2u * BC, 0, &e), OS_OK);
    CHECK_EQ(e, 2u * BC);
    CHECK_EQ(chunk(P1, 0, 1, datos, BC, 2u * BC, BC, &e), OS_OK);
    CHECK_EQ(e, BC);
    CHECK_EQ(size_of("T       TXT"), 2u * BC);
    CHECK_EQ(fs.vol[vol].reservado, 0);
    CHECK_EQ(free_bytes(vol), BC);
    /* Growths that overlap: h1 starts a call of BC bytes at 2 * BC, and its
     * first chunk, 1 byte, takes the last free unit, so h1 holds no unit
     * after it. h2 then writes 1 byte at 2 * BC, which exists now: accepted,
     * without growth. BC bytes of h2 at 2 * BC need a new unit, and none is
     * free: refused whole. h1's second chunk stays inside its unit. */
    CHECK_EQ(seek_p(P1, 1, 2u * BC), OS_OK);
    CHECK_EQ(seek_p(P2, 1, 2u * BC), OS_OK);
    CHECK_EQ(chunk(P1, 0, 1, datos, 1, BC, 0, &e), OS_OK);
    CHECK_EQ(e, 1);
    CHECK_EQ(chunk(P2, 0, 1, datos, 1, 1, 0, &e), OS_OK);
    CHECK_EQ(e, 1);   /* byte 2 * BC exists now: no growth */
    CHECK_EQ(chunk(P2, 0, 1, datos, BC, BC, 0, &e), OS_OK);
    CHECK_EQ(e, 0);   /* it needs a new unit, and none is free */
    CHECK_EQ(chunk(P1, 0, 1, datos, BC - 1u, BC, 1, &e), OS_OK);
    CHECK_EQ(e, BC - 1u);
    CHECK_EQ(size_of("T       TXT"), 3u * BC);
    CHECK_EQ(fs.vol[vol].reservado, 0);
    files_cerrar(&fs, P1, hd(1));
    files_cerrar(&fs, P2, hd(1));
    CONSISTENTE();
    /* The position moves between chunks, past the reservation: the chunk
     * takes its reserved unit and one more from the free space. */
    unit_volume(3);
    CHECK_EQ(abrir(1, "/disk/U.TXT", NUEVO, RW), OS_OK);
    CHECK_EQ(chunk(P1, 0, 1, datos, 1, BC + 1u, 0, &e), OS_OK);
    CHECK_EQ(fs.vol[vol].reservado, BC);
    CHECK_EQ(mover(1, 2u * BC), OS_OK);
    CHECK_EQ(chunk(P1, 0, 1, datos, BC, BC + 1u, 1, &e), OS_OK);
    CHECK_EQ(e, BC);
    CHECK_EQ(size_of("U       TXT"), 3u * BC);
    CHECK_EQ(fs.vol[vol].reservado, 0);
    CHECK_EQ(free_bytes(vol), 0);
    cerrar(1);
    CONSISTENTE();
    /* The same growth asked by two handles while the first still holds a
     * reserved unit (Spec H10, H10e, section 6, 2): the call of h1 (2 * BC
     * bytes in chunks of BC) reserves 2 units and its first chunk takes one,
     * so one unit stays reserved and none is free. h2 asks the growth that
     * h1's second chunk will make, BC bytes at BC: it needs one unit, and
     * the only one left is reserved, so it is refused whole. h1's second
     * chunk then takes its reserved unit. */
    unit_volume(2);
    CHECK_EQ(abrir_p(P1, 1, "/disk/V.TXT", NUEVO, RW, 0, NULL), OS_OK);
    CHECK_EQ(abrir_p(P2, 1, "/disk/V.TXT", ABRE, RW, 0, NULL), OS_OK);
    CHECK_EQ(chunk(P1, 0, 1, datos, BC, 2u * BC, 0, &e), OS_OK);
    CHECK_EQ(e, BC);
    CHECK_EQ(fs.vol[vol].reservado, BC);
    CHECK_EQ(seek_p(P2, 1, BC), OS_OK);
    crecer_calls = 0;
    CHECK_EQ(chunk(P2, 0, 1, datos, BC, BC, 0, &e), OS_OK);
    CHECK_EQ(e, 0);
    CHECK_EQ(crecer_calls, 0);
    CHECK_EQ(size_of("V       TXT"), BC);
    CHECK_EQ(fs.vol[vol].reservado, BC);
    CHECK_EQ(chunk(P1, 0, 1, datos, BC, 2u * BC, BC, &e), OS_OK);
    CHECK_EQ(e, BC);
    CHECK_EQ(size_of("V       TXT"), 2u * BC);
    CHECK_EQ(fs.vol[vol].reservado, 0);
    CHECK_EQ(free_bytes(vol), 0);
    files_cerrar(&fs, P1, hd(1));
    files_cerrar(&fs, P2, hd(1));
    CONSISTENTE();
}

/* Another writer (P2, a new file) can take every free cluster. A failure
 * also names the line of the caller. */
#define others_can_use(clusters) others_can_use_at((clusters), __LINE__)
static void others_can_use_at(uint32_t clusters, int linea)
{
    static uint8_t datos[4u * BC];
    int antes = prueba_fallas;
    uint64_t e;

    CHECK_EQ(fs.vol[vol].reservado, 0);
    CHECK_EQ(free_bytes(vol), (uint64_t)clusters * BC);
    CHECK_EQ(abrir_p(P2, 2, "/disk/OTRO.TXT", NUEVO, RW, 0, NULL), OS_OK);
    CHECK_EQ(chunk(P2, 1, 2, datos, clusters * BC, clusters * BC, 0, &e), OS_OK);
    CHECK_EQ(e, (uint64_t)clusters * BC);
    files_cerrar(&fs, P2, hd(2));
    if (prueba_fallas != antes)
        printf("%s:%d: others_can_use failed for this caller\n", __FILE__, linea);
}

/* The reservation goes back on every path between chunks. */
static void unit_release(void)
{
    static uint8_t datos[2u * BC];
    static uint8_t datos3[3u * BC];
    uint64_t e;

    memset(datos, 'r', sizeof datos);
    /* The call of A on a new file: 2 * BC bytes in chunks of BC, 2 units;
     * after its first chunk one unit stays reserved. */
#define START()                                                                \
    do {                                                                       \
        unit_volume(2);                                                        \
        CHECK_EQ(abrir(1, "/disk/R.TXT", NUEVO, RW), OS_OK);                   \
        CHECK_EQ(chunk(P1, 0, 1, datos, BC, 2u * BC, 0, &e), OS_OK);           \
        CHECK_EQ(e, BC);                                                       \
        CHECK_EQ(fs.vol[vol].reservado, BC);                                   \
    } while (0)
    /* The last chunk. */
    START();
    CHECK_EQ(chunk(P1, 0, 1, datos, BC, 2u * BC, BC, &e), OS_OK);
    CHECK_EQ(fs.vol[vol].reservado, 0);
    cerrar(1);
    CONSISTENTE();
    /* An abandoned call: a new first chunk of the same slot (1 byte at 0,
     * an overwrite). */
    START();
    CHECK_EQ(mover(1, 0), OS_OK);
    CHECK_EQ(chunk(P1, 0, 1, datos, 1, 1, 0, &e), OS_OK);
    CHECK_EQ(e, 1);
    others_can_use(1);
    cerrar(1);
    CONSISTENTE();
    /* The end of the thread (xfer.drain). */
    START();
    files_drenar(&fs, os_procid_index(P1), 0);
    others_can_use(1);
    cerrar(1);
    CONSISTENTE();
    /* The end of the process. */
    START();
    files_fin_proceso(&fs, P1);
    others_can_use(1);
    CONSISTENTE();
    /* A failure of the PFS in libre, in a later chunk that needs more than
     * its reservation (the position moved). */
    START();
    CHECK_EQ(mover(1, 4u * BC), OS_OK);
    fail_libre = OS_IO_ERROR;
    CHECK_EQ(chunk(P1, 0, 1, datos, BC, 2u * BC, BC, &e), OS_IO_ERROR);
    fail_libre = OS_OK;
    others_can_use(1);
    cerrar(1);
    CONSISTENTE();
    /* A failure in libre at the first chunk reserves nothing. */
    unit_volume(2);
    CHECK_EQ(abrir(1, "/disk/R.TXT", NUEVO, RW), OS_OK);
    fail_libre = OS_IO_ERROR;
    CHECK_EQ(chunk(P1, 0, 1, datos, BC, 2u * BC, 0, &e), OS_IO_ERROR);
    fail_libre = OS_OK;
    others_can_use(2);
    cerrar(1);
    CONSISTENTE();
    /* A failure in crecer and one in escribir, at the middle chunk of a call
     * of 3 units: after it, one unit of the call was still reserved. */
    for (int paso = 0; paso < 2; paso++) {
        unit_volume(3);
        CHECK_EQ(abrir(1, "/disk/R.TXT", NUEVO, RW), OS_OK);
        CHECK_EQ(chunk(P1, 0, 1, datos3, BC, 3u * BC, 0, &e), OS_OK);
        CHECK_EQ(fs.vol[vol].reservado, 2u * BC);
        if (paso == 0) {
            fail_crecer = OS_IO_ERROR;
            fail_crecer_past = BC;
        } else {
            fail_escribir = OS_IO_ERROR;
        }
        CHECK_EQ(chunk(P1, 0, 1, datos3, BC, 3u * BC, BC, &e), OS_IO_ERROR);
        fail_crecer = OS_OK;
        fail_escribir = OS_OK;
        CHECK_EQ(fs.vol[vol].reservado, 0);
        /* crecer failed before taking the cluster; escribir after it. */
        others_can_use(paso == 0 ? 2u : 1u);
        cerrar(1);
        CONSISTENTE();
    }
    /* NO_MEMORY of the PFS after an admitted reservation (D-334, 14): the
     * first chunk answers OK with 0 bytes, a later one NO_MEMORY. */
    unit_volume(2);
    CHECK_EQ(abrir(1, "/disk/R.TXT", NUEVO, RW), OS_OK);
    fail_crecer = OS_NO_MEMORY;
    CHECK_EQ(chunk(P1, 0, 1, datos, BC, 2u * BC, 0, &e), OS_OK);
    CHECK_EQ(e, 0);
    fail_crecer = OS_OK;
    others_can_use(2);
    cerrar(1);
    CONSISTENTE();
    START();
    fail_crecer = OS_NO_MEMORY;
    fail_crecer_past = BC;
    CHECK_EQ(chunk(P1, 0, 1, datos, BC, 2u * BC, BC, &e), OS_NO_MEMORY);
    fail_crecer = OS_OK;
    others_can_use(1);
    cerrar(1);
    CONSISTENTE();
#undef START
}

/* No sum, rounding or product wraps (D-255, 1): what cannot be represented
 * does not fit, and nothing is reserved, grown or written. */
static void unit_overflow(void)
{
    static uint8_t datos[64];
    uint64_t e;
    uint32_t k;

    memset(datos, 'o', sizeof datos);
    unit_volume(2);
    CHECK_EQ(abrir(1, "/disk/O.TXT", NUEVO, RW), OS_OK);
    for (k = 0; k < FILES_MAX_ABIERTOS && !(fs.ab[k].usado && fs.ab[k].vol == vol); k++)
        ;
    CHECK(k < FILES_MAX_ABIERTOS);
    if (k >= FILES_MAX_ABIERTOS)
        return;
    crecer_calls = 0;   /* the open grew the new file to 0 bytes */
    /* A total near 2^64: the position plus the total wraps. */
    CHECK_EQ(chunk(P1, 0, 1, datos, 10, UINT64_MAX - 5u, 0, &e), OS_OK);
    CHECK_EQ(e, 0);
    CHECK_EQ(crecer_calls, 0);
    CHECK_EQ(fs.vol[vol].reservado, 0);
    /* A position near the maximum (set inside the LFS: a seek stops at
     * 2^63 - 1) plus a small total wraps too. */
    fs.ab[k].pos = UINT64_MAX - 3u;
    CHECK_EQ(chunk(P1, 0, 1, datos, 10, 10, 0, &e), OS_OK);
    CHECK_EQ(e, 0);
    CHECK_EQ(crecer_calls, 0);
    /* The sum fits, but the units of the end, times the cluster, do not. */
    fs.ab[k].pos = UINT64_MAX - 100u;
    libre_calls = 0;
    CHECK_EQ(chunk(P1, 0, 1, datos, 50, 50, 0, &e), OS_OK);
    CHECK_EQ(e, 0);
    CHECK_EQ(crecer_calls, 0);
    CHECK_EQ(libre_calls, 0);
    CHECK_EQ(fs.vol[vol].reservado, 0);
    /* The largest position that a seek gives: the space is far above the
     * free space, so nothing is written either. */
    CHECK_EQ(mover(1, INT64_MAX), OS_OK);
    CHECK_EQ(chunk(P1, 0, 1, datos, 1, 1, 0, &e), OS_OK);
    CHECK_EQ(e, 0);
    CHECK_EQ(crecer_calls, 0);
    CHECK_EQ(size_of("O       TXT"), 0);
    /* cbFile near 2^64 is refused (larger than the largest file). */
    CHECK_EQ(abrir_p(P1, 2, "/disk/O2.TXT", NUEVO, RW, UINT64_MAX, NULL), OS_NO_MEMORY);
    others_can_use(2);
    cerrar(1);
    CONSISTENTE();
    /* A later chunk whose end cannot be represented (Spec H10, H10e, section
     * 6, 2): the first chunk of a call of BC + 1 bytes takes one of the 2
     * reserved units; the position is then set near 2^64 (inside the LFS,
     * as above), so the end of the second chunk wraps. A later chunk
     * answers NO_MEMORY, as every lack of space in a later chunk (D-334, 14,
     * precision of 14 December 2026; lib/files/files.c); it writes nothing,
     * grows nothing, and the reservation goes back: another writer takes
     * every free cluster. */
    unit_volume(2);
    CHECK_EQ(abrir(1, "/disk/O3.TXT", NUEVO, RW), OS_OK);
    for (k = 0; k < FILES_MAX_ABIERTOS && !(fs.ab[k].usado && fs.ab[k].vol == vol); k++)
        ;
    CHECK(k < FILES_MAX_ABIERTOS);
    if (k >= FILES_MAX_ABIERTOS)
        return;
    CHECK_EQ(chunk(P1, 0, 1, datos, 1, BC + 1u, 0, &e), OS_OK);
    CHECK_EQ(e, 1);
    CHECK_EQ(fs.vol[vol].reservado, BC);
    fs.ab[k].pos = UINT64_MAX - 3u;
    crecer_calls = 0;
    CHECK_EQ(chunk(P1, 0, 1, datos, 10, BC + 1u, 1, &e), OS_NO_MEMORY);
    CHECK_EQ(e, 0);
    CHECK_EQ(crecer_calls, 0);
    CHECK_EQ(size_of("O3      TXT"), 1);
    others_can_use(1);
    cerrar(1);
    CONSISTENTE();
}

/* The volume ram: its unit is 1 byte, so the reservation counts bytes, as
 * before, and its sums do not wrap either. */
static void unit_ram(void)
{
    static uint8_t datos_ram[FILES_BLOQUES(10000u) * FILES_BLOQUE];
    static uint32_t sig[FILES_BLOQUES(10000u)];
    static struct files_ram rv;
    static uint8_t datos[4000];
    struct files_pfs rp;
    struct files_fs f2;
    uint32_t v = 0;
    os_objid_t obj;
    uint32_t der, acc;
    uint64_t e;

    memset(datos, 'm', sizeof datos);
    files_ram_init(&rv, 10000u, datos_ram, sig);
    files_ram_pfs(&rv, &rp);
    CHECK_EQ(rp.unit, 1);
    files_init(&f2, vigente, reserva, PIDS, RANURAS);
    CHECK_EQ(files_montar(&f2, "ram", 3, &rp, &v), OS_OK);
    CHECK_EQ(files_abrir(&f2, P1, hd(1), "/ram/A", 6, NUEVO, RW, 0, 0, &obj, &der, &acc), OS_OK);
    CHECK_EQ(files_abrir(&f2, P2, hd(1), "/ram/B", 6, NUEVO, RW, 0, 0, &obj, &der, &acc), OS_OK);
    /* A reserves 4000 bytes, its first chunk takes 1000. */
    CHECK_EQ(files_escribir(&f2, os_procid_index(P1), 0, hd(1), datos, 1000, 4000, 0, &e), OS_OK);
    CHECK_EQ(f2.vol[v].reservado, 3000);
    /* B: 6000 bytes are free (10000 - 1000 written - 3000 reserved): a call
     * of 6001 bytes does not fit, one of 6000 does. */
    CHECK_EQ(files_escribir(&f2, os_procid_index(P2), 0, hd(1), datos, 3000, 6001, 0, &e), OS_OK);
    CHECK_EQ(e, 0);
    CHECK_EQ(files_escribir(&f2, os_procid_index(P2), 0, hd(1), datos, 3000, 6000, 0, &e), OS_OK);
    CHECK_EQ(e, 3000);
    CHECK_EQ(files_escribir(&f2, os_procid_index(P2), 0, hd(1), datos, 3000, 6000, 3000, &e), OS_OK);
    CHECK_EQ(e, 3000);
    CHECK_EQ(files_escribir(&f2, os_procid_index(P1), 0, hd(1), datos, 3000, 4000, 1000, &e), OS_OK);
    CHECK_EQ(e, 3000);
    CHECK_EQ(f2.vol[v].reservado, 0);
    /* A total near 2^64 does not fit. */
    CHECK_EQ(files_escribir(&f2, os_procid_index(P1), 0, hd(1), datos, 10, UINT64_MAX, 0, &e), OS_OK);
    CHECK_EQ(e, 0);
    CHECK_EQ(f2.vol[v].reservado, 0);
    files_cerrar(&f2, P1, hd(1));
    files_cerrar(&f2, P2, hd(1));
    /* A unit of 0 is refused at the mount. */
    rp.unit = 0;
    CHECK_EQ(files_montar(&f2, "cero", 4, &rp, &v), OS_INVALID_ARGUMENT);
}

/*
 * BUG-021: a create that takes the end of the root (entry 4 of the template)
 * writes the end into the next entry first. A residual entry after the end
 * stays free after the create and after a remount, when the next entry is in
 * the same sector and when it is in the next one; a failure at each of the
 * two writes leaves the directory as it was and the checker clean.
 */
static void put_residue(uint32_t e)
{
    memcpy(dir(e, 0), "RESIDUO TXT", 11);
    *dir(e, 11) = 0x20;
}

static void end_mark_after_create(void)
{
    static const uint32_t residue_slot[] = {5, 16};   /* same sector as the end; next sector */
    char ruta[32];
    uint32_t i, k, n;

    for (k = 0; k < 2; k++) {
        preparar();
        for (i = 4; i < residue_slot[k] - 1u; i++) {   /* takes entries 4 to residue_slot - 2 */
            snprintf(ruta, sizeof ruta, "/disk/G%04u.TXT", i);
            CHECK_EQ(abrir(1, ruta, NUEVO, W), OS_OK);
            cerrar(1);
        }
        CHECK_EQ(*dir(residue_slot[k] - 1u, 0), 0);
        put_residue(residue_slot[k]);
        CHECK_EQ(abrir(1, "/disk/RESIDUO.TXT", ABRE, R), OS_NOT_FOUND);
        ram.escrituras = 0;
        CHECK_EQ(abrir(1, "/disk/NUEVO.TXT", NUEVO, W), OS_OK);
        cerrar(1);
        CHECK_EQ(ram.escrituras, 2);
        CHECK_EQ(entrada("NUEVO   TXT"), residue_slot[k] - 1u);
        CHECK_EQ(*dir(residue_slot[k], 0), 0);
        CHECK_EQ(abrir(1, "/disk/RESIDUO.TXT", ABRE, R), OS_NOT_FOUND);
        montar_en(FAT16_MODO_ESCRITURA);
        CHECK_EQ(abrir(1, "/disk/NUEVO.TXT", ABRE, R), OS_OK);
        cerrar(1);
        CHECK_EQ(abrir(1, "/disk/RESIDUO.TXT", ABRE, R), OS_NOT_FOUND);
        CONSISTENTE();
    }
    /* A failure at write n (1: the end mark; 2: the entry). */
    for (n = 1; n <= 2; n++) {
        preparar();
        put_residue(5);
        ram.falla_n = n;
        CHECK_EQ(abrir(1, "/disk/NUEVO.TXT", NUEVO, W), OS_IO_ERROR);
        ram.falla_n = 0;
        CHECK_EQ(*dir(4, 0), 0);   /* the end where it was */
        CHECK_EQ(*dir(5, 0), n == 1 ? 'R' : 0);
        CHECK(memcmp(dir(5, 1), "ESIDUO TXT", 10) == 0);
        CHECK(memcmp(ram.d + (uint64_t)FAT1 * BLQ_SECTOR, plantilla + (uint64_t)FAT1 * BLQ_SECTOR,
                     (size_t)(RAIZ - FAT1) * BLQ_SECTOR) == 0);
        CONSISTENTE();
        montar_en(FAT16_MODO_ESCRITURA);
        CHECK_EQ(abrir(1, "/disk/NUEVO.TXT", ABRE, R), OS_NOT_FOUND);
        CHECK_EQ(abrir(1, "/disk/RESIDUO.TXT", ABRE, R), OS_NOT_FOUND);
    }
    /* The last entry of the root (511) is the end: no next entry, one write. */
    preparar();
    for (i = 4; i < 511; i++) {
        snprintf(ruta, sizeof ruta, "/disk/G%04u.TXT", i);
        CHECK_EQ(abrir(1, ruta, NUEVO, W), OS_OK);
        cerrar(1);
    }
    ram.escrituras = 0;
    CHECK_EQ(abrir(1, "/disk/NUEVO.TXT", NUEVO, W), OS_OK);
    cerrar(1);
    CHECK_EQ(entrada("NUEVO   TXT"), 511);
    CHECK_EQ(ram.escrituras, 1);
    CONSISTENTE();
}

/* Edges that the cases above do not reach. */
static void bordes(void)
{
    uint64_t s, n;
    uint32_t id = 0, i, ceros = 1;

    /* The last cluster of the volume (CountofClusters + 1 = 64 111), the only free one. */
    reiniciar();
    for (i = 17; i < CLUSTERS + 1u; i++)
        fat_ambas(i, 0xFFF7);
    montar_en(FAT16_MODO_ESCRITURA);
    CHECK_EQ(free_bytes(vol), BC);
    CHECK_EQ(abrir(1, "/disk/ULTIMO.TXT", NUEVO, RW), OS_OK);
    CHECK_EQ(escribir(1, (const uint8_t *)"fin", 3, &s), OS_OK);
    CHECK_EQ(s, 3);
    CHECK_EQ(fat_de(FAT1, CLUSTERS + 1u), 0xFFFF);
    /* Within the cluster, with no cluster free: it takes no unit and works
     * (precision of D-255 of 24 December 2026; espacio, case c). */
    CHECK_EQ(escribir(1, (const uint8_t *)"mas", 3, &s), OS_OK);
    CHECK_EQ(s, 3);
    CHECK_EQ(leer_todo(1, &n), OS_OK);
    CHECK_EQ(n, 6);
    cerrar(1);
    CONSISTENTE();
    /* A chain that ends with 0xFFF8, the lowest end mark (p. 18), as another system may write. */
    preparar();
    fat_ambas(13, 0xFFF8);
    CHECK_EQ(abrir(1, "/disk/VARIOS.TXT", ABRE, RW), OS_OK);
    CHECK_EQ(mover(1, 22400), OS_OK);
    CHECK_EQ(escribir(1, (const uint8_t *)"z", 1, &s), OS_OK);
    CHECK_EQ(s, 1);
    cerrar(1);
    CONSISTENTE();
    /* The letters at both ends of a to z become upper case. */
    preparar();
    CHECK_EQ(abrir(1, "/disk/az09_.a_z", NUEVO, W), OS_OK);
    cerrar(1);
    CHECK(entrada("AZ09_   A_Z") < 512);
    CONSISTENTE();
    /* A file of 1 byte grown: the old bytes after it in its cluster become zero. */
    preparar();
    CHECK_EQ(abrir(1, "/disk/UNO.TXT", NUEVO, RW), OS_OK);
    CHECK_EQ(escribir(1, (const uint8_t *)"1", 1, &s), OS_OK);
    memset(cluster(17) + 1, 0x66, BC - 1u);
    CHECK_EQ(mover(1, 10), OS_OK);
    CHECK_EQ(escribir(1, (const uint8_t *)"2", 1, &s), OS_OK);
    for (i = 1; i < 10; i++)
        ceros &= cluster(17)[i] == 0;
    for (i = 11; i < BC; i++)
        ceros &= cluster(17)[i] == 0;
    CHECK(ceros);
    cerrar(1);
    /* An overwrite that does not grow: the byte at the size, in the written sector, becomes zero. */
    preparar();
    cluster(2)[40] = 0x77;
    cluster(2)[511] = 0x77;
    CHECK_EQ(abrir(1, "/disk/H9A.TXT", ABRE, RW), OS_OK);
    CHECK_EQ(escribir(1, (const uint8_t *)"O", 1, &s), OS_OK);
    CHECK_EQ(cluster(2)[0], 'O');
    CHECK_EQ(cluster(2)[39], plantilla[((uint64_t)DATOS) * BLQ_SECTOR + 39u]);
    CHECK_EQ(cluster(2)[40], 0);
    CHECK_EQ(cluster(2)[511], 0);
    cerrar(1);
    (void)id;
}

/*
 * Spec H10, H10e, section 6 (1): the bounds check of escribir and leer of the
 * PFS, called directly, not through the LFS. A range is valid if pos <= size
 * and n <= size - pos; pos + n is never computed, so it cannot wrap.
 */

/* The overflow cases run under a time limit: with a check that wraps, the
 * walk of escribir may never end. */
#define BOUNDS_SECONDS 10u

static const char *bounds_case;
static sigjmp_buf bounds_jump;

/* The time limit ends the call: the case counts as a failure and the test
 * goes on with the next one. */
static void bounds_timeout(int sig)
{
    (void)sig;
    siglongjmp(bounds_jump, 1);
}

/* Calls the PFS under the time limit; a call cut by it gives timed_out. */
static int timed_out;
#define UNDER_LIMIT(st, call)                                                  \
    do {                                                                       \
        timed_out = 0;                                                         \
        if (sigsetjmp(bounds_jump, 1) == 0) {                                  \
            alarm(BOUNDS_SECONDS);                                             \
            (st) = (call);                                                     \
            alarm(0);                                                          \
        } else {                                                               \
            timed_out = 1;                                                     \
            prueba_checks++;                                                   \
            prueba_fallas++;                                                   \
            printf("falla: límite de tiempo de %u s, caso %s\n", BOUNDS_SECONDS, bounds_case); \
        }                                                                      \
    } while (0)

/* The bytes of file id, read from the RAM disk through its chain in FAT1,
 * without the PFS. */
static void file_bytes(uint32_t id, uint8_t *out, uint32_t size)
{
    uint32_t c = first_cluster_of(id), done = 0;

    while (done < size && c >= 2u && c < 0xFFF8u) {
        uint32_t m = size - done < BC ? size - done : BC;

        memcpy(out + done, cluster(c), m);
        done += m;
        c = fat_de(FAT1, c);
    }
    CHECK_EQ(done, size);
}

/* Bytes in which the RAM disk differs from copy. */
static uint64_t bytes_changed(const uint8_t *copy)
{
    uint64_t k, n = 0;

    for (k = 0; k < (uint64_t)DISCO * BLQ_SECTOR; k++)
        n += ram.d[k] != copy[k];
    return n;
}

#define FILLER 0xA5u

/* A read of [pos, pos + n) refused with INTERNAL: no device access, and the
 * buffer keeps its filler. */
#define READ_REFUSED(id, pos, n) read_refused_at((id), (pos), (n), __LINE__)
static void read_refused_at(uint32_t id, uint64_t pos, uint32_t n, int line)
{
    static uint8_t buf[64u * 1024u];
    unsigned lect = ram.lecturas, esc = ram.escrituras;
    uint32_t i, filler = 1;
    int before = prueba_fallas;

    memset(buf, FILLER, sizeof buf);
    volatile enum os_status st = OS_INTERNAL;

    UNDER_LIMIT(st, pfs.leer(pfs.ctx, id, pos, buf, n));
    if (!timed_out)
        CHECK_EQ(st, OS_INTERNAL);
    CHECK_EQ(ram.lecturas, lect);
    CHECK_EQ(ram.escrituras, esc);
    for (i = 0; i < sizeof buf; i++)
        filler &= buf[i] == FILLER;
    CHECK(filler);
    if (prueba_fallas != before)
        printf("  (leer pos=%llu n=%u, línea %d)\n", (unsigned long long)pos, n, line);
}

/* A write of [pos, pos + n) refused with INTERNAL: no device access, and the
 * whole image equals copy. */
#define WRITE_REFUSED(id, pos, n, copy) write_refused_at((id), (pos), (n), (copy), __LINE__)
static void write_refused_at(uint32_t id, uint64_t pos, uint32_t n, const uint8_t *copy, int line)
{
    static uint8_t buf[64u * 1024u];
    unsigned lect = ram.lecturas, esc = ram.escrituras;
    int before = prueba_fallas;

    memset(buf, 0x5A, sizeof buf);
    volatile enum os_status st = OS_INTERNAL;

    UNDER_LIMIT(st, pfs.escribir(pfs.ctx, id, pos, buf, n));
    if (!timed_out)
        CHECK_EQ(st, OS_INTERNAL);
    CHECK_EQ(ram.lecturas, lect);
    CHECK_EQ(ram.escrituras, esc);
    CHECK(memcmp(ram.d, copy, (size_t)DISCO * BLQ_SECTOR) == 0);
    if (prueba_fallas != before)
        printf("  (escribir pos=%llu n=%u, línea %d)\n", (unsigned long long)pos, n, line);
}

/* A valid read gives the exact bytes of the file. */
static void read_valid(uint32_t id, uint64_t pos, uint32_t n, const uint8_t *ref)
{
    static uint8_t buf[64u * 1024u];
    int before = prueba_fallas;

    memset(buf, FILLER, sizeof buf);
    CHECK_EQ(pfs.leer(pfs.ctx, id, pos, buf, n), OS_OK);
    CHECK(memcmp(buf, ref + pos, n) == 0);
    CHECK_EQ(buf[n], FILLER);   /* nothing past n */
    if (prueba_fallas != before)
        printf("  (leer válido pos=%llu n=%u)\n", (unsigned long long)pos, n);
}

/* A valid write changes exactly the n bytes of the file at pos: each new byte
 * differs from the old one, so the disk differs from copy in n bytes, and
 * the file read back is the old content with the patch. copy and ref are
 * then brought up to date. */
static void write_valid(uint32_t id, uint64_t pos, uint32_t n, uint8_t *copy, uint8_t *ref, uint32_t size)
{
    static uint8_t buf[64u * 1024u], back[64u * 1024u];
    uint32_t i;
    int before = prueba_fallas;

    for (i = 0; i < n; i++)
        buf[i] = (uint8_t)~ref[pos + i];
    CHECK_EQ(pfs.escribir(pfs.ctx, id, pos, buf, n), OS_OK);
    CHECK_EQ(bytes_changed(copy), n);
    memcpy(ref + pos, buf, n);
    file_bytes(id, back, size);
    CHECK(memcmp(back, ref, size) == 0);
    memcpy(copy, ram.d, (size_t)DISCO * BLQ_SECTOR);
    if (prueba_fallas != before)
        printf("  (escribir válido pos=%llu n=%u)\n", (unsigned long long)pos, n);
}

static void pfs_bounds(void)
{
    static uint8_t ref[64u * 1024u], buf[16];
    uint8_t *copy = ASIGNADO((uint8_t *)malloc((size_t)DISCO * BLQ_SECTOR));
    uint32_t id = 0, empty = 0, size, filler = 1, i;
    uint64_t pos;
    unsigned esc;

    struct sigaction sa;

    memset(&sa, 0, sizeof sa);
    sa.sa_handler = bounds_timeout;   /* stays installed after each delivery */
    sigemptyset(&sa.sa_mask);
    setvbuf(stdout, NULL, _IOLBF, 0);
    CHECK_EQ(sigaction(SIGALRM, &sa, NULL), 0);
    preparar();
    CHECK_EQ(pfs.buscar(pfs.ctx, FILES_ROOT, "VARIOS.TXT", 10, &id, &found_attr), OS_OK);
    size = (uint32_t)pfs.tam(pfs.ctx, id);
    CHECK(size > BC + 10u && size >= 100u && size < sizeof ref);   /* more than one cluster */
    file_bytes(id, ref, size);
    memcpy(copy, ram.d, (size_t)DISCO * BLQ_SECTOR);
    ram.lecturas = ram.escrituras = 0;

    /* Overflow: the sum wraps to 0 and to 100. First, so that a check that
     * wraps is seen before anything else changes the disk. */
    bounds_case = "leer 2^64 - 1 y 1";
    READ_REFUSED(id, UINT64_MAX, 1);
    bounds_case = "leer 2^64 - 100 y 200";
    READ_REFUSED(id, UINT64_MAX - 99u, 200);
    bounds_case = "escribir 2^64 - 1 y 1";
    WRITE_REFUSED(id, UINT64_MAX, 1, copy);
    bounds_case = "escribir 2^64 - 100 y 200";
    WRITE_REFUSED(id, UINT64_MAX - 99u, 200, copy);

    /* Past the end. */
    bounds_case = "fuera";
    READ_REFUSED(id, size, 1);
    READ_REFUSED(id, size - 1u, 2);
    READ_REFUSED(id, 0, size + 1u);
    WRITE_REFUSED(id, size, 1, copy);
    WRITE_REFUSED(id, size - 1u, 2, copy);
    WRITE_REFUSED(id, 0, size + 1u, copy);

    /* Length 0, write: OK from 0 to size, INTERNAL at size + 1; never a write. */
    esc = ram.escrituras;
    for (pos = 0; pos <= size; pos++) {
        enum os_status st = pfs.escribir(pfs.ctx, id, pos, buf, 0);

        if (st != OS_OK) {
            CHECK_EQ(st, OS_OK);
            printf("  (escribir pos=%llu n=0)\n", (unsigned long long)pos);
        }
    }
    CHECK_EQ(ram.escrituras, esc);
    CHECK(memcmp(ram.d, copy, (size_t)DISCO * BLQ_SECTOR) == 0);
    WRITE_REFUSED(id, (uint64_t)size + 1u, 0, copy);

    /* Length 0, read: OK at any pos, nothing copied. */
    {
        static const uint64_t any[] = {0, 1, BC, 0, 0, 0, UINT64_MAX - 99u, UINT64_MAX};
        uint64_t p[8];

        memcpy(p, any, sizeof p);
        p[3] = size;
        p[4] = (uint64_t)size + 1u;
        p[5] = (uint64_t)size + 1000000u;
        for (i = 0; i < 8u; i++) {
            memset(buf, FILLER, sizeof buf);
            CHECK_EQ(pfs.leer(pfs.ctx, id, p[i], buf, 0), OS_OK);
            for (unsigned k = 0; k < sizeof buf; k++)
                filler &= buf[k] == FILLER;
        }
        CHECK(filler);
    }

    /* Valid limits: the whole file, the last byte, and a range over the border
     * of the first two clusters. */
    read_valid(id, 0, size, ref);
    read_valid(id, size - 1u, 1, ref);
    read_valid(id, BC - 10u, 20, ref);
    write_valid(id, BC - 10u, 20, copy, ref, size);
    write_valid(id, size - 1u, 1, copy, ref, size);
    write_valid(id, 0, size, copy, ref, size);
    read_valid(id, 0, size, ref);
    CONSISTENTE();

    /* Empty file: 0 and 0 OK, 0 and 1 INTERNAL, for both. */
    CHECK_EQ(pfs.crear(pfs.ctx, FILES_ROOT, "VACIO.TXT", 9, 0, &empty), OS_OK);
    CHECK_EQ(pfs.tam(pfs.ctx, empty), 0);
    memcpy(copy, ram.d, (size_t)DISCO * BLQ_SECTOR);
    esc = ram.escrituras;
    CHECK_EQ(pfs.escribir(pfs.ctx, empty, 0, buf, 0), OS_OK);
    CHECK_EQ(ram.escrituras, esc);
    CHECK(memcmp(ram.d, copy, (size_t)DISCO * BLQ_SECTOR) == 0);
    CHECK_EQ(pfs.leer(pfs.ctx, empty, 0, buf, 0), OS_OK);
    bounds_case = "vacío";
    WRITE_REFUSED(empty, 0, 1, copy);
    READ_REFUSED(empty, 0, 1);
    CONSISTENTE();
    free(copy);
    sa.sa_handler = SIG_DFL;
    sigaction(SIGALRM, &sa, NULL);
}

int main(void)
{
    leer_plantilla();
    pfs_bounds();
    modo_lectura();
    modo_escritura();
    caso_a();
    caso_b();
    caso_d();
    caso_e();
    nombres();
    raiz_llena();
    hueco();
    orden();
    fallas();
    copias_distintas();
    corrupto();
    espacio();
    primer_trozo_sin_clusteres();
    deshacer();
    bordes();
    end_mark_after_create();
    free_space_read_failure();
    free_space_read_failure_later();
    unit_arcaos();
    unit_limits();
    unit_two_writers();
    unit_same_file();
    unit_release();
    unit_overflow();
    unit_ram();
    printf("fat16 escritura: %d comprobaciones, %d fallas\n", prueba_checks, prueba_fallas);
    free(plantilla);
    free(ram.d);
    return prueba_fallas == 0 ? 0 : 1;
}
