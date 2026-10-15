/*
 * GDT de cada hilo (Spec S4, "Arranque de un hilo"; D-15, D-17, D-76, D-88).
 * C autónomo, sin seL4: se prueba en el host. Formato de los descriptores de
 * segmento: Intel SDM, vol. 3A, sección 3.4.5.
 */

#pragma once

#include <stdint.h>

#define GDT_BASE 0xF0000000u      /* + tid × GDT_PASO (D-76) */
#define GDT_PASO 0x2000u
#define GDT_ENTRADAS 1024u        /* dos páginas (D-17) */
#define GDT_LIMITE 0x1FFFu        /* GDTR.limit */

/* Selectores de D-17 y TR de D-87. */
#define SEL_DATOS 0x53u
#define SEL_CODIGO 0x5Bu
#define SEL_TIB 0x150Bu
#define SEL_TR 0x08u
#define TIB_LIMITE 0x30u

/* Dirección de la GDT del hilo tid en el espacio del invitado. */
static inline uint32_t gdt_base(uint32_t tid)
{
    return GDT_BASE + tid * GDT_PASO;
}

/*
 * Descriptor de segmento de 8 bytes: base de 32 bits, límite de 20 bits,
 * byte de acceso (P, DPL, S y tipo) y los cuatro bits altos (G, D/B, L, AVL).
 */
uint64_t gdt_descriptor(uint32_t base, uint32_t limite, uint32_t acceso, uint32_t flags);

/*
 * Llena las 1024 entradas de la GDT de D-88: 0x5B y 0x53 planos con DPL 3 y
 * 0x150B de datos con base tib, límite 0x30 y granularidad de byte, todas con
 * el bit accessed (D-15). El resto queda en cero.
 */
void gdt_llenar(uint64_t gdt[GDT_ENTRADAS], uint32_t tib);
