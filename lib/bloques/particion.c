/*
 * MBR rules and the view of the partition (Spec H9, «H9a», «Modelo», 2, and
 * «Reglas del MBR»; D-322, D-331, 5). Standalone C, without seL4.
 */

#include "particion.h"

static uint32_t le32(const uint8_t *b)
{
    return (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
}

static int vacia(const uint8_t *e)
{
    for (uint32_t i = 0; i < BLQ_MBR_ENTRADA; i++) {
        if (e[i] != 0) {
            return 0;
        }
    }
    return 1;
}

static void particion_info(void *ctx, struct blq_info *info)
{
    const struct blq_particion *p = ctx;
    info->sectores = p->sectores;
    info->bytes = BLQ_SECTOR;
}

/* The range is checked on the relative LBA, so an access outside the
 * partition never reaches the disk; the absolute LBA is then at least
 * p->inicio, which is past track 0. */
static enum blq_resultado particion_leer(void *ctx, uint64_t lba, uint32_t n, uint8_t *buf,
                                         struct blq_diagnostico *diag)
{
    const struct blq_particion *p = ctx;
    enum blq_resultado r = blq_rango(p->sectores, BLQ_OP_LEER, lba, n, diag);
    if (r != BLQ_OK) {
        return r;
    }
    return p->disco->leer(p->disco->ctx, p->inicio + lba, n, buf, diag);
}

static enum blq_resultado particion_escribir(void *ctx, uint64_t lba, uint32_t n, const uint8_t *buf,
                                             struct blq_diagnostico *diag)
{
    const struct blq_particion *p = ctx;
    enum blq_resultado r = blq_rango(p->sectores, BLQ_OP_ESCRIBIR, lba, n, diag);
    if (r != BLQ_OK) {
        return r;
    }
    return p->disco->escribir(p->disco->ctx, p->inicio + lba, n, buf, diag);
}

static enum blq_resultado particion_vaciar(void *ctx, struct blq_diagnostico *diag)
{
    const struct blq_particion *p = ctx;
    return p->disco->vaciar(p->disco->ctx, diag);
}

enum blq_mbr blq_particion_abrir(struct blq_particion *p, const struct blq_dispositivo *disco,
                                 struct blq_mbr_entrada *entrada, struct blq_diagnostico *diag)
{
    uint8_t s[BLQ_SECTOR];
    struct blq_info info;

    p->disco = disco;
    p->inicio = 0;
    p->sectores = 0;
    p->vista.ctx = p;
    p->vista.info = particion_info;
    p->vista.leer = particion_leer;
    p->vista.escribir = particion_escribir;
    p->vista.vaciar = particion_vaciar;

    if (disco->leer(disco->ctx, 0, 1, s, diag) != BLQ_OK) {
        return BLQ_MBR_ERROR_DISPOSITIVO;
    }
    const uint8_t *e = s + BLQ_MBR_TABLA;
    entrada->estado = e[0];
    entrada->chs_inicio[0] = e[1];
    entrada->chs_inicio[1] = e[2];
    entrada->chs_inicio[2] = e[3];
    entrada->tipo = e[4];
    entrada->chs_fin[0] = e[5];
    entrada->chs_fin[1] = e[6];
    entrada->chs_fin[2] = e[7];
    entrada->lba_inicio = le32(e + 8);
    entrada->sectores = le32(e + 12);

    /* Rule 1. */
    if (s[BLQ_MBR_FIRMA] != 0x55 || s[BLQ_MBR_FIRMA + 1] != 0xAA) {
        return BLQ_MBR_FIRMA_INVALIDA;
    }
    /* Rule 2. */
    if (vacia(e)) {
        return BLQ_MBR_ENTRADA0_VACIA;
    }
    if (entrada->tipo != BLQ_MBR_TIPO_FAT16) {
        return BLQ_MBR_TIPO;
    }
    for (uint32_t k = 1; k < 4; k++) {
        if (!vacia(e + k * BLQ_MBR_ENTRADA)) {
            return BLQ_MBR_ENTRADAS_EXTRA;
        }
    }
    /* Rule 3. */
    if (entrada->lba_inicio <= BLQ_PISTA0_ULTIMO) {
        return BLQ_MBR_PISTA0;
    }
    /* Rule 4: both fields are 32-bit, so their sum fits in 64 bits. */
    if (entrada->sectores == 0) {
        return BLQ_MBR_SIN_SECTORES;
    }
    disco->info(disco->ctx, &info);
    if ((uint64_t)entrada->lba_inicio + entrada->sectores > info.sectores) {
        return BLQ_MBR_FIN_FUERA;
    }
    /* Rule 5: the CHS fields and the active mark are only recorded above. */
    p->inicio = entrada->lba_inicio;
    p->sectores = entrada->sectores;
    return BLQ_MBR_OK;
}
