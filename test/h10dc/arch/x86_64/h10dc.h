/*
 * The gate of H10d (Spec H10, H10d, section 4; D-348, 7): constants shared
 * by the guest program (invitado.S), the expected context (esperado.c), the
 * gate of the monitor (compuerta.c) and the test personality (h10dctest.c).
 * Only the test image h10dc (B) uses them; nothing here is compatibility
 * data: the addresses, values and the gate VMCALLs are of this test.
 */

#pragma once

/* Memory of the guest: code, TIB, stack, data and the three buffers of the copies. */
#define H10DC_CODIGO 0x10000      /* the base of LDT tile 1: the 16-bit selector 0x000F covers it */
#define H10DC_TAM_CODIGO 0x2000
#define H10DC_TIB 0x20000
#define H10DC_PILA 0x30000
#define H10DC_TAM_PILA 0x10000
#define H10DC_TOPE 0x40000        /* ESP at the start and at every checked position but the pushes */
#define H10DC_DATOS 0x50000
#define H10DC_TAM_DATOS 0x1000
#define H10DC_FUENTE 0x100000
#define H10DC_DESTINO 0x140000
#define H10DC_DESTINO2 0x180000
#define H10DC_TAM_COPIA 0x40000   /* bytes of each buffer */
#define H10DC_N_B 0x10000         /* dwords of each copy */

/* Layout of the data page. */
#define H10DC_CONFIG (H10DC_DATOS + 0x000)     /* mode, the four targets and k of the negative control */
#define H10DC_LIMITE (H10DC_DATOS + 0x040)     /* limit of loop A */
#define H10DC_ARGS (H10DC_DATOS + 0x080)       /* DosAllocMem(ppb, cb = 0, flag) */
#define H10DC_PPB (H10DC_DATOS + 0x0F0)
#define H10DC_TABLA (H10DC_DATOS + 0x400)      /* 256 values of EFLAGS for loop A */
#define H10DC_RESULTADO (H10DC_DATOS + 0x800)  /* written by the guest; compared between runs */
#define H10DC_TAM_RESULTADO 0x100
#define H10DC_CONTADORES (H10DC_DATOS + 0xC00) /* written by the monitor at FIN; not compared */

/* Offsets in the result block. */
#define R_N_A 0x00        /* EBP at the end of loop A */
#define R_ST0 0x04        /* FISTP of ST(0) at the end of loop A (8 bytes) */
#define R_FSW 0x0C
#define R_FCW 0x0E
#define R_ST1 0x10        /* FSTP of the constant of loop A, 10 bytes */
#define R_RONDAS 0x20     /* four dwords: rounds of the phases A to D */
#define R_CMP_B 0x30      /* ECX after REPE CMPSD of phase B; 0 if the copy is complete */
#define R_CMP_C 0x34
#define R_D_ESI 0x38
#define R_D_EAX 0x3C
#define R_TRAS 0x40       /* EAX right after the call of E1 */
#define R_EN_VMCALL 0x44  /* EAX after the call of E2 */
#define R_CPUID 0x48      /* EBX after CPUID */
#define R_FALLA 0x4C      /* EAX after the skipped load of E4 */
#define R_TF_ESI 0x50
#define R_TF_EDI 0x54
#define R_MOVSS 0x58      /* ECX after MOV SS, the VMCALL and LEA */
#define R_POPSS 0x5C
#define R_NORMAL 0x60     /* ECX after the VMCALL and LEA, without MOV SS */
#define R_REGS 0x70       /* EAX, EBX, ECX, EDX, ESI, EDI, EBP, ESP before FIN */
#define R_EFLAGS 0x90

/* Loop A: iterations per round; the constants of its registers. */
#define H10DC_N_A 0x100000
#define A_EBX_K 0x11
#define A_EDX_K 0x1234
#define A_EDI_K 7

/* Phases B, C and D: the constant registers and EFLAGS (IF and bit 1 always set). */
#define B_EAX 0xB0B0B0B0
#define B_EDX 0xD0D0D0D0
#define B_EBP 0xBEBEBEBE
#define B_FLAGS 0x2C7     /* CF, PF, ZF, SF */
#define C_EAX 0xC0C0C0C0
#define C_EBP 0xCECECECE
#define C_FLAGS 0xE13     /* CF, AF, DF, OF */
#define D_EAX_ALTO 0xA1A10000
#define D_ESI_ALTO 0x51510000
#define D_ECX 0x0C0CFFFF
#define D_EDI 0xD1D1D1D1
#define D_EBP 0xD2D2D2D2
#define D_SELECTOR 0x000F /* LDT, tile 1, RPL 3 */
#define H10DC_CS_PLANO 0x5B

