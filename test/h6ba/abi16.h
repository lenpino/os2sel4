/*
 * The 16-bit transition of the test of the segmented ABI (Spec H6b, R6;
 * abi16asm.asm) and of the measurement VIOMED (test/h6bm). Test code,
 * without runtime.
 *
 * A stack block is 64 KB of DosAllocMem, aligned to 64 KB below 512 MB; its
 * selector is (address >> 13) | 7 (docs/fuentes.md, «Transición a 16 bits
 * de las sondas»). The control block is at ABI_CTL of the stack block; the
 * arguments go below it, already in _Pascal order (the first argument at the
 * highest address; fila «Orden de los argumentos _Pascal»).
 */

#ifndef ABI16_H
#define ABI16_H

#include "s0.h"

#define ABI_CTL 0xFF00u

/* Offsets in the control block (the C_*, E_*, S_* and B_* of abi16asm.asm). */
#define ABI_C_DESTINO 0u
#define ABI_E_EBX 12u
#define ABI_E_ECX 16u
#define ABI_E_EDX 20u
#define ABI_E_ESI 24u
#define ABI_E_EDI 28u
#define ABI_E_EBP 32u
#define ABI_E_DS 36u
#define ABI_E_ES 38u
#define ABI_E_FS 40u
#define ABI_E_GS 42u
#define ABI_E_DF 44u
#define ABI_E_TOCAR 46u
#define ABI_S_FLAGS_ANTES 48u
#define ABI_S_SP_ANTES 52u
#define ABI_S_SP_DESPUES 56u
#define ABI_S_MARCA 60u
#define ABI_S_EAX 64u
#define ABI_S_EBX 68u
#define ABI_S_ECX 72u
#define ABI_S_EDX 76u
#define ABI_S_ESI 80u
#define ABI_S_EDI 84u
#define ABI_S_EBP 88u
#define ABI_S_FLAGS 92u
#define ABI_S_DS 96u
#define ABI_S_ES 98u
#define ABI_S_FS 100u
#define ABI_S_GS 102u
#define ABI_S_SS 104u
#define ABI_B_VECES 108u
#define ABI_B_P1 112u
#define ABI_B_P2 116u
#define ABI_B_ERRORES 120u
#define ABI_MARCA 0xA5u

/* Routines of abi_llamar. */
#define ABI_PASO 0u
#define ABI_BUCLE 1u

/* Entries of abi_dir16, in the order of tabla16. */
#define ABI_E_GETMODE 0u
#define ABI_E_GETCURPOS 1u
#define ABI_E_SETCURPOS 2u
#define ABI_E_WRTTTY 3u
#define ABI_E_WRTCELLSTR 4u
#define ABI_E_READCELLSTR 5u
#define ABI_E_SCROLLUP 6u
#define ABI_E_FLUSH 7u
#define ABI_E_VACIA 8u

#define ABI_DF 0x400u   /* direction flag in EFLAGS */

ULONG __syscall abi_dir16(ULONG i);
void __syscall abi_llamar(ULONG pila, ULONG sp, ULONG cual);
void __syscall abi_plano(ULONG dir16);

#endif
