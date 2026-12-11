/*
 * The port accesses of the ATA PIO backend on seL4 (ata_puertos.c).
 */

#pragma once

#include <stdint.h>

#include "ata_pio.h"

/* Fills io with the seL4 accesses to the ports of the primary channel. */
void ata_puertos_sel4(struct ata_puertos *io);

/* Port accesses that seL4 refused since the start. */
uint32_t ata_puertos_fallas(void);
