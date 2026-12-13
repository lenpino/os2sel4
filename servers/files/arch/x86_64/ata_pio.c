/*
 * ATA PIO backend of the block contract: the logic (see ata_pio.h). Plain C
 * without seL4 and without the C library, tested in the host (test/ata/).
 *
 * leer and escribir check the range with blq_rango and split the request
 * into commands of at most ATA_MAX_SECTORES sectors. escribir is durable
 * (D-323, D-331 precision of 11 December 2026): after the last WRITE SECTORS
 * it sends FLUSH CACHE. If IDENTIFY announces the write cache, any failure of
 * that FLUSH CACHE is returned; if it does not announce it, the command is
 * sent all the same, and an abort (ERR with ABRT, without DF) is accepted
 * and recorded in ata_disco (D-331, 5). vaciar applies the same rule.
 */

#include "ata_pio.h"

static uint8_t estado_alt(struct ata_disco *d)
{
    return d->io.in8(d->io.ctx, ATA_CONTROL);
}

/* The 400 ns after writing the device or the command register (ATA/ATAPI-6,
 * 9.4 to 9.6): four reads of the alternate status, each one longer than
 * 100 ns (an inference from the µs per port access measured in H9 R1). */
static void pausa400(struct ata_disco *d)
{
    uint32_t i;

    for (i = 0; i < ATA_LECTURAS_PAUSA; i++)
        (void)estado_alt(d);
}

/* The wait of one PIO transfer cycle after a data block (9.5, HPIOI1; 9.6,
 * HPIOO0): reads of the alternate status whose result is discarded. */
static void tras_bloque(struct ata_disco *d)
{
    uint32_t i;

    for (i = 0; i < ATA_LECTURAS_BLOQUE; i++)
        (void)estado_alt(d);
}

/*
 * ERR or DF ends the command with BLQ_ERROR_DISPOSITIVO. The Error register
 * holds a valid value only with ERR set (ATA/ATAPI-6, 7.9.3; fuentes.md, «ATA
 * PIO»): it is read and recorded only then. With DF alone it is not read,
 * and the record says hay_error = 0 (BUG-017).
 */
static enum blq_resultado fallo_dispositivo(struct ata_disco *d, uint32_t op, uint64_t lba, uint32_t n,
                                            uint32_t fase, uint8_t estado, struct blq_diagnostico *diag)
{
    uint8_t error = 0;
    uint32_t hay_error = 0;

    if (estado & ATA_ERR) {
        error = d->io.in8(d->io.ctx, ATA_ERROR);
        hay_error = 1;
    }
    blq_diagnosticar(diag, BLQ_ERROR_DISPOSITIVO, op, lba, n, fase, estado, error, hay_error);
    return BLQ_ERROR_DISPOSITIVO;
}

/*
 * Waits for one stage of cmd: reads the alternate status at most
 * d->limite[etapa] times. *estado receives the last status read.
 */
static enum blq_resultado esperar(struct ata_disco *d, uint8_t cmd, uint32_t etapa, uint32_t op, uint64_t lba,
                                  uint32_t n, struct blq_diagnostico *diag)
{
    uint32_t i, fase = ATA_FASE(cmd, etapa);
    uint8_t s = 0;

    for (i = 0; i < d->limite[etapa]; i++) {
        s = estado_alt(d);
        if (s & ATA_BSY)
            continue;
        if (etapa == ATA_ETAPA_PREVIA || etapa == ATA_ETAPA_LISTO) {
            /* 7.7.3 and 7.4.3; ERR and DF of the previous command are ignored. */
            if (!(s & ATA_DRQ) && (etapa == ATA_ETAPA_PREVIA || (s & ATA_DRDY)))
                return BLQ_OK;
            continue;
        }
        if (s & (ATA_ERR | ATA_DF))
            return fallo_dispositivo(d, op, lba, n, fase, s, diag);
        if (etapa == ATA_ETAPA_DATOS ? (s & ATA_DRQ) != 0 : (s & ATA_DRQ) == 0)
            return BLQ_OK;
    }
    blq_diagnosticar(diag, BLQ_LIMITE, op, lba, n, fase, s, 0, 0);
    return BLQ_LIMITE;
}

/* Waits for PREVIA, selects the master (with the LBA bits 24 to 27 for a
 * data command), waits for LISTO and writes the registers and the command. */
