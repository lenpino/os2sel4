/*
 * Clasificación de las salidas de VM (Spec S4; D-21, D-89, D-91). Ver
 * salidas.h.
 */

#include "salidas.h"

#define INT_VALIDA (1u << 31)
#define INT_CON_ERROR (1u << 11)
#define CPUID_ECX_VMX (1u << 5)
#define CPUID_ECX_HIPERVISOR (1u << 31)

void salida_clasificar(const struct salida *s, struct salida_res *r)
{
    r->accion = ACCION_EXCEPCION;
    r->kind = KIND_OTRA;
    r->vector = s->razon;
    r->error = 0;
    r->addr = 0;
    r->selector = 0;
    switch (s->razon) {
    case RAZON_INTERRUPCION_EXTERNA:
        r->accion = ACCION_REENTRAR;
        break;
    case RAZON_VMCALL:
        /* Una VMCALL que no mide 3 bytes no es la convención de D-22. */
        if (s->largo == LARGO_VMCALL)
            r->accion = ACCION_VMCALL;
        else
            r->error = s->largo;
        break;
    case RAZON_CPUID:
        r->accion = ACCION_CPUID;
        break;
    case RAZON_EXCEPCION:
        r->kind = KIND_EXCEPCION;
        r->vector = s->info_int & 0xFFu;
        r->error = (s->info_int & INT_VALIDA) && (s->info_int & INT_CON_ERROR) ? s->error_int : 0;
        r->selector = r->vector == VECTOR_GP && r->error != 0;
        break;
    case RAZON_VIOLACION_EPT:
        r->kind = KIND_EPT;
        r->vector = 0;
        r->error = (uint32_t)s->calificacion;
        r->addr = (uint32_t)s->fisica;
        break;
    case RAZON_TRIPLE_FALTA:
        r->kind = KIND_TRIPLE_FALTA;
        break;
    default:
        break;   /* EPT errónea (49), VM entry inválida y las demás: kind 4 con la razón */
    }
}

uint32_t cpuid_ecx(uint32_t hoja, uint32_t ecx)
{
    return hoja == 1 ? ecx & ~(CPUID_ECX_VMX | CPUID_ECX_HIPERVISOR) : ecx;
}
