/*
 * VMCALL from 16-bit code and the log lines of abnormal events (Spec H6b,
 * sections 5 and 7; D-21, D-23, D-274). Standalone C, without seL4: tested
 * in the host.
 *
 * A VMCALL comes from 16-bit code when the D bit of the access rights of CS
 * in the VMCS is clear. Its frame is SS.base + SP + 4: the far return
 * address takes 4 bytes. The frame is valid only if SS is a 16-bit segment
 * and the return address and n bytes of arguments fit in its limit (D-274,
 * B). An invalid frame is not an API error: the 16-bit entry would read
 * SS:SP and the CPU would raise #SS, so the monitor reports it as that
 * exception (precision of D-274, B, in the spec).
 *
 * The lines of D-21, D-23 and of the exceptions add «cs=<x> lineal=<x>»
 * (base of CS + EIP) when CS is not the flat code (SEL_CODIGO, D-87). They
 * are written into a buffer, with the format of kal42_put_hex, and the
 * monitor prints it. Access rights: Intel SDM, vol. 3C, section 24.4.1;
 * limit checks of an expand-down segment: vol. 3A, section 5.3.
 */

#pragma once

#include <stdint.h>

/* Access rights of a segment in the VMCS. */
#define CS16_AR_D (1u << 14)              /* D/B: 32-bit default size */
#define CS16_AR_INUTILIZABLE (1u << 16)
#define CS16_AR_DATOS_ABAJO 0x1Cu         /* S, code/data and E bits */
#define CS16_AR_ES_ABAJO 0x14u            /* S = 1, data, expand-down */

#define CS16_RETORNO 4u                   /* far return address 16:16 */
#define CS16_LINEA 192u

/* CS at the exit: selector, base (0 if flat) and EIP. */
struct cs16_cs {
    uint32_t sel, base, eip;
};

/* SS at the exit, as the VMCS holds it, and ESP. */
struct cs16_pila {
    uint32_t base, limite, acceso, esp;
};

struct cs16_linea {
    char t[CS16_LINEA];
    unsigned n;
};

/* True if the access rights of CS are those of a 16-bit code segment. */
static inline int cs16_es_16(uint32_t acceso_cs)
{
    return !(acceso_cs & CS16_AR_D);
}

/* APIRET of a 16-bit entry: AX is the APIRET16 and the upper half is 0 (D-274, C). */
static inline uint32_t cs16_apiret(uint32_t r)
{
    return r & 0xFFFFu;
}

/*
 * Frame of a 16-bit VMCALL with n bytes of arguments. Returns 1 and the
 * linear address of the first argument byte, or 0 if SS is not a usable
 * 16-bit segment or the return address and the arguments do not fit in its
 * limit (an offset past 0xFFFF does not fit either).
 */
int cs16_marco(const struct cs16_pila *ss, uint32_t n, uint32_t *lineal);

/* True if CS is the flat code selector. */
int cs16_plano(const struct cs16_cs *c);

/* Base of CS + EIP: the address that the personality gets for the module and the offset. */
uint32_t cs16_lineal(const struct cs16_cs *c);

/* D-21: «monitor: selector <e> eip=<x>[ cs=<x> lineal=<x>]». */
void cs16_linea_selector(struct cs16_linea *l, uint32_t error, const struct cs16_cs *c);

/* D-23: «monitor: VMCALL desconocido eax=<x> eip=<x>[ <DLL>.<ord>][ cs=<x> lineal=<x>]»; dll may be 0. */
void cs16_linea_desconocido(struct cs16_linea *l, uint32_t eax, const char *dll, const struct cs16_cs *c);

/* Exception with CS not flat: «monitor: excepción tipo=<k> vector=<x> error=<x> eip=<x> cs=<x> lineal=<x>». */
void cs16_linea_excepcion(struct cs16_linea *l, uint32_t kind, uint32_t vector, uint32_t error,
                          const struct cs16_cs *c);

/* D-172: «monitor: excepción de puntero dll=<x> ordinal=<x> addr=<x>[ cs=<x> lineal=<x>]». */
void cs16_linea_puntero(struct cs16_linea *l, uint32_t id_dll, uint32_t ordinal, uint32_t addr,
                        const struct cs16_cs *c);
