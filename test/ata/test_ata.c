/*
 * Host tests of the ATA PIO backend (servers/files/arch/x86_64/ata_pio.c;
 * Spec H9, «H9a», R3; D-323, D-331). A simulated device answers the port
 * accesses of struct ata_puertos:
 *
 *   - IDENTIFY with words 60, 61, 83 and 85 set by the test;
 *   - READ SECTORS and WRITE SECTORS over a window of sectors in RAM, with
 *     the record of every command (opcode, LBA, count);
 *   - FLUSH CACHE, counted, and every other command aborted (ERR, ABRT);
 *   - a few BSY reads after every command and every sector, so that the
 *     backend has to poll;
 *   - one injected fault per test: ERR, DF, BSY that never clears or DRDY
 *     that never sets, in a given stage of the n-th command, at a given
 *     sector.
 *
 * Covered: IDENTIFY; reads and writes of 1, 255 and 256 sectors (one or two
 * commands); ERR and DF in every stage where the backend checks them, and
 * ignored in LISTO; the limit in every stage, exactly ATA_LIMITE_* reads;
 * FLUSH CACHE with and without the write cache announced, including the
 * accepted abort; that escribir never gives BLQ_OK when the needed flush
 * fails; the controlled command of h9a.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ata_pio.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

/* ---- simulated device */

enum { FALLA_NINGUNA, FALLA_ERR, FALLA_DF, FALLA_BSY, FALLA_SIN_DRDY, FALLA_FLOTANTE, FALLA_DRQ };
/* SIM_PREVIA: between commands, before the device register is written. */
enum { SIM_LISTO, SIM_DATOS, SIM_FIN, SIM_PREVIA };

#define VENTANA 1024u    /* sectors kept in RAM, from base */
#define MAX_REG 64u
#define OCUPADO 3u       /* BSY reads after every command and sector */

struct sim {
    uint8_t *disco;
    uint64_t base;            /* LBA of the first sector of the window */
    uint16_t id[ATA_ID_PALABRAS];
    uint8_t conteo, lba0, lba1, lba2, unidad, control, error;
    uint8_t cmd;
    int etapa;
    uint32_t sector;          /* sector of the current command */
    uint32_t cuenta;          /* sectors of the current command */
    uint32_t pos;             /* word of the sector */
    uint16_t buf[BLQ_SECTOR / 2];
    uint32_t ocupado;
    uint32_t ncomandos;
    struct { uint8_t cmd; uint32_t lba; uint32_t cuenta; uint8_t unidad; } reg[MAX_REG];
    uint32_t vaciados;
    uint32_t escrituras_unidad;   /* writes of the device register */
    uint32_t nien_antes_de_identify;
    /* A transient status returned by the first read after every data block
     * (0: none); the backend must discard that read (ATA/ATAPI-6, 9.5 and
     * 9.6). */
    uint8_t transitorio;
    uint8_t transitorio_pendiente;
    /* The final status of the command was read at least once: from then on
     * the reads are those before the next command (PREVIA). The final status
     * itself repeats, as ERR does until a new command (7.15.6.7). */
    uint8_t fin_entregado;
    uint8_t flush_error;      /* error register of FLUSH CACHE: 0 succeeds */
    uint8_t flush_estado;     /* extra status bits with flush_error (ERR, DF) */
    /* the injected fault */
    int f_tipo, f_etapa;
    uint32_t f_comando, f_sector;
    uint8_t f_error;
    uint64_t lecturas_falla;  /* alternate status reads while the fault holds */
    uint32_t lecturas_error;  /* reads of the Error register (BUG-017) */
};

static struct sim sim;

static uint32_t lba_actual(void)
{
    return (uint32_t)sim.lba0 | (uint32_t)sim.lba1 << 8 | (uint32_t)sim.lba2 << 16 |
           (uint32_t)(sim.unidad & 0x0Fu) << 24;
}

static uint8_t *sector_de(uint64_t lba)
{
    return lba >= sim.base && lba < sim.base + VENTANA ? sim.disco + (lba - sim.base) * BLQ_SECTOR : 0;
}

/* The stage as the backend sees it: after the final status of a command was
 * read, the reads belong to PREVIA of the next one. */
static int etapa_actual(void)
{
    return sim.etapa == SIM_FIN && sim.fin_entregado ? SIM_PREVIA : sim.etapa;
}

/* Does the injected fault hold now? In PREVIA and LISTO, the command is the
 * next one. */
static int en_falla(void)
{
    int etapa = etapa_actual();
    uint32_t comando = etapa == SIM_LISTO || etapa == SIM_PREVIA ? sim.ncomandos : sim.ncomandos - 1;

    if (sim.f_tipo == FALLA_NINGUNA || sim.f_etapa != etapa || sim.f_comando != comando)
        return 0;
    return etapa != SIM_DATOS || sim.f_sector == sim.sector;
}

