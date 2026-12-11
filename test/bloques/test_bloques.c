/*
 * Host tests of lib/bloques (Spec H9, «H9a», R2; D-320, D-322, D-331): the
 * range check of the contract (n = 0, last sector, one too many, overflow of
 * lba + n), the MBR of the template of test/fixtures/h9/plantilla/ (accepted)
 * and one mutation per rule of D-331 (5), the limits of the view of the
 * partition, that no write reaches sectors 0 to 62, and that results and
 * diagnostic records come through the view unchanged. escribir is durable
 * (D-323, D-331 precision of 11 December 2026): the view forwards a failure
 * of escribir as is, even when the data reached the disk before it, and adds
 * no vaciar of its own.
 *
 * The disk is in RAM: it counts the requests it sees, records every request
 * that touches track 0 and can inject BLQ_ERROR_DISPOSITIVO and BLQ_LIMITE,
 * in escribir also after copying the data, as a backend whose flush before
 * answering fails would.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bloques.h"
#include "particion.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

/* Directory of the template; the Makefile passes the absolute path. */
#ifndef PLANTILLA
#define PLANTILLA "test/fixtures/h9/plantilla"
#endif

/* Facts of the template (test/fixtures/h9/plantilla/, H9a R1). */
#define DISCO 257040u
#define INICIO 63u
#define PART 256977u

/* ---- disk in RAM */

struct ram {
    uint8_t *d;
    uint64_t sectores;
    unsigned lecturas, escrituras, vaciados, infos;
    unsigned pista0;          /* write requests that touch sector 0 to 62 */
    int sucio;                /* a write reached the data since the last reset */
    uint64_t ultimo_lba;
    uint32_t ultimo_n;
    uint32_t falla_op;        /* BLQ_OP_* that fails, or 0 */
    enum blq_resultado falla; /* BLQ_ERROR_DISPOSITIVO or BLQ_LIMITE */
    int falla_tras_copiar;    /* escribir copies the data before it fails */
};

static struct ram ram;
static uint8_t *plantilla; /* the reconstructed template, DISCO sectors */

/* The record a failing device leaves: every field recognizable. */
static void diag_inyectado(struct blq_diagnostico *d, uint32_t op, uint64_t lba, uint32_t n)
{
    blq_diagnosticar(d, ram.falla, op, lba, n, BLQ_FASE_DISPOSITIVO + 7, 0x51, 0x04, 1);
}

static void ram_info(void *ctx, struct blq_info *info)
{
    struct ram *r = ctx;
    r->infos++;
    info->sectores = r->sectores;
    info->bytes = BLQ_SECTOR;
}

static enum blq_resultado ram_leer(void *ctx, uint64_t lba, uint32_t n, uint8_t *buf,
                                   struct blq_diagnostico *diag)
{
    struct ram *r = ctx;
    r->lecturas++;
    r->ultimo_lba = lba;
    r->ultimo_n = n;
    if (r->falla_op == BLQ_OP_LEER) {
        diag_inyectado(diag, BLQ_OP_LEER, lba, n);
        return r->falla;
    }
    enum blq_resultado res = blq_rango(r->sectores, BLQ_OP_LEER, lba, n, diag);
    if (res == BLQ_OK) {
        memcpy(buf, r->d + lba * BLQ_SECTOR, (size_t)n * BLQ_SECTOR);
    }
    return res;
}

static enum blq_resultado ram_escribir(void *ctx, uint64_t lba, uint32_t n, const uint8_t *buf,
                                       struct blq_diagnostico *diag)
{
    struct ram *r = ctx;
    r->escrituras++;
    r->ultimo_lba = lba;
    r->ultimo_n = n;
    if (lba <= BLQ_PISTA0_ULTIMO) {
        r->pista0++;
    }
    if (r->falla_op == BLQ_OP_ESCRIBIR && !r->falla_tras_copiar) {
        diag_inyectado(diag, BLQ_OP_ESCRIBIR, lba, n);
        return r->falla;
    }
    enum blq_resultado res = blq_rango(r->sectores, BLQ_OP_ESCRIBIR, lba, n, diag);
    if (res == BLQ_OK) {
        memcpy(r->d + lba * BLQ_SECTOR, buf, (size_t)n * BLQ_SECTOR);
        r->sucio = 1;
        if (r->falla_op == BLQ_OP_ESCRIBIR) {
            /* The data are in the cache, but the flush before answering failed. */
            diag_inyectado(diag, BLQ_OP_ESCRIBIR, lba, n);
            return r->falla;
        }
    }
    return res;
}

