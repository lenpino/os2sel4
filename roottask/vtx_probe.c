/*
 * Sonda VT-x de la configuración B (Spec S1, R5).
 *
 * Crea un objeto VCPU. Si no puede, imprime «VTX no-disponible». Si lo crea,
 * escribe el bit 7 (unrestricted guest) en los controles secundarios del VMCS,
 * lo relee e imprime «VTX unrestricted=<0|1>». No ejecuta código invitado. El
 * uso de EPT y VPID lo informa el kernel en su registro de arranque. Al
 * terminar revoca el untyped que usó, para que el asignador de S3 lo reciba
 * intacto (ranura y marca de agua).
 */

#include <sel4/sel4.h>

#include "debug.h"
#include "vtx_probe.h"

/*
 * Codificación del campo «secondary processor-based VM-execution controls»
 * del VMCS y su bit 7, «unrestricted guest»: Intel SDM, Vol. 3, apéndice B
 * (campos de control de 32 bits) y sección de controles de ejecución. libsel4
 * no exporta las codificaciones de campos del VMCS.
 */
#define VMCS_SECONDARY_CONTROLS 0x401E
#define SECONDARY_UNRESTRICTED_GUEST (1ul << 7)

/* Devuelve un untyped de memoria normal donde cabe un VCPU, o seL4_CapNull. */
static seL4_CPtr find_untyped(seL4_BootInfo *bi)
{
    for (seL4_Word i = 0; i < bi->untyped.end - bi->untyped.start; i++) {
        seL4_UntypedDesc *ut = &bi->untypedList[i];
        if (!ut->isDevice && ut->sizeBits >= seL4_X86_VCPUBits) {
            return bi->untyped.start + i;
        }
    }
    return seL4_CapNull;
}

static void report_error(const char *op, seL4_Word error)
{
    put_str("VTX error=");
    put_dec(error);
    put_str(" (");
    put_str(op);
    put_str(")\n");
}

static void probe_vmcs(seL4_CPtr vcpu)
{
    seL4_X86_VCPU_ReadVMCS_t before = seL4_X86_VCPU_ReadVMCS(vcpu, VMCS_SECONDARY_CONTROLS);
    if (before.error != seL4_NoError) {
        report_error("ReadVMCS", before.error);
        return;
    }

    seL4_X86_VCPU_WriteVMCS_t written = seL4_X86_VCPU_WriteVMCS(
        vcpu, VMCS_SECONDARY_CONTROLS, before.value | SECONDARY_UNRESTRICTED_GUEST);
    if (written.error != seL4_NoError) {
        report_error("WriteVMCS", written.error);
        return;
    }

    seL4_X86_VCPU_ReadVMCS_t after = seL4_X86_VCPU_ReadVMCS(vcpu, VMCS_SECONDARY_CONTROLS);
    if (after.error != seL4_NoError) {
        report_error("ReadVMCS", after.error);
        return;
    }

    put_str((after.value & SECONDARY_UNRESTRICTED_GUEST) ? "VTX unrestricted=1\n"
                                                         : "VTX unrestricted=0\n");
}

void vtx_probe(seL4_BootInfo *bi)
{
    seL4_CPtr untyped = find_untyped(bi);
    seL4_CPtr vcpu = bi->empty.start;

    if (untyped == seL4_CapNull || vcpu >= bi->empty.end
        || seL4_Untyped_Retype(untyped, seL4_X86_VCPUObject, 0, seL4_CapInitThreadCNode,
                               0, 0, vcpu, 1) != seL4_NoError) {
        put_str("VTX no-disponible\n");
        return;
    }
    probe_vmcs(vcpu);
    seL4_CNode_Revoke(seL4_CapInitThreadCNode, untyped, seL4_WordBits);
}