static uint8_t estado(void)
{
    uint8_t s;

    if (sim.f_tipo == FALLA_FLOTANTE)
        return 0xFF;
    if (sim.transitorio_pendiente) {
        sim.transitorio_pendiente = 0;
        return sim.transitorio;
    }
    if (en_falla()) {
        sim.lecturas_falla++;
        switch (sim.f_tipo) {
        case FALLA_BSY: return ATA_BSY;
        case FALLA_SIN_DRDY: return 0;
        case FALLA_ERR: sim.error = sim.f_error; return ATA_DRDY | ATA_ERR;
        case FALLA_DF: sim.error = sim.f_error; return ATA_DRDY | ATA_DF;
        case FALLA_DRQ: return ATA_DRDY | ATA_DRQ;
        }
    }
    if (sim.ocupado > 0) {
        sim.ocupado--;
        return ATA_BSY;
    }
    s = ATA_DRDY;
    if (sim.etapa == SIM_DATOS)
        s |= ATA_DRQ;
    if (sim.etapa == SIM_FIN && sim.cmd == ATA_CMD_VACIAR && sim.flush_error != 0) {
        sim.error = sim.flush_error;
        s |= sim.flush_estado;
    } else if (sim.etapa == SIM_FIN && sim.error != 0) {
        s |= ATA_ERR;   /* the abort of an unknown command */
    }
    if (sim.etapa == SIM_FIN)
        sim.fin_entregado = 1;
    return s;
}

static void cargar_sector(void)
{
    const uint8_t *p = sector_de((uint64_t)lba_actual() + sim.sector);
    uint32_t i;

    for (i = 0; i < BLQ_SECTOR / 2; i++)
        sim.buf[i] = p != 0 ? (uint16_t)(p[2 * i] | p[2 * i + 1] << 8) : 0;
}

static void comando(uint8_t cmd)
{
    if (sim.ncomandos < MAX_REG) {
        sim.reg[sim.ncomandos].cmd = cmd;
        sim.reg[sim.ncomandos].lba = lba_actual();
        sim.reg[sim.ncomandos].cuenta = sim.conteo;
        sim.reg[sim.ncomandos].unidad = sim.unidad;
    }
    sim.ncomandos++;
    sim.cmd = cmd;
    sim.sector = 0;
    sim.pos = 0;
    sim.error = 0;
    sim.cuenta = sim.conteo != 0 ? sim.conteo : 256u;
    sim.ocupado = OCUPADO;
    sim.fin_entregado = 0;
    switch (cmd) {
    case ATA_CMD_IDENTIFY:
        if (sim.control & ATA_NIEN)
            sim.nien_antes_de_identify = 1;
        memcpy(sim.buf, sim.id, sizeof sim.buf);
        sim.cuenta = 1;
        sim.etapa = SIM_DATOS;
        break;
    case ATA_CMD_LEER:
        cargar_sector();
        sim.etapa = SIM_DATOS;
        break;
    case ATA_CMD_ESCRIBIR:
        sim.etapa = SIM_DATOS;
        break;
    case ATA_CMD_VACIAR:
        sim.vaciados++;
        sim.etapa = SIM_FIN;
        break;
    default:
        sim.error = ATA_ABRT;
        sim.etapa = SIM_FIN;
        break;
    }
}

/* The end of one sector of a data command. */
static void sector_hecho(void)
{
    sim.pos = 0;
    sim.sector++;
    sim.ocupado = OCUPADO;
    sim.transitorio_pendiente = sim.transitorio != 0;
    if (sim.sector == sim.cuenta) {
        sim.etapa = SIM_FIN;
    } else if (sim.cmd == ATA_CMD_LEER) {
        cargar_sector();
    }
}

static uint8_t s_in8(void *ctx, uint16_t p)
{
    (void)ctx;
    if (sim.f_tipo == FALLA_FLOTANTE)
        return 0xFF;
    switch (p) {
    case ATA_CONTROL:
    case ATA_COMANDO: return estado();
    case ATA_ERROR: sim.lecturas_error++; return sim.error;
    default: return 0;
    }
}

static void s_out8(void *ctx, uint16_t p, uint8_t v)
{
    (void)ctx;
    switch (p) {
    case ATA_CONTROL: sim.control = v; break;
    case ATA_CONTEO: sim.conteo = v; break;
    case ATA_LBA_BAJO: sim.lba0 = v; break;
    case ATA_LBA_MEDIO: sim.lba1 = v; break;
    case ATA_LBA_ALTO: sim.lba2 = v; break;
    case ATA_UNIDAD: sim.unidad = v; sim.etapa = SIM_LISTO; sim.escrituras_unidad++; break;
    case ATA_COMANDO: comando(v); break;
    }
}

static uint16_t s_in16(void *ctx, uint16_t p)
{
    uint16_t w;

    (void)ctx;
    if (p != ATA_DATOS || sim.etapa != SIM_DATOS || sim.cmd == ATA_CMD_ESCRIBIR)
        return 0;
    w = sim.buf[sim.pos++];
    if (sim.pos == BLQ_SECTOR / 2)
        sector_hecho();
    return w;
}

static void s_out16(void *ctx, uint16_t p, uint16_t v)
{
    (void)ctx;
    if (p != ATA_DATOS || sim.etapa != SIM_DATOS || sim.cmd != ATA_CMD_ESCRIBIR)
        return;
    sim.buf[sim.pos++] = v;
    if (sim.pos == BLQ_SECTOR / 2) {
        uint8_t *q = sector_de((uint64_t)lba_actual() + sim.sector);
        uint32_t i;

        for (i = 0; q != 0 && i < BLQ_SECTOR / 2; i++) {
            q[2 * i] = (uint8_t)sim.buf[i];
            q[2 * i + 1] = (uint8_t)(sim.buf[i] >> 8);
        }
        sector_hecho();
    }
}

