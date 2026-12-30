/* The disks of sut.h, for the side of the server. */

#pragma once

#include "bloques.h"
#include "sut.h"

#ifndef PLANTILLA
#define PLANTILLA "test/fixtures/h9/plantilla"
#endif

void device_init(void);
/* The request number n of the disk k. */
enum blq_resultado device_do(struct disk *k, unsigned n, enum blq_operacion op, uint64_t lba, uint32_t count,
                             uint8_t *into, const uint8_t *from, struct blq_diagnostico *diag);