static enum blq_resultado ram_vaciar(void *ctx, struct blq_diagnostico *diag)
{
    struct ram *r = ctx;
    r->vaciados++;
    if (r->falla_op == BLQ_OP_VACIAR) {
        diag_inyectado(diag, BLQ_OP_VACIAR, 0, 0);
        return r->falla;
    }
    return BLQ_OK;
}

static const struct blq_dispositivo disco = {&ram, ram_info, ram_leer, ram_escribir, ram_vaciar};

/* Reconstructs the template from indice.txt and sectores.bin. */
static void leer_plantilla(void)
{
    char ruta[1024];
    plantilla = ASIGNADO((uint8_t *)calloc(DISCO, BLQ_SECTOR));
    snprintf(ruta, sizeof ruta, "%s/indice.txt", PLANTILLA);
    FILE *idx = fopen(ruta, "r");
    snprintf(ruta, sizeof ruta, "%s/sectores.bin", PLANTILLA);
    FILE *bin = fopen(ruta, "rb");
    if (idx == NULL || bin == NULL) {
        fprintf(stderr, "no se pudo abrir la plantilla en %s\n", PLANTILLA);
        exit(2);
    }
    char linea[256];
    unsigned long long total = 0;
    while (fgets(linea, sizeof linea, idx) != NULL) {
        unsigned long long a, n;
        if (linea[0] == '#') {
            continue;
        }
        if (sscanf(linea, "sectores %llu", &total) == 1) {
            continue;
        }
        if (sscanf(linea, "%llu %llu", &a, &n) == 2) {
            if (total != DISCO || a + n > DISCO ||
                fread(plantilla + a * BLQ_SECTOR, BLQ_SECTOR, n, bin) != n) {
                fprintf(stderr, "plantilla inválida\n");
                exit(2);
            }
        }
    }
    fclose(idx);
    fclose(bin);
}

/* The disk with the template, no injected failure and counters at zero. The
 * tests change sector 0 directly; only a write through the disk changes
 * more, and then the whole disk is restored. */
static void reiniciar(void)
{
    if (ram.d == NULL) {
        ram.d = ASIGNADO((uint8_t *)malloc((size_t)DISCO * BLQ_SECTOR));
        ram.sucio = 1;
    }
    memcpy(ram.d, plantilla, ram.sucio ? (size_t)DISCO * BLQ_SECTOR : BLQ_SECTOR);
    ram.sucio = 0;
    ram.sectores = DISCO;
    ram.lecturas = ram.escrituras = ram.vaciados = ram.infos = ram.pista0 = 0;
    ram.ultimo_lba = 0;
    ram.ultimo_n = 0;
    ram.falla_op = 0;
    ram.falla = BLQ_OK;
    ram.falla_tras_copiar = 0;
}

static void poner32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static uint8_t *entrada(unsigned k)
{
    return ram.d + BLQ_MBR_TABLA + k * BLQ_MBR_ENTRADA;
}

static struct blq_particion part;
static struct blq_mbr_entrada ent;
static struct blq_diagnostico diag;

static enum blq_mbr abrir(void)
{
    memset(&ent, 0xEE, sizeof ent);
    memset(&diag, 0xEE, sizeof diag);
    return blq_particion_abrir(&part, &disco, &ent, &diag);
}

/* Opening reads sector 0 once and never writes. */
static void solo_leyo_el_mbr(void)
{
    CHECK_EQ(ram.lecturas, 1);
    CHECK_EQ(ram.ultimo_lba, 0);
    CHECK_EQ(ram.ultimo_n, 1);
    CHECK_EQ(ram.escrituras, 0);
}