static const struct ata_puertos puertos = { 0, s_in8, s_out8, s_in16, s_out16 };

static struct ata_disco disco;
static uint16_t ident[ATA_ID_PALABRAS];

/* A new device of total sectors, the window at base, and the backend over
 * it after IDENTIFY. cache sets bit 5 of word 85. */
static void nuevo(uint32_t total, uint64_t base, int cache)
{
    struct blq_diagnostico d;
    uint32_t i;

    memset(sim.disco, 0, (size_t)VENTANA * BLQ_SECTOR);
    {
        uint8_t *g = sim.disco;
        memset(&sim, 0, sizeof sim);
        sim.disco = g;
    }
    sim.base = base;
    sim.etapa = SIM_PREVIA;
    for (i = 0; i < ATA_ID_PALABRAS; i++)
        sim.id[i] = (uint16_t)(0x1000u + i);
    sim.id[ATA_ID_SECTORES] = (uint16_t)total;
    sim.id[ATA_ID_SECTORES + 1] = (uint16_t)(total >> 16);
    sim.id[ATA_ID_COMANDOS] = cache ? 0x7400u | ATA_ID_FLUSH : 0x4000u;
    sim.id[ATA_ID_ACTIVOS] = cache ? 0x4000u | ATA_ID_CACHE : 0x4000u;
    CHECK_EQ(ata_iniciar(&disco, &puertos, ident, &d), BLQ_OK);
    sim.ncomandos = 0;   /* IDENTIFY is not counted in the tests below */
    sim.vaciados = 0;
    sim.escrituras_unidad = 0;
}

static void falla(int tipo, uint32_t comando_n, int etapa, uint32_t sector, uint8_t error)
{
    sim.f_tipo = tipo;
    sim.f_comando = comando_n;
    sim.f_etapa = etapa;
    sim.f_sector = sector;
    sim.f_error = error;
    sim.lecturas_falla = 0;
}

static void patron(uint8_t *b, uint32_t n, uint32_t semilla)
{
    uint64_t i;

    for (i = 0; i < (uint64_t)n * BLQ_SECTOR; i++)
        b[i] = (uint8_t)(i * 7u + semilla + (i >> 9));
}

static enum blq_resultado leer(uint64_t lba, uint32_t n, uint8_t *b, struct blq_diagnostico *d)
{
    return disco.dispositivo.leer(disco.dispositivo.ctx, lba, n, b, d);
}

static enum blq_resultado escribir(uint64_t lba, uint32_t n, const uint8_t *b, struct blq_diagnostico *d)
{
    return disco.dispositivo.escribir(disco.dispositivo.ctx, lba, n, b, d);
}

static enum blq_resultado vaciar(struct blq_diagnostico *d)
{
    return disco.dispositivo.vaciar(disco.dispositivo.ctx, d);
}

static void diag_es(const struct blq_diagnostico *d, enum blq_resultado r, uint32_t op, uint64_t lba, uint32_t n,
                    uint8_t cmd, uint32_t etapa)
{
    CHECK_EQ(d->resultado, r);
    CHECK_EQ(d->operacion, op);
    CHECK_EQ(d->lba, lba);
    CHECK_EQ(d->n, n);
    CHECK_EQ(d->fase, ATA_FASE(cmd, etapa));
    CHECK_EQ(ATA_FASE_COMANDO(d->fase), cmd);
    CHECK_EQ(ATA_FASE_ETAPA(d->fase), etapa);
}

static uint8_t *buf, *otro;

/* ---- tests */

