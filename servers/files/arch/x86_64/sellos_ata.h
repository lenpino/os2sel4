/*
 * The parts of a request inside the ATA PIO driver (Spec SB, 3.3; sellos.h).
 * Two layers around the driver, whose code does not change: one over the port
 * accesses, which tells the waits from the copies, and one over the block
 * operations, which marks where each one begins and ends.
 */

#pragma once

#include "ata_pio.h"
#include "ata_puertos.h"

/* ata_puertos_sel4 and ata_iniciar with the layers: disco.c calls them in their place (sellos.cmake). */
void sellos_ata_puertos(struct ata_puertos *io);
enum blq_resultado sellos_ata_iniciar(struct ata_disco *d, const struct ata_puertos *io, uint16_t id[ATA_ID_PALABRAS],
                                      struct blq_diagnostico *diag);
