/*
 * Integrated test of H9a, built into files only in the h9a image (Spec H9,
 * «H9a», «Prueba integrada»; D-331, 4, and its precisions of 11 December
 * 2026). files calls h9a_disco() before it mounts its volumes. Everything is
 * written on COM2, in lines that start with «H9A ».
 *
 *   1. The ATA PIO backend: IDENTIFY (sectors, words 83 and 85).
 *   2. The controlled command (D-331, precision of 11 December 2026): an
 *      opcode the device does not implement, without data, with the status
 *      and the error register before and after. Expected: ERR and ABRT. If
 *      not, the test stops without writing.
 *   3. blq_particion_abrir over the raw device: the only use of it. From here
 *      on the test has only the view of the partition.
 *   4. The boot sector of the partition, read through the view, against the
 *      template (h9a_esperado.h, generated from test/fixtures/h9/plantilla/).
 *      Track 0 is compared by the host, never here.
 *   5. The authorized sectors: all zero, first boot: write the pattern of a
 *      run identifier, read it back and compare. All holding one pattern,
 *      second boot: verify it and write nothing. Anything else: stop
 *      without writing.
 *   6. Latency of leer, escribir and vaciar of the contract, in TSC cycles
 *      (D-324); the host converts them with the frequency of the line «time:
 *      tsc hz» of the same log.
 *
 * The pattern is the one of scripts/h9a.py (patron).
 */

#include <stdint.h>

#include "ata_pio.h"
#include "ata_puertos.h"
#include "bloques.h"
#include "clock.h"
#include "h9a.h"
#include "h9a_esperado.h"
#include "kal42_boot.h"
#include "particion.h"

/* Opcode without data that the device does not implement (D-331, precision
 * of 11 December 2026). Provisional: a code that ATA/ATAPI-6 neither assigns
 * to a command, to the vendor nor to CFA, to be confirmed in its command
 * table when the standard is in the corpus (docs/fuentes.md, «ATA PIO»). */
#define H9A_CMD_NO_ADMITIDO 0x01u

static struct ata_disco disco;
static struct blq_particion part;
static uint16_t ident[ATA_ID_PALABRAS];
static uint8_t sector[BLQ_SECTOR];
static uint8_t datos[H9A_AUTORIZADOS_N * BLQ_SECTOR];
static uint8_t releido[H9A_AUTORIZADOS_N * BLQ_SECTOR];

static void hex(const char *nombre, uint64_t v)
{
    kal42_puts(" ");
    kal42_puts(nombre);
    kal42_puts("=");
    kal42_put_hex(v);
}

static void dec(const char *nombre, uint64_t v)
{
    kal42_puts(" ");
    kal42_puts(nombre);
    kal42_puts("=");
    kal42_put_dec(v);
}

static void diagnostico(const char *que, enum blq_resultado r, const struct blq_diagnostico *d)
{
    kal42_puts("H9A error ");
    kal42_puts(que);
    dec("resultado", r);
    dec("op", d->operacion);
    dec("lba", d->lba);
    dec("n", d->n);
    hex("fase", d->fase);
    hex("estado", d->estado);
    hex("error", d->error);
    dec("hay_error", d->hay_error);
    kal42_puts("\n");
}

static void detener(const char *motivo)
{
    kal42_puts("H9A detenida motivo=");
    kal42_puts(motivo);
    dec("puertos_fallas", ata_puertos_fallas());
    kal42_puts("\n");
}

static void medida(const char *op, uint32_t n, uint64_t ciclos)
{
    kal42_puts("H9A medida op=");
    kal42_puts(op);
    dec("n", n);
    dec("ciclos", ciclos);
    kal42_puts("\n");
}

static uint8_t byte_patron(uint64_t id, uint32_t i, uint32_t j)
{
    if (j < 4)
        return (uint8_t)"H9AP"[j];
    if (j < 12)
        return (uint8_t)(id >> (8 * (j - 4)));
    if (j < 16)
        return (uint8_t)(i >> (8 * (j - 12)));
    return (uint8_t)((uint8_t)(id >> (8 * (j % 8))) + 31u * i + 7u * j);
}

