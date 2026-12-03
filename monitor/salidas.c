/*
 * Classification of VM exits (Spec S4; D-21, D-89, D-91). See salidas.h.
 */

#include "salidas.h"

#define INT_VALIDA (1u << 31)
#define INT_CON_ERROR (1u << 11)
/* Type of the interruption information (Intel SDM, vol. 3C, 24.9.2): 6, software exception (INT3, INTO). */
#define INT_TIPO(i) (((i) >> 8) & 7u)
#define INT_TIPO_SOFTWARE 6u
#define CPUID_ECX_VMX (1u << 5)
#define CPUID_ECX_HIPERVISOR (1u << 31)

void salida_clasificar(const struct salida *s, struct salida_res *r)
{
    r->accion = ACCION_EXCEPCION;
    r->kind = KIND_OTRA;
    r->vector = s->razon;
    r->error = 0;
    r->addr = 0;
    r->avance = 0;
    r->selector = 0;
    switch (s->razon) {
    case RAZON_INTERRUPCION_EXTERNA:
        r->accion = ACCION_REENTRAR;
        break;
    case RAZON_VMCALL:
        /* A VMCALL that is not 3 bytes long is not the D-22 convention. */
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
        /* INT3 and INTO are traps: the exit leaves EIP at the instruction, and
         * the exception reports the next one (Spec H7b, R3; OBS INT3 in
         * ArcaOS: ExceptionAddress and EIP at +1; INTO is INF). */
        if ((s->info_int & INT_VALIDA) && INT_TIPO(s->info_int) == INT_TIPO_SOFTWARE)
            r->avance = s->largo;
        /* #PF (D-205): the exit qualification is the linear address. */
        if (r->vector == VECTOR_PF)
            r->addr = (uint32_t)s->calificacion;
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
        break;   /* erroneous EPT (49), invalid VM entry and the rest: kind 4 with the reason */
    }
}

uint32_t cpuid_ecx(uint32_t hoja, uint32_t ecx)
{
    return hoja == 1 ? ecx & ~(CPUID_ECX_VMX | CPUID_ECX_HIPERVISOR) : ecx;
}
