/*
 * Loading of a CONTEXTRECORD of the guest into the vCPU (Spec H7b, R1,
 * implementation decision 2; D-297, D-299). Standalone C, without seL4:
 * tested in the host (test/monitor). The monitor reads the record with
 * gen_guest_read and calls contexto_construir, which validates everything
 * that ContextFlags asks for and builds the whole resulting state before
 * anything is applied: a rejection leaves no partial state.
 *
 * Layout of CONTEXTRECORD: bsexcpt.h of the Toolkit 4.5 (docs/fuentes.md,
 * «Procesos, handles, pipes y excepciones»); FPREG is packed to 10 bytes, so
 * the segment registers start at 0x70. Segment descriptors and VMCS access
 * rights: Intel SDM, vol. 3A, section 3.4.5, and vol. 3C, section 24.4.1.
 */

#pragma once

#include <stdint.h>

#define CTX_TAM 0xB0u   /* sizeof(CONTEXTRECORD) */

/* ContextFlags (bsexcpt.h). */
#define CTX_CONTROL 0x1u          /* SS:ESP, CS:EIP, EFLAGS, EBP */
#define CTX_INTEGER 0x2u          /* EAX, EBX, ECX, EDX, ESI, EDI */
#define CTX_SEGMENTS 0x4u         /* DS, ES, FS, GS */
#define CTX_FLOATING_POINT 0x8u   /* not loaded in R1 [PROV] (decision 2, point 6) */

/* Offsets in CONTEXTRECORD (bsexcpt.h). */
#define CTX_OFF_FLAGS 0x00u
#define CTX_OFF_GS 0x70u
#define CTX_OFF_FS 0x74u
#define CTX_OFF_ES 0x78u
#define CTX_OFF_DS 0x7Cu
#define CTX_OFF_EDI 0x80u
#define CTX_OFF_ESI 0x84u
#define CTX_OFF_EAX 0x88u
#define CTX_OFF_EBX 0x8Cu
#define CTX_OFF_ECX 0x90u
#define CTX_OFF_EDX 0x94u
#define CTX_OFF_EBP 0x98u
#define CTX_OFF_EIP 0x9Cu
#define CTX_OFF_CS 0xA0u
#define CTX_OFF_EFLAGS 0xA4u
#define CTX_OFF_ESP 0xA8u
#define CTX_OFF_SS 0xACu

/* EFLAGS bits (Intel SDM, vol. 1, section 3.4.3). */
#define EFL_CF (1u << 0)
#define EFL_PF (1u << 2)
#define EFL_AF (1u << 4)
#define EFL_ZF (1u << 6)
#define EFL_SF (1u << 7)
#define EFL_TF (1u << 8)
#define EFL_IF (1u << 9)
#define EFL_DF (1u << 10)
#define EFL_OF (1u << 11)
#define EFL_IOPL (3u << 12)
#define EFL_NT (1u << 14)
#define EFL_RF (1u << 16)
#define EFL_VM (1u << 17)
#define EFL_AC (1u << 18)
#define EFL_VIF (1u << 19)
#define EFL_VIP (1u << 20)
#define EFL_ID (1u << 21)
/*
 * Bits taken from the context [PROPIA] (decision 2, point 4); every other
 * bit (TF, IF, IOPL, NT, RF, VM, VIF, VIP and the reserved ones) keeps the
 * current value of the vCPU, as POPF or IRET do in ring 3. TF is [PROV]
 * until R2 delivers single-step.
 */
#define EFL_DEL_CONTEXTO (EFL_CF | EFL_PF | EFL_AF | EFL_ZF | EFL_SF | EFL_DF | EFL_OF | EFL_AC | EFL_ID)

/* Unusable segment in the VMCS access rights (vol. 3C, 24.4.1). */
#define CTX_AR_INUTILIZABLE 0x10000u

/* Segments in the order of the VMCS encoding (enum vmcs_segmento). */
enum ctx_segmento { CTX_ES, CTX_CS, CTX_SS, CTX_DS, CTX_FS, CTX_GS, CTX_NSEG };

struct ctx_seg {
    uint32_t sel, base, limite, ar;
};

/* The guest state that a CONTEXTRECORD can change. */
struct ctx_estado {
    uint32_t eax, ebx, ecx, edx, esi, edi, ebp, esp, eip, eflags;
    struct ctx_seg seg[CTX_NSEG];
};

/* Result of contexto_construir: 0, or the first segment rejected (CTX_RECHAZO + segment). */
#define CTX_OK 0
#define CTX_RECHAZO 1

/*
 * The descriptor of a selector (GDT or LDT, by its TI bit), or 0 if it has
 * none. The caller gives it: the GDT of the thread and the LDT of the process.
 */
typedef uint64_t (*ctx_descriptor_fn)(void *arg, uint32_t sel);

/*
 * Builds in *nuevo the state that results from applying the record r (CTX_TAM
 * bytes) over *actual, according to its ContextFlags. Selectors (decision 2,
 * point 3): CS, a code descriptor of ring 3; SS, a writable data descriptor
 * of ring 3; DS, ES, FS and GS, a data or readable code descriptor of ring 3,
 * or the null selector (unusable). Every selector needs RPL 3 and a present
 * descriptor. Returns CTX_OK, or CTX_RECHAZO + the enum ctx_segmento of the
 * first invalid selector; *nuevo is only meaningful with CTX_OK.
 */
int contexto_construir(const uint8_t r[CTX_TAM], const struct ctx_estado *actual, ctx_descriptor_fn desc, void *arg,
                       struct ctx_estado *nuevo);

/* The selector, base, limit and VMCS access rights of selector sel with descriptor d (Spec H7b, R2). */
struct ctx_seg contexto_segmento(uint32_t sel, uint64_t d);

/* Name of a segment for the log lines («cs», «ss», …). */
const char *contexto_nombre_seg(int s);