static int diag_igual(const struct blq_diagnostico *d, uint32_t res, uint32_t op, uint64_t lba, uint32_t n,
                      uint32_t fase, uint32_t estado, uint32_t error, uint32_t hay)
{
    return d->resultado == res && d->operacion == op && d->lba == lba && d->n == n && d->fase == fase &&
           d->estado == estado && d->error == error && d->hay_error == hay;
}

/* ---- contract */

static void rango_del_contrato(void)
{
    struct blq_diagnostico d;
    CHECK_EQ(blq_rango(10, BLQ_OP_LEER, 0, 1, &d), BLQ_OK);
    CHECK_EQ(blq_rango(10, BLQ_OP_LEER, 0, 10, &d), BLQ_OK);
    CHECK_EQ(blq_rango(10, BLQ_OP_LEER, 9, 1, &d), BLQ_OK);
    CHECK_EQ(blq_rango(10, BLQ_OP_LEER, 9, 2, &d), BLQ_FUERA_DE_RANGO);
    CHECK_EQ(blq_rango(10, BLQ_OP_LEER, 10, 1, &d), BLQ_FUERA_DE_RANGO);
    CHECK_EQ(blq_rango(10, BLQ_OP_LEER, 0, 11, &d), BLQ_FUERA_DE_RANGO);
    CHECK_EQ(blq_rango(10, BLQ_OP_LEER, 0, 0, &d), BLQ_FUERA_DE_RANGO);
    CHECK_EQ(blq_rango(10, BLQ_OP_LEER, 5, 0, &d), BLQ_FUERA_DE_RANGO);
    CHECK_EQ(blq_rango(0, BLQ_OP_LEER, 0, 1, &d), BLQ_FUERA_DE_RANGO);
    /* lba + n overflows 64 bits: refused, never wrapped into range. */
    CHECK_EQ(blq_rango(10, BLQ_OP_LEER, UINT64_MAX, 1, &d), BLQ_FUERA_DE_RANGO);
    CHECK_EQ(blq_rango(10, BLQ_OP_LEER, UINT64_MAX - 2, 5, &d), BLQ_FUERA_DE_RANGO);
    CHECK_EQ(blq_rango(UINT64_MAX, BLQ_OP_LEER, UINT64_MAX - 1, 1, &d), BLQ_OK);
    CHECK_EQ(blq_rango(UINT64_MAX, BLQ_OP_LEER, UINT64_MAX - 1, 2, &d), BLQ_FUERA_DE_RANGO);
    CHECK_EQ(blq_rango(UINT64_MAX, BLQ_OP_LEER, UINT64_MAX - UINT32_MAX, UINT32_MAX, &d), BLQ_OK);
    CHECK_EQ(blq_rango(UINT64_MAX, BLQ_OP_LEER, UINT64_MAX - UINT32_MAX + 1, UINT32_MAX, &d),
             BLQ_FUERA_DE_RANGO);
    /* The contract does not limit n. */
    CHECK_EQ(blq_rango(UINT64_MAX, BLQ_OP_LEER, 0, UINT32_MAX, &d), BLQ_OK);
    /* The record of a refusal. */
    memset(&d, 0xEE, sizeof d);
    CHECK_EQ(blq_rango(10, BLQ_OP_ESCRIBIR, 9, 2, &d), BLQ_FUERA_DE_RANGO);
    CHECK(diag_igual(&d, BLQ_FUERA_DE_RANGO, BLQ_OP_ESCRIBIR, 9, 2, BLQ_FASE_RANGO, 0, 0, 0));
}

static void registro_de_diagnostico(void)
{
    struct blq_diagnostico d;
    blq_diagnosticar(&d, BLQ_LIMITE, BLQ_OP_VACIAR, 0x123456789ull, 77, BLQ_FASE_DISPOSITIVO + 3, 0xD0, 0x10, 1);
    CHECK(diag_igual(&d, BLQ_LIMITE, BLQ_OP_VACIAR, 0x123456789ull, 77, BLQ_FASE_DISPOSITIVO + 3, 0xD0, 0x10, 1));
}

/* ---- MBR */