static void identify(void)
{
    struct blq_diagnostico d;
    struct blq_info i;

    nuevo(257040u, 0, 1);
    CHECK_EQ(sim.nien_antes_de_identify, 1);
    CHECK_EQ(disco.sectores, 257040u);
    CHECK_EQ(disco.cache_activa, 1);
    CHECK_EQ(disco.comandos, 0x7400u | ATA_ID_FLUSH);
    CHECK_EQ(disco.activos, 0x4000u | ATA_ID_CACHE);
    CHECK_EQ(ident[0], 0x1000u);
    CHECK_EQ(ident[255], 0x10FFu);
    disco.dispositivo.info(disco.dispositivo.ctx, &i);
    CHECK_EQ(i.sectores, 257040u);
    CHECK_EQ(i.bytes, BLQ_SECTOR);
    CHECK_EQ(disco.limite[ATA_ETAPA_PREVIA], ATA_LIMITE_PREVIA);
    CHECK_EQ(disco.limite[ATA_ETAPA_LISTO], ATA_LIMITE_LISTO);
    CHECK_EQ(disco.limite[ATA_ETAPA_DATOS], ATA_LIMITE_DATOS);
    CHECK_EQ(disco.limite[ATA_ETAPA_FIN], ATA_LIMITE_FIN);
    /* As in B (R1): no write cache announced. */
    nuevo(257040u, 0, 0);
    CHECK_EQ(disco.cache_activa, 0);
    /* Words 60 and 61 beyond LBA28 are capped at 0FFFFFFFh (see lba28). */
    nuevo(0xFFFFFFFFu, 0, 1);
    CHECK_EQ(disco.sectores, 0x0FFFFFFFu);
    /* Errors of IDENTIFY: in DATOS and in FIN, and its limits. */
    nuevo(257040u, 0, 1);
    falla(FALLA_ERR, 0, SIM_DATOS, 0, ATA_ABRT);
    CHECK_EQ(ata_iniciar(&disco, &puertos, ident, &d), BLQ_ERROR_DISPOSITIVO);
    diag_es(&d, BLQ_ERROR_DISPOSITIVO, BLQ_OP_LEER, 0, 1, ATA_CMD_IDENTIFY, ATA_ETAPA_DATOS);
    CHECK_EQ(d.estado, ATA_DRDY | ATA_ERR);
    CHECK_EQ(d.error, ATA_ABRT);
    CHECK_EQ(d.hay_error, 1);
    nuevo(257040u, 0, 1);
    falla(FALLA_DF, 0, SIM_FIN, 0, 0);
    CHECK_EQ(ata_iniciar(&disco, &puertos, ident, &d), BLQ_ERROR_DISPOSITIVO);
    diag_es(&d, BLQ_ERROR_DISPOSITIVO, BLQ_OP_LEER, 0, 1, ATA_CMD_IDENTIFY, ATA_ETAPA_FIN);
    CHECK_EQ(d.estado, ATA_DRDY | ATA_DF);
    /* DF alone: the Error register is not valid and not read (7.9.3; BUG-017). */
    CHECK_EQ(d.hay_error, 0);
    CHECK_EQ(d.error, 0);
    CHECK_EQ(sim.lecturas_error, 0);
    nuevo(257040u, 0, 1);
    falla(FALLA_SIN_DRDY, 0, SIM_LISTO, 0, 0);
    CHECK_EQ(ata_iniciar(&disco, &puertos, ident, &d), BLQ_LIMITE);
    diag_es(&d, BLQ_LIMITE, BLQ_OP_LEER, 0, 1, ATA_CMD_IDENTIFY, ATA_ETAPA_LISTO);
    CHECK_EQ(sim.lecturas_falla, ATA_LIMITE_LISTO + ATA_LECTURAS_PAUSA);
    CHECK_EQ(d.hay_error, 0);
    /* No device: the bus floats (0xFF), BSY never clears; the device register
     * is never written. */
    nuevo(257040u, 0, 1);
    sim.escrituras_unidad = 0;
    falla(FALLA_FLOTANTE, 0, SIM_LISTO, 0, 0);
    CHECK_EQ(ata_iniciar(&disco, &puertos, ident, &d), BLQ_LIMITE);
    diag_es(&d, BLQ_LIMITE, BLQ_OP_LEER, 0, 1, ATA_CMD_IDENTIFY, ATA_ETAPA_PREVIA);
    CHECK_EQ(d.estado, 0xFF);
    CHECK_EQ(sim.escrituras_unidad, 0);
}

/* One request of n sectors: data, commands and their LBA and count. */
static void transferencia(uint64_t lba, uint32_t n)
{
    struct blq_diagnostico d;
    uint32_t esperados = (n + ATA_MAX_SECTORES - 1) / ATA_MAX_SECTORES, c;

    nuevo(0x0FFFFFFFu, lba, 1);
    patron(buf, n, n);
    CHECK_EQ(escribir(lba, n, buf, &d), BLQ_OK);
    CHECK(memcmp(sim.disco, buf, (size_t)n * BLQ_SECTOR) == 0);
    CHECK_EQ(sim.ncomandos, esperados + 1);   /* the WRITE SECTORS and one FLUSH CACHE */
    CHECK_EQ(sim.vaciados, 1);
    CHECK_EQ(sim.reg[esperados].cmd, ATA_CMD_VACIAR);
    for (c = 0; c < esperados; c++) {
        uint32_t cuenta = n - c * ATA_MAX_SECTORES < ATA_MAX_SECTORES ? n - c * ATA_MAX_SECTORES : ATA_MAX_SECTORES;

        CHECK_EQ(sim.reg[c].cmd, ATA_CMD_ESCRIBIR);
        CHECK_EQ(sim.reg[c].lba, (lba + (uint64_t)c * ATA_MAX_SECTORES) & 0x0FFFFFFFu);
        CHECK_EQ(sim.reg[c].cuenta, cuenta);
        CHECK(sim.reg[c].cuenta != 0);
        CHECK_EQ(sim.reg[c].unidad, ATA_UNIDAD_LBA | (((lba + (uint64_t)c * ATA_MAX_SECTORES) >> 24) & 0x0Fu));
    }
    sim.ncomandos = 0;
    memset(otro, 0, (size_t)n * BLQ_SECTOR);
    CHECK_EQ(leer(lba, n, otro, &d), BLQ_OK);
    CHECK(memcmp(otro, buf, (size_t)n * BLQ_SECTOR) == 0);
    CHECK_EQ(sim.ncomandos, esperados);
    for (c = 0; c < esperados; c++) {
        CHECK_EQ(sim.reg[c].cmd, ATA_CMD_LEER);
        CHECK_EQ(sim.reg[c].lba, (lba + (uint64_t)c * ATA_MAX_SECTORES) & 0x0FFFFFFFu);
    }
}

