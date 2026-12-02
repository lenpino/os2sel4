/*
 * The frame of a delivered exception (Spec H7b, R2; D-297, D-299; decision
 * of 2 December 2026 on the faults in 16-bit code). Standalone C, without
 * seL4: tested in the host (test/monitor).
 *
 * The monitor writes, below the stack pointer of the fault, at a 4-byte
 * aligned linear address f [PROPIA]:
 *   f + 0x00  0, the return address of DOS_XCPT_ENTRY (it never returns)
 *   f + 0x04  pReport = f + 0x0C
 *   f + 0x08  pContext = f + 0x0C + MARCO_REP
 *   f + 0x0C  EXCEPTIONREPORTRECORD (bsexcpt.h, 0x24 bytes)
 *   f + 0x30  CONTEXTRECORD (bsexcpt.h, CTX_TAM bytes)
 * and enters DOS_XCPT_ENTRY with ESP = f. The CONTEXTRECORD keeps the values
 * of the fault exactly (selectors, SP or ESP, EIP); the handler runs on the
 * flat stack, which for a 16-bit stack is the linear address of its SS:SP.
 */

#pragma once

#include <stdint.h>

#include "contexto.h"

#define MARCO_REP 0x24u                              /* sizeof(EXCEPTIONREPORTRECORD) */
#define MARCO_TAM (0x0Cu + MARCO_REP + CTX_TAM)      /* the three words, the report and the context */

/* Reasons of marco_ubicar. */
enum marco_motivo {
    MARCO_OK = 0,
    MARCO_SS_INUTILIZABLE,   /* SS unusable in the VMCS */
    MARCO_SP_CORTO,          /* SP or ESP below the size of the frame */
    MARCO_LIMITE,            /* the frame leaves the segment (limit, or expand-down) */
    MARCO_4G,                /* base + SP above 4 GB */
    MARCO_MEMORIA,           /* gen_guest_write of the frame failed (set by the monitor) */
};

/*
 * The linear address f of the frame of tam bytes below SS:SP, from the hidden
 * parts of SS in the VMCS (base, limit and access rights; no table is read):
 * (a) the B bit of the rights chooses SP (B = 0, the 16 low bits of esp) or
 * ESP; (b) in 64 bits, ptr = base + SP; the whole frame [ptr - n, ptr), n =
 * tam rounded so that f is aligned to 4, must fit in the segment (SP >= n;
 * an expand-up segment needs SP - 1 <= limit, an expand-down one SP - n >
 * limit and SP - 1 <= its top) and stay below 4 GB without wrapping. (c), the
 * writable memory, is checked by the caller with gen_guest_write. Returns
 * MARCO_OK and *f, or the reason; *f is only written with MARCO_OK.
 */
int marco_ubicar(const struct ctx_seg *ss, uint32_t esp, uint32_t tam, uint32_t *f);

/*
 * Fills buf (MARCO_TAM bytes) with the frame at f for the fault in state e:
 * the report with numero, flags 0, NestedExceptionReportRecord 0,
 * ExceptionAddress = eip_lineal and nparam parameters (at most 2: info0 and
 * info1), and the context with ContextFlags 7 and the values of e.
 */
void marco_llenar(uint8_t buf[MARCO_TAM], uint32_t f, const struct ctx_estado *e, uint32_t eip_lineal,
                  uint32_t numero, uint32_t nparam, uint32_t info0, uint32_t info1);

/*
 * 1 if the reply of os2proc.exception is well formed (D-297, 4; section 7 of
 * the spec): action deliver with a number other than 0, at most 2 parameters
 * and an entry below limite; or action terminate. Anything else is
 * malformed: the monitor reports it once as an internal error.
 */
int marco_respuesta_valida(uint32_t action, uint32_t number, uint32_t nparam, uint32_t entry, uint32_t limite);

/* Actions of the reply (the constants of idl/os2/os2proc.toml, checked equal in monitor.c). */
#define MARCO_ENTREGAR 1u
#define MARCO_TERMINAR 2u
