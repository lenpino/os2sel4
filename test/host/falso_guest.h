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

/*
 * Called at the start of every gen_guest_check, when set; fg_reiniciar clears
 * it. A test uses it to stop a dispatching thread at that point (BUG-004).
 */
extern void (*fg_al_comprobar)(uint32_t addr, uint32_t n, int write);

#endif /* FALSO_GUEST_H */