static void lectura_y_escritura_1_255_256(void)
{
    transferencia(100, 1);
    transferencia(100, 255);
    transferencia(100, 256);
    transferencia(0, 600);
    /* LBA bits 24 to 27 go in the device register. */
    transferencia(0x0FFFF000u, 256);
}

static void rango(void)
{
    struct blq_diagnostico d;

    nuevo(1000, 0, 1);
    CHECK_EQ(leer(0, 0, buf, &d), BLQ_FUERA_DE_RANGO);
    CHECK_EQ(d.fase, BLQ_FASE_RANGO);
    CHECK_EQ(leer(999, 2, buf, &d), BLQ_FUERA_DE_RANGO);
    CHECK_EQ(escribir(1000, 1, buf, &d), BLQ_FUERA_DE_RANGO);
    CHECK_EQ(sim.ncomandos, 0);
    CHECK_EQ(leer(999, 1, buf, &d), BLQ_OK);
}

/* ERR and DF in DATOS and FIN of READ SECTORS and WRITE SECTORS, in the first
 * command and in the second one of a request of 256 sectors. */
static void err_y_df_en_cada_etapa(void)
{
    static const int tipos[] = { FALLA_ERR, FALLA_DF };
    static const uint8_t cmds[] = { ATA_CMD_LEER, ATA_CMD_ESCRIBIR };
    uint32_t t, c, k;

    for (t = 0; t < 2; t++) {
        for (c = 0; c < 2; c++) {
            for (k = 0; k < 4; k++) {
                /* k: 0 DATOS of sector 7 of the first command; 1 FIN of the
                 * first command; 2 DATOS of the second; 3 FIN of the second. */
                uint32_t comando_n = k < 2 ? 0 : 1, etapa = k % 2 == 0 ? SIM_DATOS : SIM_FIN;
                struct blq_diagnostico d;
                enum blq_resultado r;

                nuevo(10000, 0, 1);
                patron(buf, 256, 1);
                falla(tipos[t], comando_n, (int)etapa, k == 0 ? 7 : 0, 0x40);
                r = cmds[c] == ATA_CMD_LEER ? leer(50, 256, buf, &d) : escribir(50, 256, buf, &d);
                CHECK_EQ(r, BLQ_ERROR_DISPOSITIVO);
                diag_es(&d, BLQ_ERROR_DISPOSITIVO, cmds[c] == ATA_CMD_LEER ? BLQ_OP_LEER : BLQ_OP_ESCRIBIR, 50,
                        256, cmds[c], etapa == SIM_DATOS ? ATA_ETAPA_DATOS : ATA_ETAPA_FIN);
                CHECK_EQ(d.estado, tipos[t] == FALLA_ERR ? ATA_DRDY | ATA_ERR : ATA_DRDY | ATA_DF);
                /* The Error register is valid and read only with ERR (ATA/ATAPI-6,
                 * 7.9.3); with DF alone it is not read (BUG-017). */
                CHECK_EQ(d.error, tipos[t] == FALLA_ERR ? 0x40 : 0);
                CHECK_EQ(d.hay_error, tipos[t] == FALLA_ERR ? 1 : 0);
                CHECK_EQ(sim.lecturas_error, tipos[t] == FALLA_ERR ? 1 : 0);
                /* The request stops at the failed command: no FLUSH CACHE. */
                CHECK_EQ(sim.ncomandos, comando_n + 1);
                CHECK_EQ(sim.vaciados, 0);
            }
        }
    }
}

/* ERR or DF left by the previous command do not stop the next one in LISTO. */
static void err_y_df_ignorados_en_listo(void)
{
    struct blq_diagnostico d;

    nuevo(10000, 0, 1);
    falla(FALLA_ERR, 0, SIM_LISTO, 0, ATA_ABRT);
    CHECK_EQ(leer(1, 1, buf, &d), BLQ_OK);
    CHECK(sim.lecturas_falla > 0);
    nuevo(10000, 0, 1);
    falla(FALLA_DF, 0, SIM_LISTO, 0, 0);
    CHECK_EQ(escribir(1, 1, buf, &d), BLQ_OK);
    CHECK(sim.lecturas_falla > 0);
    nuevo(10000, 0, 1);
    falla(FALLA_ERR, 0, SIM_PREVIA, 0, ATA_ABRT);
    CHECK_EQ(leer(1, 1, buf, &d), BLQ_OK);
    CHECK(sim.lecturas_falla > 0);
}

/* The limit of every stage: exactly ATA_LIMITE_* reads of the status, after
 * the ATA_LECTURAS_PAUSA reads of the pause where a register write precedes
 * the stage (LISTO, the first DATOS, the FIN of a command without data). */
