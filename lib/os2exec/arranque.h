/*
 * Startup block and thread block of an OS/2 process (Spec S6b, «Bloque de
 * arranque y trampolín» and «TIB, pila y entorno»; D-38, D-40, D-41, D-150 to
 * D-152). Hand-written: it is not marshalling.
 *
 * The startup block is a private structure of the protocol between
 * lib/os2exec and the DOSCALLS trampoline; it is not part of the OS/2 ABI and
 * it is untrusted memory: the server never deduces state by reading it.
 * guest/doscalls/arranque.inc repeats its offsets for wasm; a host test
 * compares both files.
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "os2exec.h"

/* --- Startup block (D-150) --------------------------------------------------------- */

#define OS2EXEC_ARR_MAGIA 0x4B42534Fu    /* 'OSBK' in memory order */
#define OS2EXEC_ARR_VERSION 1u
#define OS2EXEC_ARR_RESERVA 0x10000u     /* own 64 KB reservation, R and W */
#define OS2EXEC_ORD_TRAMPOLINE 0xFFF2u   /* DOS_TRAMPOLINE, exported by DOSCALLS */

struct os2exec_arr_init {
    uint32_t hmod;
    uint32_t entrada;       /* address of the entry routine of the DLL */
};

struct os2exec_arranque {
    uint32_t magia;         /* OS2EXEC_ARR_MAGIA */
    uint32_t version;       /* OS2EXEC_ARR_VERSION */
    uint32_t n_init;        /* DLLs with an entry routine, in initialization order */
    uint32_t exe_hmod;
    uint32_t exe_entrada;
    uint32_t exe_esp;       /* exact top of the stack object */
    uint32_t entorno;       /* address of the environment (D-38) */
    uint32_t linea;         /* address of the command line (D-38) */
    struct os2exec_arr_init init[OS2EXEC_MAX_INSTANCIAS];
};

_Static_assert(offsetof(struct os2exec_arranque, n_init) == 0x08, "arranque.inc");
_Static_assert(offsetof(struct os2exec_arranque, linea) == 0x1C, "arranque.inc");
_Static_assert(offsetof(struct os2exec_arranque, init) == 0x20, "arranque.inc");
_Static_assert(sizeof(struct os2exec_arr_init) == 8, "arranque.inc");
_Static_assert(sizeof(struct os2exec_arranque) <= OS2EXEC_ARR_RESERVA, "bloque de arranque");

/* --- Thread block (D-40, D-41, D-151, D-165) ------------------------------------------------ */

#define OS2EXEC_TIB_BLOQUE 0x30u          /* blocks every 0x30 bytes; tail +0x28..+0x2F zeroed (D-165) */
#define OS2EXEC_TIB_RESERVA 0x10000u
#define OS2EXEC_TIB2_OFF 0x18u
#define OS2EXEC_TIB_VERSION 20u
#define OS2EXEC_END_OF_CHAIN 0xFFFFFFFFu  /* Control Program API, pp. 40-41 (S0) */
#define OS2EXEC_TIB2_PRI 0x0200u          /* class 2, delta 0 (p. 285; delta S0) */

struct os2exec_tib {
    uint32_t pexchain;
    uint32_t pstack;        /* base of the stack object */
    uint32_t pstacklimit;   /* top of the stack object */
    uint32_t ptib2;
    uint32_t version;
    uint32_t ordinal;
};

struct os2exec_tib2 {
    uint32_t ultid;
    uint32_t ulpri;
    uint32_t version;
    uint16_t mccount;
    uint16_t mcforceflag;
};

_Static_assert(sizeof(struct os2exec_tib) == OS2EXEC_TIB2_OFF, "TIB de 0x18 bytes (D-40)");
_Static_assert(sizeof(struct os2exec_tib2) == 0x10, "TIB2 de 0x10 bytes (D-40)");
_Static_assert(OS2EXEC_TIB2_OFF + sizeof(struct os2exec_tib2) + 8 == OS2EXEC_TIB_BLOQUE, "cola de 8 bytes (D-165)");

/* --- GDT of each thread, reserved by the facade (D-76, D-131) --------------------------- */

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

/* --- Environment block (D-38, D-152) ----------------------------------------------------- */

/* Drive presented in the path (D-152: minimal translation, prelude to D-116). */
#define OS2EXEC_UNIDAD "C:\\"