/* Gate VMCALLs of this test (EAX = id; never in a production image). */
#define G_BEGIN 0xC0DE0001   /* EDX = H10DC_CONFIG */
#define G_ARM 0xC0DE0002     /* EBX = mode | length << 8; returns EAX = ECX */
#define G_ROUND 0xC0DE0003   /* EDX = phase; returns EAX = 1 to go on */
#define G_FIN 0xC0DE0004
#define G_ALTO 0xC0DEu

/* Modes of G_ARM. */
#define ARM_NORMAL 0      /* a notification before the next instruction */
#define ARM_TRAS 1        /* a notification right after the next VMCALL that is not of the gate */
#define ARM_FALLA 2       /* as NORMAL; the next instruction faults (#PF) and the gate skips it */
#define ARM_MOVSS 3       /* as NORMAL, right after MOV SS or POP SS */
#define ARM_POPSS 4

/* Modes of the run (H10DC_CONFIG, word 0). */
#define MODO_CONTROL 0    /* no notification: the run without interruptions */
#define MODO_PULSOS 1
#define MODO_NEGATIVO 2   /* as PULSOS; the k-th checked capture of phase A is altered on purpose */

/* Counters that the monitor writes at FIN (H10DC_CONTADORES), one dword each. */
#define C_NOTIF 0
#define C_SALIDAS7 1
#define C_SIN_PEDIR 2
#define C_VENTANA_ACTIVA 3
#define C_EIP_DISTINTOS 4
#define C_NOTIF_EN_VENTANA 5
#define C_OTRA_CON_VENTANA 6
#define C_COMPROBADAS 7    /* four: phases A to D */
#define C_DIFERENCIAS 11
#define C_CAMPOS 12        /* fields of the first difference */
#define C_FUERA 13
#define C_MEDIO_B 14
#define C_MEDIO_C 15
#define C_INST 16          /* captures compared with the state of the previous exit */
#define C_INST_DIF 17
#define C_DB 18
#define C_CPUID 19
#define C_FALLA 20
#define C_MOVSS_DELTA 21
#define C_MOVSS_INT 22
#define C_POPSS_DELTA 23
#define C_POPSS_INT 24
#define C_PULSOS 25
#define C_RONDAS 26        /* four */
#define C_TRAS_EAX 30
#define C_PPC7 31          /* exits with reason 7 whose controls had the window bit */
#define C_NORMAL_DELTA 32
#define C_TF_VENTANAS 33   /* windows taken with TF set */
#define C_D16 34           /* windows in 16-bit code */
#define C_ALTERADAS 35
#define C_DIF_FASE 36      /* four: differences of the phases A to D */
#define C_CAMPOS_OR 40     /* every field that differed in any capture */
#define C_RF 41            /* five: captures with RF set in A, B, C, D and in the hard positions */
#define C_ESTRICTAS 46     /* captures of the loops that differ in any bit, RF included */
#define C_CAMPOS_ESTRICTOS 47
#define C_RF_VENTANA 48    /* D-349 (2a): window exits whose RF differs from that of the VMCS at the NOTIF */
#define C_RF_ESCRITO 49    /* D-349 (2b): entries whose RF differs from that of the exit before */
#define C_RF_VMCALL 50     /* D-349 (2c): VMCALL or CPUID exits with RF = 1 */
#define C_RF_DENTRO 51     /* D-349 (2): captures with RF = 1 at a REP string instruction */
#define C_RF_FUERA 52      /* D-349 (2): captures with RF = 1 elsewhere */
#define C_RF_NOTIF 53      /* NOTIF with RF = 1 outside a REP after an entry with RF = 0 (I-14) */
#define C_N 54

/* Positions of the table of invitado.S (invitado_pos[]), in this order. */
#define POS_A0 0          /* A0 to A19, then the exit of loop A */
#define POS_A_SALIDA 20
#define POS_B_REP 21
#define POS_C_REP 22
#define POS_D0 23         /* D0 to D4, then the exit of loop D */
#define POS_D_SALIDA 28
#define POS_N 29
#define H10DC_N_REP 4    /* the REP string instructions of the program: invitado_rep */

#define FASE_A 0
#define FASE_B 1
#define FASE_C 2
#define FASE_D 3

#ifndef __ASSEMBLER__
#include <stdint.h>

extern const uint8_t invitado_inicio[], invitado_fin[];
extern const uint32_t invitado_pos[POS_N];
extern const uint32_t invitado_rep[H10DC_N_REP];

/* EFLAGS of loop A for the low byte k of the counter: CF, PF, AF, ZF, SF and OF from bits 0 to 5. */
static inline uint32_t h10dc_tabla(uint32_t k)
{
    return 0x202u | (k & 1u) | (k >> 1 & 1u) << 2 | (k >> 2 & 1u) << 4 | (k >> 3 & 1u) << 6 | (k >> 4 & 1u) << 7 |
           (k >> 5 & 1u) << 11;
}
#endif
