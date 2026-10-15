/*
 * Estado inicial del vCPU (Spec S4; D-75, D-87). Ver vmcs.h.
 *
 * seL4 aplica los bits fijos de CR0, CR4 y los controles (con unrestricted
 * guest, PE y PG dejan de ser obligatorios) y ya activa EPT en los controles
 * secundarios. Los registros generales (EAX a EDI y EBP en 0) no están aquí:
 * van con seL4_X86_VCPU_WriteRegisters.
 */

#include "gdt.h"
#include "vmcs.h"

/* Derechos de acceso del VMCS: tipo, S, DPL, P, D/B y G (byte de acceso y nibble alto). */
#define AR_CODIGO 0xC0FBu
#define AR_DATOS 0xC0F3u
#define AR_TIB 0x40F3u
#define AR_TSS_OCUPADO 0x8Bu   /* TSS de 32 bits ocupado, presente */
#define TR_LIMITE 0x67u
#define LIMITE_PLANO 0xFFFFFFFFu
#define RFLAGS_INICIAL 0x202u  /* IF y el bit 1 reservado */

static unsigned segmento(struct vmcs_campo *c, unsigned n, enum vmcs_segmento s, uint32_t sel, uint32_t base,
                         uint32_t limite, uint32_t ar)
{
    c[n++] = (struct vmcs_campo){ VMCS_ES_SELECTOR + 2u * s, sel };
    c[n++] = (struct vmcs_campo){ VMCS_ES_BASE + 2u * s, base };
    c[n++] = (struct vmcs_campo){ VMCS_ES_LIMIT + 2u * s, limite };
    c[n++] = (struct vmcs_campo){ VMCS_ES_ACCESS + 2u * s, ar };
    return n;
}

unsigned vmcs_inicial(uint32_t tid, uint32_t eip, uint32_t esp, uint32_t tib, struct vmcs_campo c[VMCS_NCAMPOS])
{
    unsigned n = 0;

    c[n++] = (struct vmcs_campo){ VMCS_SECONDARY_CONTROLS, VMCS_SECONDARY_UNRESTRICTED };
    c[n++] = (struct vmcs_campo){ VMCS_CR0, VMCS_CR0_PE | VMCS_CR0_ET };
    c[n++] = (struct vmcs_campo){ VMCS_CR4, 0 };
    c[n++] = (struct vmcs_campo){ VMCS_EFER, 0 };
    n = segmento(c, n, SEG_CS, SEL_CODIGO, 0, LIMITE_PLANO, AR_CODIGO);
    n = segmento(c, n, SEG_DS, SEL_DATOS, 0, LIMITE_PLANO, AR_DATOS);
    n = segmento(c, n, SEG_ES, SEL_DATOS, 0, LIMITE_PLANO, AR_DATOS);
    n = segmento(c, n, SEG_SS, SEL_DATOS, 0, LIMITE_PLANO, AR_DATOS);
    n = segmento(c, n, SEG_FS, SEL_TIB, tib, TIB_LIMITE, AR_TIB);
    n = segmento(c, n, SEG_GS, 0, 0, 0, VMCS_ACCESO_INUTILIZABLE);
    n = segmento(c, n, SEG_LDTR, 0, 0, 0, VMCS_ACCESO_INUTILIZABLE);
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
    c[n++] = (struct vmcs_campo){ VMCS_ACTIVITY, 0 };
    return n;
}
