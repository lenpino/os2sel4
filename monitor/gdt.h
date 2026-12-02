/*
 * Per-thread GDT (Spec S4, "Arranque de un hilo"; D-15, D-17, D-76, D-88).
 * Standalone C, without seL4: tested in the host. Segment descriptor format:
 * Intel SDM, vol. 3A, section 3.4.5.
 */

#pragma once

#include <stdint.h>

#include "selectores.h"   /* SEL_DATOS and SEL_CODIGO (D-88) */

#define GDT_BASE 0xF0000000u      /* + tid × GDT_PASO (D-76) */
#define GDT_PASO 0x2000u
#define GDT_ENTRADAS 1024u        /* two pages (D-17) */
#define GDT_LIMITE 0x1FFFu        /* GDTR.limit */

/* D-17 selectors (the flat ones in lib/selectores) and D-87 TR. */
#define SEL_TIB 0x150Bu
#define SEL_TR 0x08u
#define TIB_LIMITE 0x30u
/*
 * LDT of the process (Spec H6b, R3; D-275, D-278): a system entry of every
 * GDT, the selector that LDTR holds. Observed with SLDT in ArcaOS, probe LDTD
 * (docs/fuentes.md, «Selector de la LDT en la GDT»).
 */
#define SEL_LDT 0x1528u

/* Address of the GDT of thread tid in the guest space. */
static inline uint32_t gdt_base(uint32_t tid)
{
    return GDT_BASE + tid * GDT_PASO;
}

/*
 * 8-byte segment descriptor: 32-bit base, 20-bit limit, access byte (P, DPL,
 * S and type) and the four high bits (G, D/B, L, AVL).
 */
uint64_t gdt_descriptor(uint32_t base, uint32_t limite, uint32_t acceso, uint32_t flags);

/*
 * Fills the 1024 entries of the D-88 GDT: flat 0x5B and 0x53 with DPL 3 and
 * 0x150B data with base tib, limit 0x30 and byte granularity, all with the
 * accessed bit (D-15); and SEL_LDT, the LDT of the process (LDT_BASE, limit
 * LDT_LIMITE, DPL 0; Spec H6b, R3). The rest stays zero.
 */
void gdt_llenar(uint64_t gdt[GDT_ENTRADAS], uint32_t tib);

/*
 * The descriptor that gdt_llenar writes at entry indice for a thread with
 * that tib, or 0 (Spec H7b, R1): monitor.context validates a selector of the
 * GDT with it, without reading the GDT through the host window (rule A8.1).
 * gdt_llenar writes every entry with it, so there is one source.
 */
uint64_t gdt_entrada(uint32_t indice, uint32_t tib);
