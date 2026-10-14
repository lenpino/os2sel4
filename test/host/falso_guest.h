/*
 * Memoria falsa del invitado para las pruebas en el host (Spec S2, R7). Se
 * mapean regiones con su permiso de escritura; el resto no está mapeado.
 */

#ifndef FALSO_GUEST_H
#define FALSO_GUEST_H

#include <stdint.h>

void fg_reiniciar(void);

/* Mapea [base, base + tam) en cero y devuelve su memoria en el host. */
uint8_t *fg_mapear(uint32_t base, uint32_t tam, int escribible);

/* Cambia el permiso de escritura de la región que empieza en base. */
void fg_escribible(uint32_t base, int escribible);

/* Memoria en el host de una dirección mapeada del invitado. */
uint8_t *fg_ptr(uint32_t dir);

uint32_t fg_leer32(uint32_t dir);
void fg_escribir32(uint32_t dir, uint32_t valor);

#endif /* FALSO_GUEST_H */
