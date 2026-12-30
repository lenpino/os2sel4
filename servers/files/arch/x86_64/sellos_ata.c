/*
 * The parts of a request inside the ATA PIO driver (see sellos_ata.h).
 *
 * Wait: from the first read of the alternate status of a block operation to
 * the last one before the data, with the register writes in between. Copy:
 * from the first data word of a sector to the status read that follows its
 * last word; the counter is read once per sector and not once per word.
 * Flush: from the FLUSH CACHE command to the last status read of its block
 * operation. What is left of the service time is not hidden: the host script
 * writes it as «rest».
 */

#include "sellos_ata.h"

#include "clock.h"
#include "sellos.h"

enum estado { FUERA, ESPERA, COPIA };

static struct ata_puertos real;
static struct blq_dispositivo debajo;
static enum estado estado;
static uint64_t desde;        /* COPIA: its start; ESPERA: the last status read */
static uint32_t vaciando, cuenta;

static uint8_t in8(void *ctx, uint16_t puerto)
{
    uint8_t v;
    uint64_t t;

    if (puerto != ATA_CONTROL)
        return real.in8(ctx, puerto);
    if (estado != ESPERA) {
        t = clock_arch_counter();
        if (estado == COPIA)
            sellos_partes.copia += t - desde;
        sellos_lectura(t);
        estado = ESPERA;
        desde = t;
    }
    v = real.in8(ctx, puerto);
    t = clock_arch_counter();
    sellos_lectura(t);
    if (vaciando)
        sellos_partes.vaciado += t - desde;
    else
        sellos_partes.espera += t - desde;
    desde = t;
    return v;
}

static void out8(void *ctx, uint16_t puerto, uint8_t v)
{
    if (puerto == ATA_CONTEO)
        cuenta = v;
    if (puerto == ATA_COMANDO) {
        vaciando = v == ATA_CMD_VACIAR;
        if (v == ATA_CMD_LEER)
            sellos_partes.leidos += cuenta;
        else if (v == ATA_CMD_ESCRIBIR)
            sellos_partes.escritos += cuenta;
    }
    real.out8(ctx, puerto, v);
}

static void copia(void)
{
    if (estado == COPIA)
        return;
    estado = COPIA;
    desde = clock_arch_counter();
    sellos_lectura(desde);
}

static uint16_t in16(void *ctx, uint16_t puerto)
{
    copia();
    return real.in16(ctx, puerto);
}

static void out16(void *ctx, uint16_t puerto, uint16_t v)
{
    copia();
    real.out16(ctx, puerto, v);
}

void sellos_ata_puertos(struct ata_puertos *io)
{
    ata_puertos_sel4(io);
    real = *io;
    io->in8 = in8;
    io->out8 = out8;
    io->in16 = in16;
    io->out16 = out16;
}

/* Between two block operations nothing is a wait. */
static void fuera(void)
{
    estado = FUERA;
    vaciando = 0;
}

static enum blq_resultado leer(void *ctx, uint64_t lba, uint32_t n, uint8_t *buf, struct blq_diagnostico *diag)
{
    enum blq_resultado r;

    fuera();
    r = debajo.leer(ctx, lba, n, buf, diag);
    fuera();
    return r;
}

static enum blq_resultado escribir(void *ctx, uint64_t lba, uint32_t n, const uint8_t *buf,
                                   struct blq_diagnostico *diag)
{
    enum blq_resultado r;

    fuera();
    r = debajo.escribir(ctx, lba, n, buf, diag);
    fuera();
    return r;
}

static enum blq_resultado vaciar(void *ctx, struct blq_diagnostico *diag)
{
    enum blq_resultado r;

    fuera();
    r = debajo.vaciar(ctx, diag);
    fuera();
    return r;
}

enum blq_resultado sellos_ata_iniciar(struct ata_disco *d, const struct ata_puertos *io, uint16_t id[ATA_ID_PALABRAS],
                                      struct blq_diagnostico *diag)
{
    enum blq_resultado r = ata_iniciar(d, io, id, diag);

    debajo = d->dispositivo;
    d->dispositivo.leer = leer;
    d->dispositivo.escribir = escribir;
    d->dispositivo.vaciar = vaciar;
    return r;
}
