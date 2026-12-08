/*
 * seL4 VSpace primitives (Spec SP, R2; D-181, D-182): paging objects and
 * levels, mapping and unmapping of frames and tables, ASID, attributes, ELF
 * machine and initial registers of a thread. Used by the root task and the
 * memory server. The implementation is in arch/<arch>/, chosen by CMake.
 *
 * Every function returns the seL4_Error of the invocation it wraps, unless
 * stated otherwise. Mappings use the default attributes of the architecture.
 */

#pragma once

#include <sel4/sel4.h>
#include <stdint.h>

#include "sel4arch_arch.h"

/*
 * Register context of a thread, opaque to neutral code: as large as the
 * register context of seL4 (SEL4ARCH_CONTEXT_WORDS words).
 */
struct sel4arch_context {
    seL4_Word w[SEL4ARCH_CONTEXT_WORDS];
};

/* Object type of a 4 KB frame (returns the type, not an error). */
seL4_Word sel4arch_frame_type(void);

/* Object type of the root of a VSpace (returns the type, not an error). */
seL4_Word sel4arch_vspace_type(void);

/* Assigns the VSpace root to the initial ASID pool. */
seL4_Error sel4arch_vspace_assign(seL4_CPtr vspace);

/* Maps frame at vaddr of vspace with rights. */
seL4_Error sel4arch_page_map(seL4_CPtr frame, seL4_CPtr vspace, seL4_Word vaddr, seL4_CapRights_t rights);

/* Maps a frame of device memory at vaddr of vspace with rights, with the
 * caching that device memory needs (Spec H8, R3: uncached on x86_64). */
seL4_Error sel4arch_page_map_device(seL4_CPtr frame, seL4_CPtr vspace, seL4_Word vaddr, seL4_CapRights_t rights);

/* Unmaps frame. */
seL4_Error sel4arch_page_unmap(seL4_CPtr frame);

/*
 * Leaves in *type the type of the table that is missing after
 * sel4arch_page_map returned seL4_FailedLookup. It reads the failed lookup
 * level from the IPC buffer: it must be called right after that
 * sel4arch_page_map, with no other seL4 invocation in between. Returns
 * seL4_NoError.
 */
seL4_Error sel4arch_table_for_lookup(seL4_Word *type);

/* Maps table, of type (one of those of sel4arch_table_for_lookup), at vaddr of vspace. */
seL4_Error sel4arch_table_map(seL4_Word type, seL4_CPtr table, seL4_CPtr vspace, seL4_Word vaddr);

/* Unmaps table, of type. */
seL4_Error sel4arch_table_unmap(seL4_Word type, seL4_CPtr table);

/* e_machine accepted by the ELF loader (returns the value, not an error). */
uint16_t sel4arch_elf_machine(void);

/*
 * Zeroes ctx and sets the instruction pointer, the stack pointer and the
 * first argument register. Returns seL4_NoError.
 */
seL4_Error sel4arch_thread_regs(struct sel4arch_context *ctx, seL4_Word ip, seL4_Word sp, seL4_Word arg0);

/* Writes ctx in the registers of tcb (without resuming it). */
seL4_Error sel4arch_thread_write(seL4_CPtr tcb, const struct sel4arch_context *ctx);