static void mbr_de_la_plantilla(void)
{
    reiniciar();
    CHECK_EQ(abrir(), BLQ_MBR_OK);
    solo_leyo_el_mbr();
    CHECK_EQ(ent.estado, 0x80);
    CHECK_EQ(ent.tipo, 0x06);
    CHECK_EQ(ent.chs_inicio[0], 0x01);
    CHECK_EQ(ent.chs_inicio[1], 0x01);
    CHECK_EQ(ent.chs_inicio[2], 0x00);
    CHECK_EQ(ent.chs_fin[0], 0x0F);
    CHECK_EQ(ent.chs_fin[1], 0x3F);
    CHECK_EQ(ent.chs_fin[2], 0xFE);
    CHECK_EQ(ent.lba_inicio, INICIO);
    CHECK_EQ(ent.sectores, PART);
    CHECK_EQ(part.inicio, INICIO);
    CHECK_EQ(part.sectores, PART);
    struct blq_info info;
    part.vista.info(part.vista.ctx, &info);
    CHECK_EQ(info.sectores, PART);
    CHECK_EQ(info.bytes, BLQ_SECTOR);
}

/* Mutates sector 0 of the template and expects motivo; the open reads only
 * sector 0, never writes, and the entry is recorded. */
static void mutacion(enum blq_mbr motivo, unsigned pos, uint8_t valor)
{
    reiniciar();
    ram.d[pos] = valor;
    CHECK_EQ(abrir(), motivo);
    solo_leyo_el_mbr();
    CHECK_EQ(ent.tipo, ram.d[BLQ_MBR_TABLA + 4]);
    CHECK_EQ(ent.estado, ram.d[BLQ_MBR_TABLA]);
}

static void regla1_firma(void)
{
    mutacion(BLQ_MBR_FIRMA_INVALIDA, 510, 0x54);
    mutacion(BLQ_MBR_FIRMA_INVALIDA, 510, 0x00);
    mutacion(BLQ_MBR_FIRMA_INVALIDA, 511, 0xAB);
    mutacion(BLQ_MBR_FIRMA_INVALIDA, 511, 0x00);
    reiniciar();
    ram.d[510] = 0xAA;
    ram.d[511] = 0x55;
    CHECK_EQ(abrir(), BLQ_MBR_FIRMA_INVALIDA);
    /* The signature is checked first: also with entry 0 empty. */
    reiniciar();
    memset(entrada(0), 0, BLQ_MBR_ENTRADA);
    ram.d[511] = 0;
    CHECK_EQ(abrir(), BLQ_MBR_FIRMA_INVALIDA);
}

static void regla2_entrada0_vacia(void)
{
    reiniciar();
    memset(entrada(0), 0, BLQ_MBR_ENTRADA);
    CHECK_EQ(abrir(), BLQ_MBR_ENTRADA0_VACIA);
    solo_leyo_el_mbr();
    CHECK_EQ(ent.sectores, 0);
    /* A single byte other than zero makes the entry non-empty. */
    for (unsigned i = 0; i < BLQ_MBR_ENTRADA; i++) {
        reiniciar();
        memset(entrada(0), 0, BLQ_MBR_ENTRADA);
        entrada(0)[i] = 1;
        CHECK(abrir() != BLQ_MBR_ENTRADA0_VACIA);
    }
}

static void regla2_tipo(void)
{
    static const uint8_t otros[] = {0x00, 0x01, 0x04, 0x05, 0x07, 0x0B, 0x0C, 0x0E, 0x16, 0x35, 0x86, 0xFF};
    for (unsigned i = 0; i < sizeof otros; i++) {
        mutacion(BLQ_MBR_TIPO, BLQ_MBR_TABLA + 4, otros[i]);
    }
}

static void regla2_entradas_extra(void)
{
    for (unsigned k = 1; k < 4; k++) {
        for (unsigned i = 0; i < BLQ_MBR_ENTRADA; i++) {
            mutacion(BLQ_MBR_ENTRADAS_EXTRA, BLQ_MBR_TABLA + k * BLQ_MBR_ENTRADA + i, 0x01);
        }
        /* A copy of entry 0 in entry k. */
        reiniciar();
        memcpy(entrada(k), entrada(0), BLQ_MBR_ENTRADA);
        CHECK_EQ(abrir(), BLQ_MBR_ENTRADAS_EXTRA);
    }
}

