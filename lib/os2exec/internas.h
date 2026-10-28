/*
 * Internal regions of every OS/2 thread (Spec S10, R3 and R4; D-76, D-131,
 * D-205, D-211): the GDT and the per-thread block, reserved by the facade
 * with vmctl INTERNAL. Without dependencies: the memory server includes it to
 * compute the absolute minimum of its critical reserve from the same list
 * that os2exec_reservar_hilo reserves (D-211; Spec S10, implementation
 * decisions of R4).
 */

#pragma once

#define OS2EXEC_GDT_BASE 0xF0000000u
#define OS2EXEC_GDT_TAM 0x2000u
#define OS2EXEC_GDT(tid) (OS2EXEC_GDT_BASE + (tid) * OS2EXEC_GDT_TAM)

/*
 * Per-thread block (Spec S10; D-205): directory (+0), table (+0x1000) and
 * thread-local frame (+0x2000), internal regions reserved by the facade. The
 * thread-local page is the linear address that the table translates to the
 * frame (D-206: decision of the personality, provisional until TLM).
 */
#define OS2EXEC_BLOQUE_BASE 0xF4000000u
#define OS2EXEC_BLOQUE_TAM 0x4000u
#define OS2EXEC_BLOQUE_HILO(tid) (OS2EXEC_BLOQUE_BASE + (tid) * OS2EXEC_BLOQUE_TAM)
#define OS2EXEC_BLOQUE_TLM 0x2000u   /* offset of the thread-local frame */
#define OS2EXEC_TLM 0x1BC00000u

/* Rights of the internal regions (those of vmctl: bit 0 R, bit 1 W). */
#define OS2EXEC_INTERNA_R 0x1u
#define OS2EXEC_INTERNA_RW 0x3u

/*
 * The internal regions of thread tid, in reservation order: X(base, step,
 * size, prot, name), at base + tid × step. The GDT is read-only in the EPT;
 * the directory and the table are read-write (provisional, D-205,
 * modification of R2), and so is the thread-local frame.
 */
#define OS2EXEC_INTERNAS(X)                                                                                    \
    X(OS2EXEC_GDT_BASE, OS2EXEC_GDT_TAM, OS2EXEC_GDT_TAM, OS2EXEC_INTERNA_R, "GDT")                            \
    X(OS2EXEC_BLOQUE_BASE, OS2EXEC_BLOQUE_TAM, OS2EXEC_BLOQUE_TLM, OS2EXEC_INTERNA_RW, "bloque por hilo")      \
    X(OS2EXEC_BLOQUE_BASE + OS2EXEC_BLOQUE_TLM, OS2EXEC_BLOQUE_TAM, 0x1000u, OS2EXEC_INTERNA_RW, "memoria local")