static void limite_en_cada_etapa(void)
{
    static const struct { int etapa; uint32_t limite; uint32_t etapa_ata; } e[] = {
        { SIM_PREVIA, ATA_LIMITE_PREVIA, ATA_ETAPA_PREVIA },
        { SIM_LISTO, ATA_LIMITE_LISTO + ATA_LECTURAS_PAUSA, ATA_ETAPA_LISTO },
        { SIM_DATOS, ATA_LIMITE_DATOS + ATA_LECTURAS_PAUSA, ATA_ETAPA_DATOS },
        { SIM_FIN, ATA_LIMITE_FIN + ATA_LECTURAS_BLOQUE, ATA_ETAPA_FIN },
    };
    static const uint8_t cmds[] = { ATA_CMD_LEER, ATA_CMD_ESCRIBIR };
    uint32_t i, c;

    for (i = 0; i < 4; i++) {
        for (c = 0; c < 2; c++) {
            struct blq_diagnostico d;
            enum blq_resultado r;

            nuevo(10000, 0, 1);
            falla(e[i].etapa == SIM_LISTO && c == 0 ? FALLA_SIN_DRDY : FALLA_BSY, 0, e[i].etapa, 0, 0);
            r = cmds[c] == ATA_CMD_LEER ? leer(9, 3, buf, &d) : escribir(9, 3, buf, &d);
            CHECK_EQ(r, BLQ_LIMITE);
            diag_es(&d, BLQ_LIMITE, cmds[c] == ATA_CMD_LEER ? BLQ_OP_LEER : BLQ_OP_ESCRIBIR, 9, 3, cmds[c],
                    e[i].etapa_ata);
            CHECK_EQ(sim.lecturas_falla, e[i].limite);
            CHECK_EQ(d.hay_error, 0);
            CHECK_EQ(sim.vaciados, 0);
        }
    }
    /* FLUSH CACHE: PREVIA, LISTO and FIN, from escribir and from vaciar. */
    for (i = 0; i < 3; i++) {
        static const int sims[] = { SIM_PREVIA, SIM_LISTO, SIM_FIN };
        static const uint32_t atas[] = { ATA_ETAPA_PREVIA, ATA_ETAPA_LISTO, ATA_ETAPA_FIN };
        static const uint32_t lecturas[] = { ATA_LIMITE_PREVIA, ATA_LIMITE_LISTO + ATA_LECTURAS_PAUSA,
                                             ATA_LIMITE_FIN + ATA_LECTURAS_PAUSA };
        struct blq_diagnostico d;

        nuevo(10000, 0, 0);
        falla(FALLA_BSY, 1, sims[i], 0, 0);
        CHECK_EQ(escribir(9, 1, buf, &d), BLQ_LIMITE);
        diag_es(&d, BLQ_LIMITE, BLQ_OP_ESCRIBIR, 9, 1, ATA_CMD_VACIAR, atas[i]);
        CHECK_EQ(sim.lecturas_falla, lecturas[i]);
        nuevo(10000, 0, 1);
        falla(FALLA_BSY, 0, sims[i], 0, 0);
        CHECK_EQ(vaciar(&d), BLQ_LIMITE);
        diag_es(&d, BLQ_LIMITE, BLQ_OP_VACIAR, 0, 0, ATA_CMD_VACIAR, atas[i]);
    }
}

/* FLUSH CACHE with the write cache announced: every failure is returned. */
static void vaciado_con_cache(void)
{
    struct blq_diagnostico d;

    nuevo(10000, 0, 1);
    sim.flush_error = ATA_ABRT;
    sim.flush_estado = ATA_ERR;
    patron(buf, 2, 3);
    CHECK_EQ(escribir(20, 2, buf, &d), BLQ_ERROR_DISPOSITIVO);
    diag_es(&d, BLQ_ERROR_DISPOSITIVO, BLQ_OP_ESCRIBIR, 20, 2, ATA_CMD_VACIAR, ATA_ETAPA_FIN);
    CHECK_EQ(d.estado, ATA_DRDY | ATA_ERR);
    CHECK_EQ(d.error, ATA_ABRT);
    CHECK_EQ(sim.vaciados, 1);
    CHECK_EQ(disco.abrt_aceptados, 0);
    CHECK_EQ(vaciar(&d), BLQ_ERROR_DISPOSITIVO);
    diag_es(&d, BLQ_ERROR_DISPOSITIVO, BLQ_OP_VACIAR, 0, 0, ATA_CMD_VACIAR, ATA_ETAPA_FIN);
    /* DF too. */
    nuevo(10000, 0, 1);
    sim.flush_error = 0x01;
    sim.flush_estado = ATA_DF;
    CHECK_EQ(escribir(20, 1, buf, &d), BLQ_ERROR_DISPOSITIVO);
    CHECK_EQ(d.estado, ATA_DRDY | ATA_DF);
    CHECK_EQ(d.hay_error, 0);   /* BUG-017: DF alone, the Error register is not read */
    CHECK_EQ(sim.lecturas_error, 0);
    /* Success. */
    nuevo(10000, 0, 1);
    CHECK_EQ(escribir(20, 1, buf, &d), BLQ_OK);
    CHECK_EQ(vaciar(&d), BLQ_OK);
    CHECK_EQ(sim.vaciados, 2);
}

/* FLUSH CACHE without the write cache announced (as B in R1): it is sent,
 * an abort is accepted and recorded, any other failure is returned. */