static void con_inicio(uint32_t inicio, uint32_t sectores, enum blq_mbr motivo)
{
    reiniciar();
    poner32(entrada(0) + 8, inicio);
    poner32(entrada(0) + 12, sectores);
    CHECK_EQ(abrir(), motivo);
    solo_leyo_el_mbr();
    CHECK_EQ(ent.lba_inicio, inicio);
    CHECK_EQ(ent.sectores, sectores);
}

static void regla3_pista0(void)
{
    con_inicio(0, PART, BLQ_MBR_PISTA0);
    con_inicio(1, PART, BLQ_MBR_PISTA0);
    con_inicio(61, PART, BLQ_MBR_PISTA0);
    con_inicio(62, PART, BLQ_MBR_PISTA0);
    con_inicio(63, PART, BLQ_MBR_OK);
    con_inicio(64, PART - 1, BLQ_MBR_OK);
    CHECK_EQ(part.inicio, 64);
}

static void regla4_sin_sectores(void)
{
    con_inicio(INICIO, 0, BLQ_MBR_SIN_SECTORES);
    con_inicio(DISCO, 0, BLQ_MBR_SIN_SECTORES);
}

static void regla4_fin(void)
{
    con_inicio(INICIO, PART, BLQ_MBR_OK);           /* ends exactly at the last sector */
    con_inicio(INICIO, PART + 1, BLQ_MBR_FIN_FUERA);
    con_inicio(INICIO + 1, PART, BLQ_MBR_FIN_FUERA);
    con_inicio(DISCO - 1, 1, BLQ_MBR_OK);
    con_inicio(DISCO, 1, BLQ_MBR_FIN_FUERA);
    con_inicio(UINT32_MAX, UINT32_MAX, BLQ_MBR_FIN_FUERA); /* the sum needs 33 bits */
    con_inicio(INICIO, UINT32_MAX, BLQ_MBR_FIN_FUERA);
    /* The end is compared with the size the device reports. */
    reiniciar();
    ram.sectores = DISCO - 1;
    CHECK_EQ(abrir(), BLQ_MBR_FIN_FUERA);
    CHECK_EQ(ram.infos, 1);
    /* A device large enough for the 33-bit end accepts it. */
    reiniciar();
    ram.sectores = (uint64_t)UINT32_MAX * 2;
    poner32(entrada(0) + 8, UINT32_MAX);
    poner32(entrada(0) + 12, UINT32_MAX);
    CHECK_EQ(abrir(), BLQ_MBR_OK);
    CHECK_EQ(part.inicio, UINT32_MAX);
    CHECK_EQ(part.sectores, UINT32_MAX);
    ram.sectores = (uint64_t)UINT32_MAX * 2 - 1;
    CHECK_EQ(abrir(), BLQ_MBR_FIN_FUERA);
}

static void regla5_chs_y_marca_ignorados(void)
{
    static const uint8_t estados[] = {0x00, 0x01, 0x7F, 0xFF};
    for (unsigned i = 0; i < sizeof estados; i++) {
        mutacion(BLQ_MBR_OK, BLQ_MBR_TABLA, estados[i]);
    }
    reiniciar();
    memset(entrada(0) + 1, 0xFF, 3);
    memset(entrada(0) + 5, 0x00, 3);
    CHECK_EQ(abrir(), BLQ_MBR_OK);
    CHECK_EQ(ent.chs_inicio[0], 0xFF);
    CHECK_EQ(ent.chs_fin[2], 0x00);
    /* The code area of sector 0 is not looked at. */
    reiniciar();
    memset(ram.d, 0xCC, BLQ_MBR_TABLA);
    CHECK_EQ(abrir(), BLQ_MBR_OK);
}

