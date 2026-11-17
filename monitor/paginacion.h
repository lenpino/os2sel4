/*
 * Per-thread guest paging (Spec S10, R2; D-49, D-205). Standalone C, without
 * seL4: fills the page directory and the table of a thread, which the monitor
 * writes through the host window before the first entry to the guest and
 * never changes again (invariant of D-205). 32-bit paging with 4 MB pages
 * (CR4.PSE), no PAE; every mapping is the identity except the thread-local
 * page. Entry format: Intel SDM, vol. 3A, section 4.3.
 */

#pragma once

#include <stdint.h>

#define PAG_ENTRADAS 1024u
#define PAG_P 0x01u
#define PAG_RW 0x02u
#define PAG_US 0x04u
#define PAG_A 0x20u
#define PAG_D 0x40u
#define PAG_PS 0x80u

/* GDT region (D-205): 0xF000_0000 – 0xF03F_FFFF, supervisor, read-only. */
#define PAG_GDT_REGION 0xF0000000u
/*
 * Block of the LDT (Spec H6b, R3; D-275): 0xFFC0_0000 – 0xFFFF_FFFF,
 * supervisor and read-only like the GDT, so that the CPU reads the
 * descriptors at LDT_BASE (ldt.h). The EPT only has the LDT region in it.
 */
#define PAG_LDT_REGION 0xFFC00000u

/* Offsets inside the per-thread block of os2proc.thread_start (D-205). */
#define PAG_BLOQUE_TABLA 0x1000u
#define PAG_BLOQUE_TLM 0x2000u

/*
 * Fills dir and tabla for the block at pgdir and the thread-local page tlm,
 * with identity mappings up to limite (D-16; exclusive, a multiple of 4 MB):
 *   [0, limite) except the 4 MB block of tlm: PDE of 4 MB, P RW US PS A D;
 *   the 4 MB block of tlm: PDE to tabla (at pgdir + 0x1000), P RW US A, and
 *     PTEs P RW US A D, identity except tlm -> pgdir + 0x2000;
 *   0xF000_0000 – 0xF03F_FFFF: PDE of 4 MB, P PS A D (US = 0, RW = 0);
 *   0xFFC0_0000 – 0xFFFF_FFFF (the LDT, Spec H6b, R3): the same;
 *   the rest of the system region: not present.
 * Returns 0, or -1 if pgdir is 0, pgdir or tlm are not page aligned, tlm is
 * not below limite or limite is not a multiple of 4 MB at most 0xF000_0000.
 */
int paginacion_llenar(uint32_t dir[PAG_ENTRADAS], uint32_t tabla[PAG_ENTRADAS], uint32_t pgdir, uint32_t tlm,
                      uint32_t limite);
