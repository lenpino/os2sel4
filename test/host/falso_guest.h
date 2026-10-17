/*
 * Fake guest memory for the host tests (Spec S2, R7). Regions are mapped
 * with their write permission; the rest is unmapped.
 */

#ifndef FALSO_GUEST_H
#define FALSO_GUEST_H

#include <stdint.h>

void fg_reiniciar(void);

/* Maps [base, base + tam) zeroed and returns its host memory. */
uint8_t *fg_mapear(uint32_t base, uint32_t tam, int escribible);

/* Changes the write permission of the region starting at base. */
void fg_escribible(uint32_t base, int escribible);

/* Host memory of a mapped guest address. */
uint8_t *fg_ptr(uint32_t dir);

uint32_t fg_leer32(uint32_t dir);
void fg_escribir32(uint32_t dir, uint32_t valor);

#endif /* FALSO_GUEST_H */
