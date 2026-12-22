/*
 * The expected context of the guest program of the gate (Spec H10, H10d,
 * section 4, point 1): for every checked position of invitado.S, the value
 * of every general register, ESP, EFLAGS, EIP and CS, as a function of the
 * position, of the counters in the registers and of the rounds that the
 * monitor counted. Standalone C, tested in the host (test/h10dc/host/).
 */

#pragma once

#include <stdint.h>

/* A captured context: what the monitor has at the exit with reason 7. */
struct cg_ctx {
    uint32_t eax, ebx, ecx, edx, esi, edi, ebp, esp, eflags, eip, cs;
};

/* One bit per field of struct cg_ctx, in its order. */
#define CG_EAX 0x001u
#define CG_EBX 0x002u
#define CG_ECX 0x004u
#define CG_EDX 0x008u
#define CG_ESI 0x010u
#define CG_EDI 0x020u
#define CG_EBP 0x040u
#define CG_ESP 0x080u
#define CG_EFLAGS 0x100u
#define CG_EIP 0x200u
#define CG_CS 0x400u
#define CG_RF_REGLA 0x800u  /* not a field: RF of EFLAGS breaks the rule of compuerta.c */

/* The rounds of the phases A to D that the monitor counted (G_ROUND) when the capture came. */
struct cg_estado {
    uint32_t rondas[4];
};

#define CG_FUERA (-1)

/*
 * If c is at a checked position, fills *e with the expected context and
 * returns its phase (FASE_A to FASE_D of h10dc.h); *medio is 1 when c is in
 * the middle of a REP MOVSD (some dwords copied, others not). Returns
 * CG_FUERA for any other position. The expected context is computed from
 * the counter of the loop (EBP in A, SI in D, ECX in B and C), so a change
 * of any other register shows as a difference.
 */
int cg_esperado(const struct cg_ctx *c, const struct cg_estado *s, struct cg_ctx *e, uint32_t *medio);

/* The fields where a and b differ, as a mask of CG_*. */
uint32_t cg_diferencias(const struct cg_ctx *a, const struct cg_ctx *b);

/* EFLAGS after CMP a, b of 32 and of 16 bits, and after INC of a 16-bit a; IF and bit 1 set, CF kept by INC. */
uint32_t cg_flags_cmp32(uint32_t a, uint32_t b);
uint32_t cg_flags_cmp16(uint32_t a, uint32_t b);
uint32_t cg_flags_inc16(uint32_t a, uint32_t cf);