static void error_al_leer_el_mbr(void)
{
    static const enum blq_resultado fallas[] = {BLQ_ERROR_DISPOSITIVO, BLQ_LIMITE};
    for (unsigned i = 0; i < 2; i++) {
        reiniciar();
        ram.falla_op = BLQ_OP_LEER;
        ram.falla = fallas[i];
        CHECK_EQ(abrir(), BLQ_MBR_ERROR_DISPOSITIVO);
        CHECK(diag_igual(&diag, fallas[i], BLQ_OP_LEER, 0, 1, BLQ_FASE_DISPOSITIVO + 7, 0x51, 0x04, 1));
        CHECK_EQ(ram.escrituras, 0);
        CHECK_EQ(ram.infos, 0);
    }
    /* A device without sectors refuses the read of sector 0. */
    reiniciar();
    ram.sectores = 0;
    CHECK_EQ(abrir(), BLQ_MBR_ERROR_DISPOSITIVO);
    CHECK(diag_igual(&diag, BLQ_FUERA_DE_RANGO, BLQ_OP_LEER, 0, 1, BLQ_FASE_RANGO, 0, 0, 0));
}

/* ---- view of the partition */

static uint8_t buf[4096 * BLQ_SECTOR];

static void abrir_plantilla(void)
{
    reiniciar();
    CHECK_EQ(abrir(), BLQ_MBR_OK);
    ram.lecturas = 0;
}

/* An access inside the partition reaches the disk at inicio + lba. */
static void dentro(uint32_t op, uint64_t lba, uint32_t n)
{
    struct blq_diagnostico d;
    unsigned antes = ram.lecturas + ram.escrituras;
    enum blq_resultado r = op == BLQ_OP_LEER ? part.vista.leer(part.vista.ctx, lba, n, buf, &d)
                                             : part.vista.escribir(part.vista.ctx, lba, n, buf, &d);
    CHECK_EQ(r, BLQ_OK);
    CHECK_EQ(ram.lecturas + ram.escrituras, antes + 1);
    CHECK_EQ(ram.ultimo_lba, INICIO + lba);
    CHECK_EQ(ram.ultimo_n, n);
}

/* An access outside the partition is refused before the disk, with its record. */
static void fuera(uint32_t op, uint64_t lba, uint32_t n)
{
    struct blq_diagnostico d;
    unsigned antes = ram.lecturas + ram.escrituras;
    memset(&d, 0xEE, sizeof d);
    enum blq_resultado r = op == BLQ_OP_LEER ? part.vista.leer(part.vista.ctx, lba, n, buf, &d)
                                             : part.vista.escribir(part.vista.ctx, lba, n, buf, &d);
    CHECK_EQ(r, BLQ_FUERA_DE_RANGO);
    CHECK_EQ(ram.lecturas + ram.escrituras, antes);
    CHECK(diag_igual(&d, BLQ_FUERA_DE_RANGO, op, lba, n, BLQ_FASE_RANGO, 0, 0, 0));
}

static void limites_de_la_vista(void)
{
    abrir_plantilla();
    for (uint32_t op = BLQ_OP_LEER; op <= BLQ_OP_ESCRIBIR; op++) {
        dentro(op, 0, 1);
        dentro(op, PART - 1, 1);
        dentro(op, PART - 4096, 4096);
        dentro(op, 0, 4096);
        fuera(op, PART - 1, 2);
        fuera(op, PART, 1);
        fuera(op, PART + INICIO, 1);
        fuera(op, 0, 0);
        fuera(op, PART - 1, 0);
        fuera(op, 0, PART + 1);
        fuera(op, UINT64_MAX, 1);
        fuera(op, UINT64_MAX - 1, 3);
        fuera(op, UINT64_MAX - INICIO + 1, 1); /* inicio + lba would wrap to track 0 */
        fuera(op, 1, UINT32_MAX);
    }
    CHECK_EQ(ram.pista0, 0);
}

