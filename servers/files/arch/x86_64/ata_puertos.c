/*
 * The port accesses of the ATA PIO backend on seL4 (see ata_pio.h). The
 * caps come from the ioports of the files entry in the servers.toml of the
 * image (test/h9a/servers.toml): range 0 is 0x1F0 to 0x1F7 and range 1 is
 * 0x3F6. A failed access reads as 0xFF or 0xFFFF and is counted; the logic
 * then ends the phase by its limit.
 */

#include <sel4/sel4.h>

#include "ata_puertos.h"
#include "gen_cspace.h"

#define CAP_CANAL GEN_SLOT_IOPORT_RANGE(0)
#define CAP_CONTROL GEN_SLOT_IOPORT_RANGE(1)

static uint32_t fallas;

static seL4_CPtr cap(uint16_t puerto)
{
    return puerto == ATA_CONTROL ? CAP_CONTROL : CAP_CANAL;
}

static uint8_t in8(void *ctx, uint16_t puerto)
{
    seL4_X86_IOPort_In8_t r = seL4_X86_IOPort_In8(cap(puerto), puerto);

    (void)ctx;
    if (r.error != seL4_NoError) {
        fallas++;
        return 0xFF;
    }
    return r.result;
}

static void out8(void *ctx, uint16_t puerto, uint8_t v)
{
    (void)ctx;
    if (seL4_X86_IOPort_Out8(cap(puerto), puerto, v) != seL4_NoError)
        fallas++;
}

static uint16_t in16(void *ctx, uint16_t puerto)
{
    seL4_X86_IOPort_In16_t r = seL4_X86_IOPort_In16(cap(puerto), puerto);

    (void)ctx;
    if (r.error != seL4_NoError) {
        fallas++;
        return 0xFFFF;
    }
    return r.result;
}

static void out16(void *ctx, uint16_t puerto, uint16_t v)
{
    (void)ctx;
    if (seL4_X86_IOPort_Out16(cap(puerto), puerto, v) != seL4_NoError)
        fallas++;
}

void ata_puertos_sel4(struct ata_puertos *io)
{
    io->ctx = 0;
    io->in8 = in8;
    io->out8 = out8;
    io->in16 = in16;
    io->out16 = out16;
}

uint32_t ata_puertos_fallas(void)
{
    return fallas;
}
