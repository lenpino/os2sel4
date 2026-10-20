/*
 * Memory server on x86_64 (Spec SP, R6; D-181). See arch.h.
 *
 * Guest tables are those of the EPT (PDPT, PD and PT), only with CONFIG_VTX
 * (configuration B); without it they fall back to the frame type and their
 * mappings answer seL4_IllegalOperation. Host tables are the PD and the PT of
 * a VSpace, through lib/sel4arch.
 */

#include <sel4/sel4.h>

#include "arch.h"
#include "sel4arch.h"

#define EPT_ATTR seL4_X86_EPT_Default_VMAttributes

seL4_Word arch_obj_type(enum obj_tipo t)
{
    switch (t) {
#ifdef CONFIG_VTX
    case OBJ_GUEST_TABLE_3:
        return seL4_X86_EPTPDPTObject;
    case OBJ_GUEST_TABLE_2:
        return seL4_X86_EPTPDObject;
    case OBJ_GUEST_TABLE_1:
        return seL4_X86_EPTPTObject;
#endif
    case OBJ_HOST_TABLE_2:
        return seL4_X86_PageDirectoryObject;
    case OBJ_HOST_TABLE_1:
        return seL4_X86_PageTableObject;
    default:
        return sel4arch_frame_type();
    }
}

seL4_Error arch_table_map(enum obj_tipo t, seL4_CPtr cap, seL4_CPtr raiz, seL4_Word dir)
{
    switch (t) {
#ifdef CONFIG_VTX
    case OBJ_GUEST_TABLE_3:
        return seL4_X86_EPTPDPT_Map(cap, raiz, dir, EPT_ATTR);
    case OBJ_GUEST_TABLE_2:
        return seL4_X86_EPTPD_Map(cap, raiz, dir, EPT_ATTR);
    case OBJ_GUEST_TABLE_1:
        return seL4_X86_EPTPT_Map(cap, raiz, dir, EPT_ATTR);
#endif
    case OBJ_HOST_TABLE_2:
    case OBJ_HOST_TABLE_1:
        return sel4arch_table_map(arch_obj_type(t), cap, raiz, dir);
    default:
        return seL4_IllegalOperation;
    }
}

seL4_Error arch_table_unmap(enum obj_tipo t, seL4_CPtr cap)
{
    switch (t) {
#ifdef CONFIG_VTX
    case OBJ_GUEST_TABLE_3:
        return seL4_X86_EPTPDPT_Unmap(cap);
    case OBJ_GUEST_TABLE_2:
        return seL4_X86_EPTPD_Unmap(cap);
    case OBJ_GUEST_TABLE_1:
        return seL4_X86_EPTPT_Unmap(cap);
#endif
    case OBJ_HOST_TABLE_2:
    case OBJ_HOST_TABLE_1:
        return sel4arch_table_unmap(arch_obj_type(t), cap);
    default:
        return seL4_IllegalOperation;
    }
}

seL4_Error arch_guest_page_map(seL4_CPtr cap, seL4_CPtr espacio, seL4_Word gpa, int escritura)
{
#ifdef CONFIG_VTX
    return seL4_X86_Page_MapEPT(cap, espacio, gpa, escritura ? seL4_ReadWrite : seL4_CanRead, EPT_ATTR);
#else
    (void)cap;
    (void)espacio;
    (void)gpa;
    (void)escritura;
    return seL4_IllegalOperation;
#endif
}
