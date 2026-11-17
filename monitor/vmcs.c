/*
 * Initial vCPU state (Spec S4; D-75, D-87). See vmcs.h.
 *
 * seL4 applies the fixed bits of CR0, CR4 and the controls (with unrestricted
 * guest, PE and PG are no longer mandatory) and already enables EPT in the
 * secondary controls. The general registers (EAX to EDI and EBP set to 0) are
 * not here: they go with seL4_X86_VCPU_WriteRegisters.
 */

#include "gdt.h"
#include "ldt.h"
#include "vmcs.h"

/* VMCS access rights: type, S, DPL, P, D/B and G (access byte and high nibble). */
#define AR_CODIGO 0xC0FBu
#define AR_DATOS 0xC0F3u
#define AR_TIB 0x40F3u
#define AR_TSS_OCUPADO 0x8Bu   /* busy 32-bit TSS, present */
#define AR_LDT 0x82u           /* LDT, present (Spec H6b, R3) */
#define TR_LIMITE 0x67u
#define LIMITE_PLANO 0xFFFFFFFFu
#define RFLAGS_INICIAL 0x202u  /* IF and reserved bit 1 */

static unsigned segmento(struct vmcs_campo *c, unsigned n, enum vmcs_segmento s, uint32_t sel, uint32_t base,
                         uint32_t limite, uint32_t ar)
{
    c[n++] = (struct vmcs_campo){ VMCS_ES_SELECTOR + 2u * s, sel };
    c[n++] = (struct vmcs_campo){ VMCS_ES_BASE + 2u * s, base };
    c[n++] = (struct vmcs_campo){ VMCS_ES_LIMIT + 2u * s, limite };
    c[n++] = (struct vmcs_campo){ VMCS_ES_ACCESS + 2u * s, ar };
    return n;
}

unsigned vmcs_inicial(uint32_t tid, uint32_t eip, uint32_t esp, uint32_t tib, uint32_t pgdir,
                      struct vmcs_campo c[VMCS_NCAMPOS])
{
    unsigned n = 0;

    c[n++] = (struct vmcs_campo){ VMCS_SECONDARY_CONTROLS, VMCS_SECONDARY_UNRESTRICTED };
    /* Per-thread guest paging (D-205); the directory is already written. */
    c[n++] = (struct vmcs_campo){ VMCS_CR3, pgdir };
    c[n++] = (struct vmcs_campo){ VMCS_CR0, VMCS_CR0_PE | VMCS_CR0_ET | VMCS_CR0_PG };
    c[n++] = (struct vmcs_campo){ VMCS_CR4, VMCS_CR4_PSE };
    c[n++] = (struct vmcs_campo){ VMCS_EFER, 0 };
    n = segmento(c, n, SEG_CS, SEL_CODIGO, 0, LIMITE_PLANO, AR_CODIGO);
    n = segmento(c, n, SEG_DS, SEL_DATOS, 0, LIMITE_PLANO, AR_DATOS);
    n = segmento(c, n, SEG_ES, SEL_DATOS, 0, LIMITE_PLANO, AR_DATOS);
    n = segmento(c, n, SEG_SS, SEL_DATOS, 0, LIMITE_PLANO, AR_DATOS);
    n = segmento(c, n, SEG_FS, SEL_TIB, tib, TIB_LIMITE, AR_TIB);
    n = segmento(c, n, SEG_GS, 0, 0, 0, VMCS_ACCESO_INUTILIZABLE);
    n = segmento(c, n, SEG_LDTR, SEL_LDT, LDT_BASE, LDT_LIMITE, AR_LDT);
    n = segmento(c, n, SEG_TR, SEL_TR, 0, TR_LIMITE, AR_TSS_OCUPADO);
    c[n++] = (struct vmcs_campo){ VMCS_GDTR_BASE, gdt_base(tid) };
    c[n++] = (struct vmcs_campo){ VMCS_GDTR_LIMIT, GDT_LIMITE };
    c[n++] = (struct vmcs_campo){ VMCS_IDTR_BASE, 0 };
    c[n++] = (struct vmcs_campo){ VMCS_IDTR_LIMIT, 0 };
    c[n++] = (struct vmcs_campo){ VMCS_RIP, eip };
    c[n++] = (struct vmcs_campo){ VMCS_RSP, esp };
    c[n++] = (struct vmcs_campo){ VMCS_RFLAGS, RFLAGS_INICIAL };
    c[n++] = (struct vmcs_campo){ VMCS_EXCEPTION_BITMAP, 0xFFFFFFFFu };
    c[n++] = (struct vmcs_campo){ VMCS_INTERRUPTIBILITY, 0 };
    c[n++] = (struct vmcs_campo){ VMCS_ACTIVITY, 0 };   /* active */
    c[n++] = (struct vmcs_campo){ VMCS_ENTRY_INTERRUPT_INFO, 0 };
    c[n++] = (struct vmcs_campo){ VMCS_PENDING_DEBUG, 0 };
    c[n++] = (struct vmcs_campo){ VMCS_DR7, VMCS_DR7_INICIAL };
    return n;
}