static void llenar(uint8_t *b, uint64_t id)
{
    uint32_t i, j;

    for (i = 0; i < H9A_AUTORIZADOS_N; i++)
        for (j = 0; j < BLQ_SECTOR; j++)
            b[i * BLQ_SECTOR + j] = byte_patron(id, i, j);
}

static int iguales(const uint8_t *a, const uint8_t *b, uint32_t n)
{
    uint32_t i;

    for (i = 0; i < n; i++)
        if (a[i] != b[i])
            return 0;
    return 1;
}

static int ceros(const uint8_t *a, uint32_t n)
{
    uint32_t i;

    for (i = 0; i < n; i++)
        if (a[i] != 0)
            return 0;
    return 1;
}

static uint64_t id_de(const uint8_t *b)
{
    uint64_t id = 0;
    uint32_t j;

    for (j = 0; j < 8; j++)
        id |= (uint64_t)b[4 + j] << (8 * j);
    return id;
}

/* 2. The controlled command: 1 if the device answered ERR and ABRT. */
static int comando_no_admitido(void)
{
    struct blq_diagnostico d = { 0 };
    uint8_t antes_estado = disco.io.in8(disco.io.ctx, ATA_CONTROL);
    uint8_t antes_error = disco.io.in8(disco.io.ctx, ATA_ERROR);
    enum blq_resultado r;

    kal42_puts("H9A abrt antes");
    hex("comando", H9A_CMD_NO_ADMITIDO);
    hex("estado", antes_estado);
    hex("error", antes_error);
    kal42_puts("\n");
    r = ata_comando(&disco, H9A_CMD_NO_ADMITIDO, BLQ_OP_LEER, &d);
    kal42_puts("H9A abrt despues");
    dec("resultado", r);
    hex("fase", d.fase);
    hex("estado", r == BLQ_OK ? disco.io.in8(disco.io.ctx, ATA_CONTROL) : d.estado);
    hex("error", r == BLQ_OK ? disco.io.in8(disco.io.ctx, ATA_ERROR) : d.error);
    kal42_puts("\n");
    return r == BLQ_ERROR_DISPOSITIVO && (d.estado & ATA_ERR) && (d.error & ATA_ABRT);
}

