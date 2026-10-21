/*
 * Root task on x86_64 (Spec SP, R3; D-181). See arch.h.
 *
 * Guest space: EPT PML4 and VT-x vCPU, only with CONFIG_VTX (configuration
 * B); without it the guest functions are not called (arch_guest_supported
 * returns 0) and answer seL4_IllegalOperation. I/O ports: IOPortControl.
 * Interrupts (Spec ST): IOAPIC pins; TSC frequency of the extra boot info.
 */

#include <sel4/sel4.h>

#include "alloc.h"
#include "arch.h"
#include "gen_cspace.h"
#include "tareas.h"
#include "vtx_probe.h"

seL4_Error arch_guest_space_create(struct tarea *t)
{
#ifdef CONFIG_VTX
    seL4_Error err = tarea_obj(t, seL4_X86_EPTPML4Object, 0, &t->guest_space);

    if (err == seL4_NoError)
        err = seL4_X86_ASIDPool_Assign(seL4_CapInitThreadASIDPool, t->guest_space);
    return err;
#else
    (void)t;
    return seL4_IllegalOperation;
#endif
}

seL4_Error arch_guest_thread_bind(struct tarea *t, uint32_t tid, seL4_CPtr tcb)
{
#ifdef CONFIG_VTX
    seL4_CPtr vcpu;
    seL4_Error err = tarea_obj(t, seL4_X86_VCPUObject, 0, &vcpu);

    if (err != seL4_NoError)
        return err;
    err = seL4_X86_VCPU_SetTCB(vcpu, tcb);
    if (err == seL4_NoError)
        err = seL4_TCB_SetEPTRoot(tcb, t->guest_space);
    /* Copy for the monitor (D-95); the original stays in the auxiliary CNode. */
    if (err == seL4_NoError)
        err = seL4_CNode_Copy(t->cnode, GEN_SLOT_VCPU(tid), t->cnode_bits, seL4_CapInitThreadCNode, vcpu, ROOT_DEPTH,
                              seL4_AllRights);
    if (err == seL4_NoError)
        err = tarea_guardar(t, vcpu);
    else
        tarea_soltar(vcpu);
    return err;
#else
    (void)t;
    (void)tid;
    (void)tcb;
    return seL4_IllegalOperation;
#endif
}

seL4_Error arch_ioports_grant(seL4_Word first, seL4_Word last, seL4_CPtr cnode, seL4_Word slot, seL4_Word bits)
{
    return seL4_X86_IOPortControl_Issue(seL4_CapIOPortControl, first, last, cnode, slot, bits);
}

seL4_Error arch_irq_grant(seL4_Word ioapic, seL4_Word pin, seL4_CPtr slot)
{
    /* vector: offset in the range of user IRQs; one per handler issued. */
    static seL4_Word vector;
    seL4_Error err = seL4_IRQControl_GetIOAPIC(seL4_CapIRQControl, seL4_CapInitThreadCNode, slot, ROOT_DEPTH,
                                               ioapic, pin, 0, 0, vector);

    if (err == seL4_NoError)
        vector++;
    return err;
}

uint32_t arch_counter_mhz(seL4_BootInfo *bi)
{
    /* The extra boot info follows the boot info frame: chunks with a header. */
    const uint8_t *p = (const uint8_t *)bi + (1u << seL4_PageBits);
    seL4_Word off = 0;

    while (off + sizeof(seL4_BootInfoHeader) <= bi->extraLen) {
        const seL4_BootInfoHeader *h = (const seL4_BootInfoHeader *)(p + off);

        if (h->len < sizeof *h || off + h->len > bi->extraLen)
            break;
        if (h->id == SEL4_BOOTINFO_HEADER_X86_TSC_FREQ && h->len >= sizeof *h + sizeof(uint32_t))
            return *(const uint32_t *)(h + 1);
        off += h->len;
    }
    return 0;
}

void arch_probe(seL4_BootInfo *bi)
{
#ifdef CONFIG_VTX
    vtx_probe(bi);
#else
    (void)bi;
#endif
}