static void vaciado_sin_cache(void)
{
    struct blq_diagnostico d;

    nuevo(10000, 0, 0);
    CHECK_EQ(escribir(20, 1, buf, &d), BLQ_OK);
    CHECK_EQ(sim.vaciados, 1);
    CHECK_EQ(disco.abrt_aceptados, 0);
    nuevo(10000, 0, 0);
    sim.flush_error = ATA_ABRT;
    sim.flush_estado = ATA_ERR;
    patron(buf, 3, 5);
    CHECK_EQ(escribir(30, 3, buf, &d), BLQ_OK);
    CHECK(memcmp(sim.disco + 30 * BLQ_SECTOR, buf, 3 * BLQ_SECTOR) == 0);
    CHECK_EQ(disco.abrt_aceptados, 1);
    diag_es(&disco.ultimo_abrt, BLQ_ERROR_DISPOSITIVO, BLQ_OP_ESCRIBIR, 30, 3, ATA_CMD_VACIAR, ATA_ETAPA_FIN);
    CHECK_EQ(disco.ultimo_abrt.error, ATA_ABRT);
    CHECK_EQ(disco.ultimo_abrt.estado, ATA_DRDY | ATA_ERR);
    CHECK_EQ(vaciar(&d), BLQ_OK);
    CHECK_EQ(disco.abrt_aceptados, 2);
    diag_es(&disco.ultimo_abrt, BLQ_ERROR_DISPOSITIVO, BLQ_OP_VACIAR, 0, 0, ATA_CMD_VACIAR, ATA_ETAPA_FIN);
    /* DF with the abort, or ERR without ABRT: returned. */
    nuevo(10000, 0, 0);
    sim.flush_error = ATA_ABRT;
    sim.flush_estado = ATA_ERR | ATA_DF;
    CHECK_EQ(escribir(30, 1, buf, &d), BLQ_ERROR_DISPOSITIVO);
    CHECK_EQ(disco.abrt_aceptados, 0);
    CHECK_EQ(d.hay_error, 1);   /* ERR with DF: the register is valid and read */
    CHECK_EQ(d.error, ATA_ABRT);
    /* DF alone with an abort value in the register (the case of BUG-017,
     * test/review/h9_disco.c): returned, with the register neither read nor
     * recorded, and not accepted as an abort. */
    nuevo(10000, 0, 0);
    sim.flush_error = ATA_ABRT;
    sim.flush_estado = ATA_DF;
    CHECK_EQ(escribir(30, 1, buf, &d), BLQ_ERROR_DISPOSITIVO);
    CHECK_EQ(d.estado, ATA_DRDY | ATA_DF);
    CHECK_EQ(d.hay_error, 0);
    CHECK_EQ(d.error, 0);
    CHECK_EQ(sim.lecturas_error, 0);
    CHECK_EQ(disco.abrt_aceptados, 0);
    nuevo(10000, 0, 0);
    sim.flush_error = 0x40;
    sim.flush_estado = ATA_ERR;
    CHECK_EQ(escribir(30, 1, buf, &d), BLQ_ERROR_DISPOSITIVO);
    CHECK_EQ(d.error, 0x40);
    CHECK_EQ(vaciar(&d), BLQ_ERROR_DISPOSITIVO);
    CHECK_EQ(disco.abrt_aceptados, 0);
}

/* escribir never gives BLQ_OK while the flush it needs fails. */
static void escribir_nunca_ok_sin_vaciado(void)
{
    static const int tipos[] = { FALLA_ERR, FALLA_DF, FALLA_BSY };
    uint32_t t, cache;

    for (cache = 0; cache < 2; cache++) {
        for (t = 0; t < 3; t++) {
            struct blq_diagnostico d;

            nuevo(10000, 0, (int)cache);
            falla(tipos[t], 1, SIM_FIN, 0, 0x10);
            CHECK(escribir(40, 1, buf, &d) != BLQ_OK);
            CHECK_EQ(ATA_FASE_COMANDO(d.fase), ATA_CMD_VACIAR);
            CHECK_EQ(d.operacion, BLQ_OP_ESCRIBIR);
        }
    }
}

/* The controlled command of h9a: an opcode the device does not implement
 * ends with ERR and ABRT and transfers nothing. */
static void comando_no_admitido(void)
{
    struct blq_diagnostico d;
    uint8_t antes[BLQ_SECTOR];

    nuevo(10000, 0, 1);
    memcpy(antes, sim.disco, BLQ_SECTOR);
    CHECK_EQ(ata_comando(&disco, 0x01, BLQ_OP_LEER, &d), BLQ_ERROR_DISPOSITIVO);
    diag_es(&d, BLQ_ERROR_DISPOSITIVO, BLQ_OP_LEER, 0, 0, 0x01, ATA_ETAPA_FIN);
    CHECK_EQ(d.estado, ATA_DRDY | ATA_ERR);
    CHECK_EQ(d.error, ATA_ABRT);
    CHECK_EQ(sim.reg[0].cmd, 0x01);
    CHECK(memcmp(antes, sim.disco, BLQ_SECTOR) == 0);
    /* The next command runs although ERR is still in the status. */
    CHECK_EQ(leer(0, 1, buf, &d), BLQ_OK);
}

/* ATA/ATAPI-6, 7.7.3: with DRQ set before the device register, the backend
 * waits (PREVIA) and never writes it. */