/* 5 and 6, through the view only. */
static void prueba(const struct blq_dispositivo *v)
{
    struct blq_diagnostico d;
    enum blq_resultado r;
    uint64_t t, id;
    uint32_t i, arranque;

    t = clock_arch_counter();
    r = v->leer(v->ctx, 0, 1, sector, &d);
    t = clock_arch_counter() - t;
    if (r != BLQ_OK) {
        diagnostico("leer_arranque_particion", r, &d);
        detener("leer_arranque_particion");
        return;
    }
    medida("leer", 1, t);
    kal42_puts("H9A arranque_particion");
    dec("igual", iguales(sector, h9a_arranque, BLQ_SECTOR));
    kal42_puts("\n");
    if (!iguales(sector, h9a_arranque, BLQ_SECTOR)) {
        detener("arranque_particion_distinto");
        return;
    }
    t = clock_arch_counter();
    r = v->leer(v->ctx, H9A_AUTORIZADOS_REL, H9A_AUTORIZADOS_N, datos, &d);
    t = clock_arch_counter() - t;
    if (r != BLQ_OK) {
        diagnostico("leer_autorizados", r, &d);
        detener("leer_autorizados");
        return;
    }
    medida("leer", H9A_AUTORIZADOS_N, t);
    if (ceros(datos, sizeof datos)) {
        arranque = 1;
        id = clock_arch_counter() | 1u;
    } else {
        arranque = 2;
        id = id_de(datos);
        llenar(releido, id);
        if (!iguales(datos, releido, sizeof datos)) {
            kal42_puts("H9A autorizados ni_ceros_ni_patron");
            hex("id", id);
            kal42_puts("\n");
            detener("autorizados_inesperados");
            return;
        }
    }
    kal42_puts("H9A arranque=");
    kal42_put_dec(arranque);
    hex("id", id);
    dec("lba_rel", H9A_AUTORIZADOS_REL);
    dec("n", H9A_AUTORIZADOS_N);
    kal42_puts("\n");
    if (arranque == 1) {
        llenar(datos, id);
        t = clock_arch_counter();
        r = v->escribir(v->ctx, H9A_AUTORIZADOS_REL, H9A_AUTORIZADOS_N, datos, &d);
        t = clock_arch_counter() - t;
        if (r != BLQ_OK) {
            diagnostico("escribir", r, &d);
            detener("escribir");
            return;
        }
        medida("escribir", H9A_AUTORIZADOS_N, t);
        t = clock_arch_counter();
        r = v->vaciar(v->ctx, &d);
        t = clock_arch_counter() - t;
        if (r != BLQ_OK) {
            diagnostico("vaciar", r, &d);
            detener("vaciar");
            return;
        }
        medida("vaciar", 0, t);
        for (i = 0; i < sizeof releido; i++)
            releido[i] = 0;
        t = clock_arch_counter();
        r = v->leer(v->ctx, H9A_AUTORIZADOS_REL, H9A_AUTORIZADOS_N, releido, &d);
        t = clock_arch_counter() - t;
        if (r != BLQ_OK) {
            diagnostico("releer", r, &d);
            detener("releer");
            return;
        }
        medida("leer", H9A_AUTORIZADOS_N, t);
        kal42_puts("H9A releido");
        dec("igual", iguales(datos, releido, sizeof datos));
        kal42_puts("\n");
        if (!iguales(datos, releido, sizeof datos)) {
            detener("releido_distinto");
            return;
        }
    }
    kal42_puts("H9A fin");
    dec("arranque", arranque);
    hex("id", id);
    dec("abrt_aceptados", disco.abrt_aceptados);
    dec("puertos_fallas", ata_puertos_fallas());
    kal42_puts(" resultado=ok\n");
}

void h9a_disco(void)
{
    struct ata_puertos io;
    struct blq_diagnostico d;
    struct blq_mbr_entrada e;
    enum blq_resultado r;
    enum blq_mbr m;

    kal42_puts("H9A inicio\n");
    ata_puertos_sel4(&io);
    r = ata_iniciar(&disco, &io, ident, &d);
    if (r != BLQ_OK) {
        diagnostico("identify", r, &d);
        detener("identify");
        return;
    }
    kal42_puts("H9A identify");
    dec("sectores", disco.sectores);
    hex("palabra83", disco.comandos);
    hex("palabra85", disco.activos);
    dec("cache", disco.cache_activa);
    kal42_puts("\n");
    if (!comando_no_admitido()) {
        detener("abrt_inesperado");
        return;
    }
    m = blq_particion_abrir(&part, &disco.dispositivo, &e, &d);
    kal42_puts("H9A mbr");
    dec("motivo", m);
    dec("inicio", e.lba_inicio);
    dec("sectores", e.sectores);
    hex("tipo", e.tipo);
    hex("activa", e.estado);
    hex("chs_inicio", (uint32_t)e.chs_inicio[0] << 16 | (uint32_t)e.chs_inicio[1] << 8 | e.chs_inicio[2]);
    hex("chs_fin", (uint32_t)e.chs_fin[0] << 16 | (uint32_t)e.chs_fin[1] << 8 | e.chs_fin[2]);
    kal42_puts("\n");
    if (m != BLQ_MBR_OK) {
        if (m == BLQ_MBR_ERROR_DISPOSITIVO)
            diagnostico("mbr", (enum blq_resultado)d.resultado, &d);
        detener("mbr");
        return;
    }
    if (part.inicio != H9A_PARTICION_INICIO || part.sectores != H9A_PARTICION_SECTORES) {
        detener("particion_distinta_de_la_plantilla");
        return;
    }
    prueba(&part.vista);
}