static enum blq_resultado emitir(struct ata_disco *d, uint8_t cmd, uint8_t unidad, uint32_t lba, uint32_t cuenta,
                                 uint32_t op, uint64_t lba_pedido, uint32_t n_pedido, struct blq_diagnostico *diag)
{
    enum blq_resultado r = esperar(d, cmd, ATA_ETAPA_PREVIA, op, lba_pedido, n_pedido, diag);

    if (r != BLQ_OK)
        return r;
    d->io.out8(d->io.ctx, ATA_UNIDAD, unidad);
    pausa400(d);
    r = esperar(d, cmd, ATA_ETAPA_LISTO, op, lba_pedido, n_pedido, diag);
    if (r != BLQ_OK)
        return r;
    d->io.out8(d->io.ctx, ATA_CONTEO, (uint8_t)cuenta);
    d->io.out8(d->io.ctx, ATA_LBA_BAJO, (uint8_t)lba);
    d->io.out8(d->io.ctx, ATA_LBA_MEDIO, (uint8_t)(lba >> 8));
    d->io.out8(d->io.ctx, ATA_LBA_ALTO, (uint8_t)(lba >> 16));
    d->io.out8(d->io.ctx, ATA_COMANDO, cmd);
    pausa400(d);
    return BLQ_OK;
}

static uint8_t unidad_lba(uint32_t lba)
{
    return (uint8_t)(ATA_UNIDAD_LBA | ((lba >> 24) & 0x0Fu));
}

enum blq_resultado ata_comando(struct ata_disco *d, uint8_t cmd, uint32_t operacion, struct blq_diagnostico *diag)
{
    enum blq_resultado r = emitir(d, cmd, ATA_UNIDAD_LBA, 0, 0, operacion, 0, 0, diag);

    return r != BLQ_OK ? r : esperar(d, cmd, ATA_ETAPA_FIN, operacion, 0, 0, diag);
}

/* FLUSH CACHE with the rule of D-331 (5) and D-323. */
static enum blq_resultado vaciar_cache(struct ata_disco *d, uint32_t op, uint64_t lba, uint32_t n,
                                       struct blq_diagnostico *diag)
{
    struct blq_diagnostico propio;
    enum blq_resultado r = ata_comando(d, ATA_CMD_VACIAR, op, &propio);

    if (r == BLQ_OK)
        return BLQ_OK;
    propio.lba = lba;
    propio.n = n;
    if (r == BLQ_ERROR_DISPOSITIVO && !d->cache_activa && (propio.error & ATA_ABRT) &&
        !(propio.estado & ATA_DF)) {
        d->abrt_aceptados++;
        d->ultimo_abrt = propio;
        return BLQ_OK;
    }
    *diag = propio;
    return r;
}

/* One command of at most ATA_MAX_SECTORES sectors. */
static enum blq_resultado transferir(struct ata_disco *d, uint8_t cmd, uint32_t lba, uint32_t cuenta, uint8_t *dentro,
                                     const uint8_t *fuera, uint32_t op, uint64_t lba_pedido, uint32_t n_pedido,
                                     struct blq_diagnostico *diag)
{
    enum blq_resultado r = emitir(d, cmd, unidad_lba(lba), lba, cuenta, op, lba_pedido, n_pedido, diag);
    uint32_t s, i;

    if (r != BLQ_OK)
        return r;
    for (s = 0; s < cuenta; s++) {
        r = esperar(d, cmd, ATA_ETAPA_DATOS, op, lba_pedido, n_pedido, diag);
        if (r != BLQ_OK)
            return r;
        for (i = 0; i < BLQ_SECTOR / 2u; i++) {
            uint64_t k = (uint64_t)s * BLQ_SECTOR + 2u * i;

            if (dentro != 0) {
                uint16_t w = d->io.in16(d->io.ctx, ATA_DATOS);

                dentro[k] = (uint8_t)w;
                dentro[k + 1] = (uint8_t)(w >> 8);
            } else {
                d->io.out16(d->io.ctx, ATA_DATOS, (uint16_t)(fuera[k] | (uint16_t)fuera[k + 1] << 8));
            }
        }
        tras_bloque(d);
    }
    return esperar(d, cmd, ATA_ETAPA_FIN, op, lba_pedido, n_pedido, diag);
}

