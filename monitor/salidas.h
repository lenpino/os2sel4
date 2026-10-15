/*
 * Clasificación de las salidas de VM (Spec S4, "Bucle de salidas"; D-21,
 * D-89, D-91). C autónomo, sin seL4: se prueba en el host. Razones de salida
 * e información de interrupción: Intel SDM, vol. 3C, secciones 24.9.1,
 * 24.9.2 y apéndice C.
 */

#pragma once

#include <stdint.h>

/* Razones de salida que trata el monitor (D-89). */
#define RAZON_EXCEPCION 0u
#define RAZON_INTERRUPCION_EXTERNA 1u
#define RAZON_TRIPLE_FALTA 2u
#define RAZON_CPUID 10u
#define RAZON_VMCALL 18u
#define RAZON_ENTRADA_INVALIDA 33u      /* VM entry con estado del invitado inválido */
#define RAZON_VIOLACION_EPT 48u
#define RAZON_EPT_ERRONEA 49u
#define RAZON_VMFAIL 0xFFFFFFFFu        /* seL4: vmlaunch o vmresume fallaron */

#define VECTOR_GP 13u
#define LARGO_VMCALL 3u

/* kind de process.exception (D-90, decisión 1 de S4). */
enum salida_kind {
    KIND_EXCEPCION = 1,
    KIND_EPT = 2,
    KIND_TRIPLE_FALTA = 3,
    KIND_OTRA = 4,
    KIND_INTERNO = 5,   /* error de invocación del vCPU (decisión 4 de S4) */
};

enum salida_accion {
    ACCION_REENTRAR,   /* interrupción externa: sin cambios */
    ACCION_VMCALL,     /* gen_dispatch, EAX = resultado, EIP + 3 */
    ACCION_CPUID,      /* D-91, EIP + largo */
    ACCION_EXCEPCION,  /* registro y process.exception */
};

/* Datos de una salida: los de seL4_VMEnter y, en excepciones, los del VMCS. */
struct salida {
    uint32_t razon;
    uint64_t calificacion;
    uint32_t largo;          /* largo de la instrucción */
    uint64_t fisica;         /* dirección física del invitado (EPT) */
    uint32_t info_int;       /* información de interrupción de la salida */
    uint32_t error_int;      /* código de error de la interrupción */
};

struct salida_res {
    enum salida_accion accion;
    uint32_t kind, vector, error, addr;
    int selector;            /* #GP con código distinto de 0: registrar el selector (D-21) */
};

/* Verdadero si la razón necesita leer la información de interrupción del VMCS. */
static inline int salida_es_excepcion(uint32_t razon)
{
    return razon == RAZON_EXCEPCION;
}

void salida_clasificar(const struct salida *s, struct salida_res *r);

/* D-91: quita los bits de hipervisor y de VMX de la hoja 1 de CPUID. */
uint32_t cpuid_ecx(uint32_t hoja, uint32_t ecx);
