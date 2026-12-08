/*
 * seL4 VSpace primitives for x86_64 (Spec SP, R2; D-181). See sel4arch.h.
 *
 * Four-level paging: PML4 (VSpace root), PDPT, page directory and page
 * table, with the default attributes of seL4. The failed lookup level is the
 * number of address bits left to resolve (39, 30 or 21).
 */

#include <sel4/sel4.h>
#include <sel4/arch/mapping.h>

#include "sel4arch.h"

/* ELF machine of x86-64 (System V ABI, AMD64 supplement). */
#define EM_X86_64 62

_Static_assert(sizeof(struct sel4arch_context) == sizeof(seL4_UserContext),
               "SEL4ARCH_CONTEXT_WORDS no coincide con seL4_UserContext");

seL4_Word sel4arch_frame_type(void)
{
    return seL4_X86_4K;
}

seL4_Word sel4arch_vspace_type(void)
{
    return seL4_X64_PML4Object;
}

seL4_Error sel4arch_vspace_assign(seL4_CPtr vspace)
{
    return seL4_X86_ASIDPool_Assign(seL4_CapInitThreadASIDPool, vspace);
}

seL4_Error sel4arch_page_map(seL4_CPtr frame, seL4_CPtr vspace, seL4_Word vaddr, seL4_CapRights_t rights)
{
    return seL4_X86_Page_Map(frame, vspace, vaddr, rights, seL4_X86_Default_VMAttributes);
}

/* Device memory: caching disabled (the VGA text buffer of Spec H8, R3; the
 * probe of R1 read back what it wrote with this attribute). */
seL4_Error sel4arch_page_map_device(seL4_CPtr frame, seL4_CPtr vspace, seL4_Word vaddr, seL4_CapRights_t rights)
{
    return seL4_X86_Page_Map(frame, vspace, vaddr, rights, seL4_X86_CacheDisabled);
}

seL4_Error sel4arch_page_unmap(seL4_CPtr frame)
{
    return seL4_X86_Page_Unmap(frame);
}

seL4_Error sel4arch_table_for_lookup(seL4_Word *type)
{
    seL4_Word nivel = seL4_MappingFailedLookupLevel();

    *type = nivel == SEL4_MAPPING_LOOKUP_NO_PDPT ? seL4_X86_PDPTObject
          : nivel == SEL4_MAPPING_LOOKUP_NO_PD   ? seL4_X86_PageDirectoryObject
                                                 : seL4_X86_PageTableObject;
    return seL4_NoError;
}

seL4_Error sel4arch_table_map(seL4_Word type, seL4_CPtr table, seL4_CPtr vspace, seL4_Word vaddr)
{
    switch (type) {
    case seL4_X86_PDPTObject:
        return seL4_X86_PDPT_Map(table, vspace, vaddr, seL4_X86_Default_VMAttributes);
    case seL4_X86_PageDirectoryObject:
        return seL4_X86_PageDirectory_Map(table, vspace, vaddr, seL4_X86_Default_VMAttributes);
    case seL4_X86_PageTableObject:
        return seL4_X86_PageTable_Map(table, vspace, vaddr, seL4_X86_Default_VMAttributes);
    default:
        return seL4_IllegalOperation;
    }
}

seL4_Error sel4arch_table_unmap(seL4_Word type, seL4_CPtr table)
{
    switch (type) {
    case seL4_X86_PDPTObject:
        return seL4_X86_PDPT_Unmap(table);
    case seL4_X86_PageDirectoryObject:
        return seL4_X86_PageDirectory_Unmap(table);
    case seL4_X86_PageTableObject:
        return seL4_X86_PageTable_Unmap(table);
    default:
        return seL4_IllegalOperation;
    }
}

uint16_t sel4arch_elf_machine(void)
{
    return EM_X86_64;
}

/* The context is copied word by word: it is not accessed through a seL4_UserContext pointer. */
seL4_Error sel4arch_thread_regs(struct sel4arch_context *ctx, seL4_Word ip, seL4_Word sp, seL4_Word arg0)
{
    seL4_UserContext regs;
    const seL4_Word *w = (const seL4_Word *)&regs;
    unsigned i;

    for (i = 0; i < SEL4ARCH_CONTEXT_WORDS; i++)
        ((seL4_Word *)&regs)[i] = 0;
    regs.rip = ip;
    regs.rsp = sp;
    regs.rdi = arg0;
    for (i = 0; i < SEL4ARCH_CONTEXT_WORDS; i++)
        ctx->w[i] = w[i];
    return seL4_NoError;
}

seL4_Error sel4arch_thread_write(seL4_CPtr tcb, const struct sel4arch_context *ctx)
{
    seL4_UserContext regs;
    unsigned i;

    for (i = 0; i < SEL4ARCH_CONTEXT_WORDS; i++)
        ((seL4_Word *)&regs)[i] = ctx->w[i];
    return seL4_TCB_WriteRegisters(tcb, 0, 0, SEL4ARCH_CONTEXT_WORDS, &regs);
}