static void datos_a_traves_de_la_vista(void)
{
    struct blq_diagnostico d;
    abrir_plantilla();
    for (unsigned i = 0; i < 2 * BLQ_SECTOR; i++) {
        buf[i] = (uint8_t)(i * 7 + 3);
    }
    CHECK_EQ(part.vista.escribir(part.vista.ctx, 0, 1, buf, &d), BLQ_OK);
    CHECK_EQ(part.vista.escribir(part.vista.ctx, PART - 1, 1, buf + BLQ_SECTOR, &d), BLQ_OK);
    CHECK(memcmp(ram.d + INICIO * BLQ_SECTOR, buf, BLQ_SECTOR) == 0);
    CHECK(memcmp(ram.d + (uint64_t)(DISCO - 1) * BLQ_SECTOR, buf + BLQ_SECTOR, BLQ_SECTOR) == 0);
    /* Track 0 is unchanged. */
    CHECK(memcmp(ram.d, plantilla, (size_t)(INICIO)*BLQ_SECTOR) == 0);
    memset(buf, 0, 2 * BLQ_SECTOR);
    CHECK_EQ(part.vista.leer(part.vista.ctx, 0, 1, buf, &d), BLQ_OK);
    CHECK_EQ(part.vista.leer(part.vista.ctx, PART - 1, 1, buf + BLQ_SECTOR, &d), BLQ_OK);
    for (unsigned i = 0; i < 2 * BLQ_SECTOR; i++) {
        if (buf[i] != (uint8_t)(i * 7 + 3)) {
            CHECK(0);
            break;
        }
    }
}

/* No request through the view, in range or not, writes sector 0 to 62. */
static void sin_escrituras_en_la_pista0(void)
{
    static const uint64_t lbas[] = {0, 1, 62, 63, PART - 2, PART - 1, PART, PART + 1,
                                    UINT64_MAX - INICIO, UINT64_MAX - INICIO + 1, UINT64_MAX - 1, UINT64_MAX};
    static const uint32_t ns[] = {0, 1, 2, 63, 64, PART - 1, PART, PART + 1, UINT32_MAX};
    struct blq_diagnostico d;
    abrir_plantilla();
    for (unsigned i = 0; i < sizeof lbas / sizeof lbas[0]; i++) {
        for (unsigned j = 0; j < sizeof ns / sizeof ns[0]; j++) {
            /* buf holds 4096 sectors: a larger request that fits in the
             * partition would read past it, so only those are skipped. */
            if (ns[j] > 4096 && lbas[i] < PART && ns[j] <= PART - lbas[i]) {
                continue;
            }
            (void)part.vista.escribir(part.vista.ctx, lbas[i], ns[j], buf, &d);
        }
    }
    CHECK_EQ(ram.pista0, 0);
    CHECK(memcmp(ram.d, plantilla, (size_t)(INICIO)*BLQ_SECTOR) == 0);
}

static void propagacion_de_resultados(void)
{
    static const enum blq_resultado fallas[] = {BLQ_ERROR_DISPOSITIVO, BLQ_LIMITE};
    struct blq_diagnostico d;
    for (unsigned i = 0; i < 2; i++) {
        abrir_plantilla();
        ram.falla = fallas[i];

        ram.falla_op = BLQ_OP_LEER;
        memset(&d, 0xEE, sizeof d);
        CHECK_EQ(part.vista.leer(part.vista.ctx, 5, 3, buf, &d), fallas[i]);
        CHECK(diag_igual(&d, fallas[i], BLQ_OP_LEER, INICIO + 5, 3, BLQ_FASE_DISPOSITIVO + 7, 0x51, 0x04, 1));

        ram.falla_op = BLQ_OP_ESCRIBIR;
        memset(&d, 0xEE, sizeof d);
        CHECK_EQ(part.vista.escribir(part.vista.ctx, PART - 1, 1, buf, &d), fallas[i]);
        CHECK(diag_igual(&d, fallas[i], BLQ_OP_ESCRIBIR, DISCO - 1, 1, BLQ_FASE_DISPOSITIVO + 7, 0x51, 0x04,
                         1));

        ram.falla_op = BLQ_OP_VACIAR;
        memset(&d, 0xEE, sizeof d);
        CHECK_EQ(part.vista.vaciar(part.vista.ctx, &d), fallas[i]);
        CHECK(diag_igual(&d, fallas[i], BLQ_OP_VACIAR, 0, 0, BLQ_FASE_DISPOSITIVO + 7, 0x51, 0x04, 1));
        CHECK_EQ(ram.vaciados, 1);
    }
    /* Success of vaciar comes through too, and the disk sees it once. */
    abrir_plantilla();
    CHECK_EQ(part.vista.vaciar(part.vista.ctx, &d), BLQ_OK);
    CHECK_EQ(ram.vaciados, 1);
    /* The refusal of the disk itself (its own range) comes through as is. */
    abrir_plantilla();
    ram.sectores = DISCO - 1;
    memset(&d, 0xEE, sizeof d);
    CHECK_EQ(part.vista.leer(part.vista.ctx, PART - 1, 1, buf, &d), BLQ_FUERA_DE_RANGO);
    CHECK(diag_igual(&d, BLQ_FUERA_DE_RANGO, BLQ_OP_LEER, DISCO - 1, 1, BLQ_FASE_RANGO, 0, 0, 0));
}

