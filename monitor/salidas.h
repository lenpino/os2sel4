/*
 * Classification of VM exits (Spec S4, "Bucle de salidas"; D-21, D-89,
 * D-91). Standalone C, without seL4: tested in the host. Exit reasons and
 * interruption information: Intel SDM, vol. 3C, sections 24.9.1, 24.9.2 and
 * appendix C.
 */

#pragma once

#include <stdint.h>

/* Exit reasons handled by the monitor (D-89). */
#define RAZON_EXCEPCION 0u
#define RAZON_INTERRUPCION_EXTERNA 1u
#define RAZON_TRIPLE_FALTA 2u
#define RAZON_CPUID 10u
#define RAZON_VMCALL 18u
#define RAZON_ENTRADA_INVALIDA 33u      /* VM entry with invalid guest state */
#define RAZON_VIOLACION_EPT 48u
#define RAZON_EPT_ERRONEA 49u
#define RAZON_VMFAIL 0xFFFFFFFFu        /* seL4: vmlaunch or vmresume failed */

#define VECTOR_SS 12u   /* stack fault: invalid frame of a 16-bit VMCALL (Spec H6b, R5) */
#define VECTOR_GP 13u
#define VECTOR_PF 14u   /* #PF of the guest paging (D-205) and invalid pointer of an API (D-172) */
#define LARGO_VMCALL 3u

/* kind of process.exception (D-90, S4 decision 1). */
enum salida_kind {
    KIND_EXCEPCION = 1,
    KIND_EPT = 2,
    KIND_TRIPLE_FALTA = 3,
    KIND_OTRA = 4,
    KIND_INTERNO = 5,   /* vCPU invocation error (S4 decision 4) */
};

enum salida_accion {
    ACCION_REENTRAR,   /* external interrupt: unchanged */
    ACCION_VMCALL,     /* gen_dispatch, EAX = result, EIP + 3 */
    ACCION_CPUID,      /* D-91, EIP + length */
    ACCION_EXCEPCION,  /* log and process.exception */
};

/* Data of an exit: those of seL4_VMEnter and, for exceptions, those of the VMCS. */
struct salida {
    uint32_t razon;
    uint64_t calificacion;
    uint32_t largo;          /* instruction length */
    uint64_t fisica;         /* guest physical address (EPT) */
    uint32_t info_int;       /* interruption information of the exit */
    uint32_t error_int;      /* error code of the interruption */
};

struct salida_res {
    enum salida_accion accion;
    uint32_t kind, vector, error, addr;
    uint32_t avance;         /* bytes from the EIP of the exit to the one that the exception reports */
    int selector;            /* #GP with a non-zero code: log the selector (D-21) */
};

/* True if the reason requires reading the interruption information from the VMCS. */
static inline int salida_es_excepcion(uint32_t razon)
{
    return razon == RAZON_EXCEPCION;
}

void salida_clasificar(const struct salida *s, struct salida_res *r);

/* D-91: clears the hypervisor and VMX bits of CPUID leaf 1. */
uint32_t cpuid_ecx(uint32_t hoja, uint32_t ecx);