static void drq_antes_de_device(void)
{
    struct blq_diagnostico d;

    nuevo(10000, 0, 1);
    falla(FALLA_DRQ, 0, SIM_PREVIA, 0, 0);
    CHECK_EQ(leer(5, 1, buf, &d), BLQ_LIMITE);
    diag_es(&d, BLQ_LIMITE, BLQ_OP_LEER, 5, 1, ATA_CMD_LEER, ATA_ETAPA_PREVIA);
    CHECK_EQ(d.estado, ATA_DRDY | ATA_DRQ);
    CHECK_EQ(sim.lecturas_falla, ATA_LIMITE_PREVIA);
    CHECK_EQ(sim.escrituras_unidad, 0);
    CHECK_EQ(sim.ncomandos, 0);
}

/* 7.4.3: with DRQ set, or DRDY clear, before the command register, the
 * backend waits (LISTO) and never writes the command. */
static void drq_o_sin_drdy_antes_de_command(void)
{
    static const int tipos[] = { FALLA_DRQ, FALLA_SIN_DRDY };
    uint32_t t;

    for (t = 0; t < 2; t++) {
        struct blq_diagnostico d;

        nuevo(10000, 0, 1);
        falla(tipos[t], 0, SIM_LISTO, 0, 0);
        CHECK_EQ(escribir(5, 1, buf, &d), BLQ_LIMITE);
        diag_es(&d, BLQ_LIMITE, BLQ_OP_ESCRIBIR, 5, 1, ATA_CMD_ESCRIBIR, ATA_ETAPA_LISTO);
        CHECK_EQ(sim.lecturas_falla, ATA_LIMITE_LISTO + ATA_LECTURAS_PAUSA);
        CHECK_EQ(sim.escrituras_unidad, 1);
        CHECK_EQ(sim.ncomandos, 0);
    }
}

/* 9.5 (HPIOI1) and 9.6 (HPIOO0): the first read of the alternate status
 * after a data block is discarded. The device answers it with a transient
 * ERR that must not end the command. */
static void lectura_descartada_tras_bloque(void)
{
    struct blq_diagnostico d;

    nuevo(10000, 0, 1);
    sim.transitorio = ATA_DRDY | ATA_ERR;
    CHECK_EQ(ata_iniciar(&disco, &puertos, ident, &d), BLQ_OK);
    sim.ncomandos = 0;
    patron(buf, 3, 9);
    CHECK_EQ(escribir(70, 3, buf, &d), BLQ_OK);
    memset(otro, 0, 3 * BLQ_SECTOR);
    CHECK_EQ(leer(70, 3, otro, &d), BLQ_OK);
    CHECK(memcmp(otro, buf, 3 * BLQ_SECTOR) == 0);
    CHECK_EQ(sim.ncomandos, 3);   /* WRITE SECTORS, FLUSH CACHE, READ SECTORS */
}

/* 8.15.29: words 60 and 61 give the number of sectors, at most 0FFFFFFFh.
 * The last valid LBA is 0FFFFFFEh; the next one never reaches the device. */
static void lba28(void)
{
    static const uint32_t palabras[] = { 0xFFFFFFFFu, 0x10000000u, 0x0FFFFFFFu };
    uint32_t k;

    for (k = 0; k < 3; k++) {
        struct blq_diagnostico d;

        nuevo(palabras[k], 0x0FFFFF00u, 1);
        CHECK_EQ(disco.sectores, 0x0FFFFFFFu);
        patron(buf, 1, k);
        CHECK_EQ(escribir(0x0FFFFFFEu, 1, buf, &d), BLQ_OK);
        CHECK_EQ(sim.reg[0].lba, 0x0FFFFFFEu);
        CHECK_EQ(sim.reg[0].unidad, ATA_UNIDAD_LBA | 0x0Fu);
        sim.ncomandos = 0;
        CHECK_EQ(leer(0x0FFFFFFEu, 1, otro, &d), BLQ_OK);
        CHECK(memcmp(otro, buf, BLQ_SECTOR) == 0);
        sim.ncomandos = 0;
        CHECK_EQ(leer(0x0FFFFFFFu, 1, otro, &d), BLQ_FUERA_DE_RANGO);
        CHECK_EQ(escribir(0x0FFFFFFFu, 1, buf, &d), BLQ_FUERA_DE_RANGO);
        CHECK_EQ(leer(0x0FFFFFFEu, 2, otro, &d), BLQ_FUERA_DE_RANGO);
        CHECK_EQ(sim.ncomandos, 0);
    }
}

int main(void)
{
    sim.disco = ASIGNADO(calloc(VENTANA, BLQ_SECTOR));
    buf = ASIGNADO(malloc(1024 * BLQ_SECTOR));
    otro = ASIGNADO(malloc(1024 * BLQ_SECTOR));
    PRUEBA(identify);
    PRUEBA(lectura_y_escritura_1_255_256);
    PRUEBA(rango);
    PRUEBA(err_y_df_en_cada_etapa);
    PRUEBA(err_y_df_ignorados_en_listo);
    PRUEBA(limite_en_cada_etapa);
    PRUEBA(vaciado_con_cache);
    PRUEBA(vaciado_sin_cache);
    PRUEBA(escribir_nunca_ok_sin_vaciado);
    PRUEBA(comando_no_admitido);
    PRUEBA(drq_antes_de_device);
    PRUEBA(drq_o_sin_drdy_antes_de_command);
    PRUEBA(lectura_descartada_tras_bloque);
    PRUEBA(lba28);
    free(sim.disco);
    free(buf);
    free(otro);
    return PRUEBA_FIN();
}