static enum blq_resultado mover(struct ata_disco *d, uint32_t op, uint64_t lba, uint32_t n, uint8_t *dentro,
                                const uint8_t *fuera, struct blq_diagnostico *diag)
{
    uint32_t hecho = 0;
    enum blq_resultado r = blq_rango(d->sectores, op, lba, n, diag);

    while (r == BLQ_OK && hecho < n) {
        uint32_t cuenta = n - hecho < ATA_MAX_SECTORES ? n - hecho : ATA_MAX_SECTORES;
        uint64_t desp = (uint64_t)hecho * BLQ_SECTOR;

        r = transferir(d, op == BLQ_OP_LEER ? ATA_CMD_LEER : ATA_CMD_ESCRIBIR, (uint32_t)(lba + hecho), cuenta,
                       dentro != 0 ? dentro + desp : 0, fuera != 0 ? fuera + desp : 0, op, lba, n, diag);
        hecho += cuenta;
    }
    return r;
}

/* ---- the contract (bloques.h) */

static void info(void *ctx, struct blq_info *i)
{
    const struct ata_disco *d = ctx;

    i->sectores = d->sectores;
    i->bytes = BLQ_SECTOR;
}

static enum blq_resultado leer(void *ctx, uint64_t lba, uint32_t n, uint8_t *buf, struct blq_diagnostico *diag)
{
    return mover(ctx, BLQ_OP_LEER, lba, n, buf, 0, diag);
}

static enum blq_resultado escribir(void *ctx, uint64_t lba, uint32_t n, const uint8_t *buf,
                                   struct blq_diagnostico *diag)
{
    enum blq_resultado r = mover(ctx, BLQ_OP_ESCRIBIR, lba, n, 0, buf, diag);

    return r != BLQ_OK ? r : vaciar_cache(ctx, BLQ_OP_ESCRIBIR, lba, n, diag);
}

static enum blq_resultado vaciar(void *ctx, struct blq_diagnostico *diag)
{
    return vaciar_cache(ctx, BLQ_OP_VACIAR, 0, 0, diag);
}

enum blq_resultado ata_iniciar(struct ata_disco *d, const struct ata_puertos *io, uint16_t id[ATA_ID_PALABRAS],
                               struct blq_diagnostico *diag)
{
    enum blq_resultado r;
    uint32_t i;

    d->io = *io;
    d->sectores = 0;
    d->comandos = 0;
    d->activos = 0;
    d->cache_activa = 0;
    d->limite[ATA_ETAPA_PREVIA] = ATA_LIMITE_PREVIA;
    d->limite[ATA_ETAPA_LISTO] = ATA_LIMITE_LISTO;
    d->limite[ATA_ETAPA_DATOS] = ATA_LIMITE_DATOS;
    d->limite[ATA_ETAPA_FIN] = ATA_LIMITE_FIN;
    d->abrt_aceptados = 0;
    d->dispositivo.ctx = d;
    d->dispositivo.info = info;
    d->dispositivo.leer = leer;
    d->dispositivo.escribir = escribir;
    d->dispositivo.vaciar = vaciar;
    d->io.out8(d->io.ctx, ATA_CONTROL, ATA_NIEN);
    r = emitir(d, ATA_CMD_IDENTIFY, ATA_UNIDAD_MAESTRO, 0, 0, BLQ_OP_LEER, 0, 1, diag);
    if (r == BLQ_OK)
        r = esperar(d, ATA_CMD_IDENTIFY, ATA_ETAPA_DATOS, BLQ_OP_LEER, 0, 1, diag);
    if (r != BLQ_OK)
        return r;
    for (i = 0; i < ATA_ID_PALABRAS; i++)
        id[i] = d->io.in16(d->io.ctx, ATA_DATOS);
    tras_bloque(d);
    r = esperar(d, ATA_CMD_IDENTIFY, ATA_ETAPA_FIN, BLQ_OP_LEER, 0, 1, diag);
    if (r != BLQ_OK)
        return r;
    d->sectores = (uint32_t)id[ATA_ID_SECTORES] | (uint32_t)id[ATA_ID_SECTORES + 1] << 16;
    if (d->sectores > ATA_LBA28_SECTORES)
        d->sectores = ATA_LBA28_SECTORES;
    d->comandos = id[ATA_ID_COMANDOS];
    d->activos = id[ATA_ID_ACTIVOS];
    d->cache_activa = (d->activos & ATA_ID_CACHE) != 0;
    return BLQ_OK;
}
