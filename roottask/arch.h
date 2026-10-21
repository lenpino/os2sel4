/*
 * Architecture interface of the root task (Spec SP, R3; D-181, D-182):
 * guest space, vCPU, I/O ports and the S1 probe. Implemented in
 * arch/<arch>/, chosen by CMake.
 *
 * The functions that only wrap seL4 invocations return seL4_Error (precision
 * of D-182), so that the neutral code keeps the error number in its COM2
 * messages and converts it to a status.
 */

#pragma once

#include <sel4/sel4.h>
#include <stdint.h>

struct tarea;

/*
 * 1 if the configuration can run guests (OS/2 tasks with a guest space and
 * vCPUs), 0 otherwise. The other guest functions are only called if it
 * returns 1.
 */
int arch_guest_supported(void);

/*
 * Creates the root of the guest space of t (from its Untyped), assigns it to
 * the ASID pool and leaves it in t->guest_space. Wraps seL4: returns its error.
 */
seL4_Error arch_guest_space_create(struct tarea *t);

/*
 * Creates the vCPU of thread tid of t, binds it to tcb, sets the guest space
 * root in tcb and copies the vCPU to GEN_SLOT_VCPU(tid) of the task (D-95);
 * the original goes to the auxiliary CNode. Wraps seL4: returns its error.
 */
seL4_Error arch_guest_thread_bind(struct tarea *t, uint32_t tid, seL4_CPtr tcb);

/*
 * Issues the I/O port cap [first, last] in slot of cnode (radix bits).
 * Wraps seL4: returns its error.
 */
seL4_Error arch_ioports_grant(seL4_Word first, seL4_Word last, seL4_CPtr cnode, seL4_Word slot, seL4_Word bits);

/*
 * Issues the handler of the interrupt of servers.toml (irq = { ioapic, pin },
 * Spec ST) in slot of the root CNode: edge-triggered and active high, as the
 * timer of the time server. Wraps seL4: returns its error.
 */
seL4_Error arch_irq_grant(seL4_Word ioapic, seL4_Word pin, seL4_CPtr slot);

/*
 * Frequency of the counter of lib/clock that the kernel reports at boot, in
 * MHz, or 0 if it does not (x86_64: the TSC frequency of the extra boot info,
 * as a contrast of the calibration of time; D-189).
 */
uint32_t arch_counter_mhz(seL4_BootInfo *bi);

/* Hardware probe of S1 (VT-x in B); prints its result on COM2. */
void arch_probe(seL4_BootInfo *bi);
