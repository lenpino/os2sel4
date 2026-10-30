/*
 * Initial vCPU state of every thread (Spec S4, "Estado inicial del vCPU";
 * D-75, D-87). Standalone C, without seL4: produces the list of fields and
 * values that the monitor writes with seL4_X86_VCPU_WriteVMCS. Field
 * encoding: Intel SDM, vol. 3D, appendix B; access rights: vol. 3C, section
 * 24.4.1; secondary controls: section 24.6.2.
 */

#pragma once

#include <stdint.h>

/* Control fields and exit data fields. */
#define VMCS_PRIMARY_CONTROLS 0x4002u
#define VMCS_EXCEPTION_BITMAP 0x4004u
#define VMCS_ENTRY_INTERRUPT_INFO 0x4016u
#define VMCS_SECONDARY_CONTROLS 0x401Eu
#define VMCS_INSTRUCTION_ERROR 0x4400u
#define VMCS_EXIT_INTERRUPT_INFO 0x4404u
#define VMCS_EXIT_INTERRUPT_ERROR 0x4406u
#define VMCS_EXIT_INSTRUCTION_LENGTH 0x440Cu
#define VMCS_GUEST_PHYSICAL 0x2400u
#define VMCS_EXIT_QUALIFICATION 0x6400u

/* Guest state: selector, limit, rights and base per segment. */
#define VMCS_ES_SELECTOR 0x0800u
#define VMCS_CS_SELECTOR 0x0802u
#define VMCS_SS_SELECTOR 0x0804u
#define VMCS_DS_SELECTOR 0x0806u
#define VMCS_FS_SELECTOR 0x0808u
#define VMCS_GS_SELECTOR 0x080Au
#define VMCS_LDTR_SELECTOR 0x080Cu
#define VMCS_TR_SELECTOR 0x080Eu
#define VMCS_ES_LIMIT 0x4800u       /* + 2 per segment, in the same order */
#define VMCS_GDTR_LIMIT 0x4810u
#define VMCS_IDTR_LIMIT 0x4812u
#define VMCS_ES_ACCESS 0x4814u      /* + 2 per segment */
#define VMCS_INTERRUPTIBILITY 0x4824u
#define VMCS_ACTIVITY 0x4826u
#define VMCS_EFER 0x2806u
#define VMCS_CR0 0x6800u
#define VMCS_CR3 0x6802u
#define VMCS_CR4 0x6804u
#define VMCS_ES_BASE 0x6806u        /* + 2 per segment */
#define VMCS_GDTR_BASE 0x6816u
#define VMCS_IDTR_BASE 0x6818u
#define VMCS_DR7 0x681Au
#define VMCS_RSP 0x681Cu
#define VMCS_RIP 0x681Eu
#define VMCS_RFLAGS 0x6820u
#define VMCS_PENDING_DEBUG 0x6822u

/* Order of the segments in the encoding. */
enum vmcs_segmento { SEG_ES, SEG_CS, SEG_SS, SEG_DS, SEG_FS, SEG_GS, SEG_LDTR, SEG_TR, SEG_N };

#define VMCS_SECONDARY_UNRESTRICTED (1u << 7)
#define VMCS_CR0_PE 0x1u
#define VMCS_CR0_ET 0x10u
#define VMCS_CR0_PG 0x80000000u
#define VMCS_CR4_PSE 0x10u
#define VMCS_ACCESO_INUTILIZABLE 0x10000u
#define VMCS_DR7_INICIAL 0x400u   /* value of DR7 after reset: only bit 10, reserved, set (SDM vol. 3B, 17.2.4) */

struct vmcs_campo {
    uint32_t campo;
    uint64_t valor;
};

#define VMCS_NCAMPOS 52

/*
 * Fills c with the D-87 fields for thread tid, with EIP, ESP, the address of
 * the TIB block and pgdir of os2proc.thread_start. Returns how many. Guest
 * paging (Spec S10; D-205): CR0 = PE | ET | PG, CR4 = PSE and CR3 = pgdir.
 * Since Spec S10 (R7; D-208, step 5) the list is the whole guest state of a
 * thread start: also activity = active, interruptibility = 0, entry
 * interruption info = 0, pending debug exceptions = 0 and DR7 = 0x400, so
 * that a reused vCPU keeps nothing of its previous thread.
 */
unsigned vmcs_inicial(uint32_t tid, uint32_t eip, uint32_t esp, uint32_t tib, uint32_t pgdir,
                      struct vmcs_campo c[VMCS_NCAMPOS]);