/* escribir is durable (D-323): through the view, a failure of escribir is
 * never BLQ_OK, comes with the disk's record unchanged, and the view neither
 * retries it nor adds a vaciar, before or after; a successful escribir needs
 * no vaciar either. */
static void escribir_durable(void)
{
    static const enum blq_resultado fallas[] = {BLQ_ERROR_DISPOSITIVO, BLQ_LIMITE};
    struct blq_diagnostico d;
    for (unsigned i = 0; i < 2; i++) {
        for (int tras = 0; tras < 2; tras++) {
            abrir_plantilla();
            ram.falla = fallas[i];
            ram.falla_op = BLQ_OP_ESCRIBIR;
            ram.falla_tras_copiar = tras;
            memset(buf, 0xA5, 2 * BLQ_SECTOR);
            memset(&d, 0xEE, sizeof d);
            enum blq_resultado res = part.vista.escribir(part.vista.ctx, 10, 2, buf, &d);
            CHECK(res != BLQ_OK);
            CHECK_EQ(res, fallas[i]);
            CHECK(diag_igual(&d, fallas[i], BLQ_OP_ESCRIBIR, INICIO + 10, 2, BLQ_FASE_DISPOSITIVO + 7, 0x51, 0x04,
                             1));
            CHECK_EQ(ram.escrituras, 1);
            CHECK_EQ(ram.vaciados, 0);
            CHECK_EQ(ram.lecturas, 0);
            /* The disk decides what reached it: nothing, or the data before
             * the failed flush. The view changes neither case. */
            int copiado = memcmp(ram.d + (INICIO + 10) * BLQ_SECTOR, buf, 2 * BLQ_SECTOR) == 0;
            CHECK_EQ(copiado, tras);
        }
    }
    /* Success: one write on the disk, no vaciar added by the view. */
    abrir_plantilla();
    memset(buf, 0x5A, BLQ_SECTOR);
    CHECK_EQ(part.vista.escribir(part.vista.ctx, 10, 1, buf, &d), BLQ_OK);
    CHECK_EQ(ram.escrituras, 1);
    CHECK_EQ(ram.vaciados, 0);
    CHECK(memcmp(ram.d + (INICIO + 10) * BLQ_SECTOR, buf, BLQ_SECTOR) == 0);
}

int main(void)
{
    leer_plantilla();
    PRUEBA(rango_del_contrato);
    PRUEBA(registro_de_diagnostico);
    PRUEBA(mbr_de_la_plantilla);
    PRUEBA(regla1_firma);
    PRUEBA(regla2_entrada0_vacia);
    PRUEBA(regla2_tipo);
    PRUEBA(regla2_entradas_extra);
    PRUEBA(regla3_pista0);
    PRUEBA(regla4_sin_sectores);
    PRUEBA(regla4_fin);
    PRUEBA(regla5_chs_y_marca_ignorados);
    PRUEBA(error_al_leer_el_mbr);
    PRUEBA(limites_de_la_vista);
    PRUEBA(datos_a_traves_de_la_vista);
    PRUEBA(sin_escrituras_en_la_pista0);
    PRUEBA(propagacion_de_resultados);
    PRUEBA(escribir_durable);
    free(ram.d);
    free(plantilla);
    return PRUEBA_FIN();
}
