/*
 * Guest program of the gate of H10d (Spec H10, H10d, section 4), loaded by
 * h10dctest at H10DC_CODIGO; the monitor of the image h10dc links it too,
 * for the table of positions that esperado.c checks. Flat 32-bit code
 * (CS 0x5B) and one 16-bit loop (CS 0x000F, LDT tile 1).
 *
 *   A  every general register, ESP and EFLAGS are a function of the
 *      counter EBP and of the position; ST(0) counts the iterations in the
 *      x87 above a constant (pi). Rounds of H10DC_N_A iterations until the
 *      monitor says stop (G_ROUND).
 *   B  REP MOVSD forward of H10DC_N_B dwords, DF clear.
 *   C  REP MOVSD backward, DF set.
 *   D  a 16-bit loop of 65535 iterations, entered and left by far jumps.
 *   E  the hard positions: right after a call that returned (E1), at a
 *      VMCALL (E2), at CPUID (E3), at an instruction that faults (E4), with
 *      TF set (E5), one instruction after MOV SS (E6) and POP SS (E7), and
 *      the same sequence without them (E8).
 * Every result goes to H10DC_RESULTADO, which the personality compares
 * between the run with notifications and the run without them.
 */

#include "h10dc.h"

    .section .rodata
    .globl invitado_inicio, invitado_fin, invitado_pos, invitado_rep
    .intel_syntax noprefix
    .code32

invitado_inicio:
    mov eax, G_BEGIN
    mov edx, H10DC_CONFIG
    vmcall

/* --- A: the exact context ------------------------------------------------------------------- */
    mov dword ptr [H10DC_LIMITE], H10DC_N_A
    mov eax, 0
    mov ebx, A_EBX_K
    mov ecx, 0xFFFFFFFF
    mov edx, A_EDX_K
    mov esi, 0
    mov edi, A_EDI_K
    mov ebp, 0
    fninit
    fldpi
    fldz
    cmp ebp, dword ptr [H10DC_LIMITE]
a0: lea ebp, [ebp+1]
a1: mov eax, ebp
a2: lea ebx, [ebp+ebp*2+A_EBX_K]
a3: mov ecx, ebp
a4: not ecx
a5: lea edx, [ebp*4+A_EDX_K]
a6: mov esi, ebp
a7: bswap esi
a8: lea edi, [ebp+ebp*8+A_EDI_K]
a9: fld1
a10: faddp
a11: push ebp
a12: push edi
a13: movzx edi, al
a14: push dword ptr [H10DC_TABLA+edi*4]
a15: popfd
a16: pop edi
a17: pop ebp
a18: cmp ebp, dword ptr [H10DC_LIMITE]
a19: jne a0
a_salida:
    mov eax, G_ROUND
    mov edx, FASE_A
    vmcall
    inc dword ptr [H10DC_RESULTADO+R_RONDAS]
    cmp eax, 1
    jne a_fin
    add dword ptr [H10DC_LIMITE], H10DC_N_A
    mov eax, ebp
    lea edx, [ebp*4+A_EDX_K]
    cmp ebp, dword ptr [H10DC_LIMITE]
    jmp a0
a_fin:
    mov dword ptr [H10DC_RESULTADO+R_N_A], ebp
    fistp qword ptr [H10DC_RESULTADO+R_ST0]
    fnstsw word ptr [H10DC_RESULTADO+R_FSW]
    fnstcw word ptr [H10DC_RESULTADO+R_FCW]
    fstp tbyte ptr [H10DC_RESULTADO+R_ST1]

/* --- B: REP MOVSD forward -------------------------------------------------------------------- */
    fninit
    fldpi
    mov edi, H10DC_FUENTE
    mov ecx, H10DC_N_B
    mov eax, 0x12345678
    cld
llenar:
    stosd
    add eax, 0x9E3779B9
    dec ecx
    jnz llenar
    mov eax, B_EAX
    mov ebx, 0
    mov edx, B_EDX
    mov ebp, B_EBP
b_ronda:
    mov esi, H10DC_FUENTE
    mov edi, H10DC_DESTINO
    mov ecx, H10DC_N_B
    push B_FLAGS
    popfd
b_rep:
    rep movsd
    lea ebx, [ebx+1]
    mov eax, G_ROUND
    mov edx, FASE_B
    vmcall
    inc dword ptr [H10DC_RESULTADO+R_RONDAS+4]
    mov edx, B_EDX
    cmp eax, 1
    mov eax, B_EAX
    je b_ronda
    mov esi, H10DC_FUENTE
    mov edi, H10DC_DESTINO
    mov ecx, H10DC_N_B
    cld
b_cmp:
    repe cmpsd
    mov dword ptr [H10DC_RESULTADO+R_CMP_B], ecx

/* --- C: REP MOVSD backward, DF set ----------------------------------------------------------- */
    mov eax, C_EAX
    mov ebx, 0
    mov edx, B_EDX
    mov ebp, C_EBP
c_ronda:
    mov esi, H10DC_FUENTE + 4 * (H10DC_N_B - 1)
    mov edi, H10DC_DESTINO2 + 4 * (H10DC_N_B - 1)
    mov ecx, H10DC_N_B
    push C_FLAGS
    popfd
c_rep:
    rep movsd
    cld
    lea ebx, [ebx+1]
    mov eax, G_ROUND
    mov edx, FASE_C
    vmcall
    inc dword ptr [H10DC_RESULTADO+R_RONDAS+8]
    mov edx, B_EDX
    cmp eax, 1
    mov eax, C_EAX
    je c_ronda
    mov esi, H10DC_FUENTE
    mov edi, H10DC_DESTINO2
    mov ecx, H10DC_N_B
    cld
c_cmp:
    repe cmpsd
    mov dword ptr [H10DC_RESULTADO+R_CMP_C], ecx

/* --- D: 16-bit code -------------------------------------------------------------------------- */
    mov ebx, 0
    mov edx, B_EDX
    mov edi, D_EDI
    mov ebp, D_EBP
    mov ecx, D_ECX
d_ronda:
    mov esi, D_ESI_ALTO
    mov eax, D_EAX_ALTO | 0xFFFF
    .byte 0xEA                                  /* jmp far D_SELECTOR:d_entrada */
    .long d_entrada - invitado_inicio
    .word D_SELECTOR
    .code16
d_entrada:
    cmp si, cx
d0: inc si
d1: mov ax, si
d2: not ax
d3: cmp si, cx
d4: jne d0
d_salida:
    .byte 0x66, 0xEA                            /* jmp far 0x5B:d_vuelta, 32-bit offset */
    .long H10DC_CODIGO + (d_vuelta - invitado_inicio)
    .word H10DC_CS_PLANO
    .code32
d_vuelta:
    lea ebx, [ebx+1]
    mov eax, G_ROUND
    mov edx, FASE_D
    vmcall
    inc dword ptr [H10DC_RESULTADO+R_RONDAS+12]
    mov edx, B_EDX
    cmp eax, 1
    je d_ronda
    mov dword ptr [H10DC_RESULTADO+R_D_ESI], esi
    mov dword ptr [H10DC_RESULTADO+R_D_EAX], eax

/* --- E: the hard positions ------------------------------------------------------------------- */
    /* E1: right after a call that returned, with its APIRET in EAX. */
    mov ebx, ARM_TRAS
    mov eax, G_ARM
    vmcall
    mov eax, 0x0001012B                         /* DOSCALLS.299, DosAllocMem with cb = 0 */
    mov edx, H10DC_ARGS
    vmcall
    mov dword ptr [H10DC_RESULTADO+R_TRAS], eax
    /* E2: at a VMCALL (G_ARM returns EAX = ECX). */
    mov ebx, ARM_NORMAL
    mov ecx, 0x0001012B
    mov edx, H10DC_ARGS
    mov eax, G_ARM
    vmcall
    vmcall
    mov dword ptr [H10DC_RESULTADO+R_EN_VMCALL], eax
    /* E3: at CPUID, leaf 0. */
    mov ebx, ARM_NORMAL
    mov ecx, 0
    mov eax, G_ARM
    vmcall
    cpuid
    mov dword ptr [H10DC_RESULTADO+R_CPUID], ebx
    /* E4: at a load above the identity limit (#PF); the gate skips its 5 bytes. */
    mov ebx, ARM_FALLA | (5 << 8)
    mov ecx, 0x4E4E4E4E
    mov eax, G_ARM
    vmcall
    .byte 0xA1                                  /* mov eax, [0x40000000] */
    .long 0x40000000
    mov dword ptr [H10DC_RESULTADO+R_FALLA], eax
    /* E5: TF set; every instruction exits with #DB. */
    mov esi, 0
    mov edi, 0
    mov ecx, 100
    pushfd
    or dword ptr [esp], 0x100
    popfd
t_vuelta:
    inc esi
    lea edi, [edi+3]
    dec ecx
    jnz t_vuelta
    pushfd
    and dword ptr [esp], 0xFFFFFEFF
    popfd
    mov dword ptr [H10DC_RESULTADO+R_TF_ESI], esi
    mov dword ptr [H10DC_RESULTADO+R_TF_EDI], edi
    /* E6: the notification comes right after MOV SS: the processor holds the window one instruction. */
    mov ecx, 0x600
    mov ebx, ARM_MOVSS | (3 << 8)
    mov eax, G_ARM
    mov dx, ss
    mov ss, dx
    vmcall
    lea ecx, [ecx+1]
    mov dword ptr [H10DC_RESULTADO+R_MOVSS], ecx
    /* E7: the same after POP SS. */
    mov ecx, 0x700
    mov ebx, ARM_POPSS | (3 << 8)
    mov eax, G_ARM
    push ss
    pop ss
    vmcall
    lea ecx, [ecx+1]
    mov dword ptr [H10DC_RESULTADO+R_POPSS], ecx
    /* E8: the same sequence without MOV SS: no instruction runs. */
    mov ecx, 0x800
    mov ebx, ARM_NORMAL
    mov eax, G_ARM
    vmcall
    lea ecx, [ecx+1]
    mov dword ptr [H10DC_RESULTADO+R_NORMAL], ecx

    mov dword ptr [H10DC_RESULTADO+R_REGS], eax
    mov dword ptr [H10DC_RESULTADO+R_REGS+4], ebx
    mov dword ptr [H10DC_RESULTADO+R_REGS+8], ecx
    mov dword ptr [H10DC_RESULTADO+R_REGS+12], edx
    mov dword ptr [H10DC_RESULTADO+R_REGS+16], esi
    mov dword ptr [H10DC_RESULTADO+R_REGS+20], edi
    mov dword ptr [H10DC_RESULTADO+R_REGS+24], ebp
    mov dword ptr [H10DC_RESULTADO+R_REGS+28], esp
    pushfd
    pop eax
    mov dword ptr [H10DC_RESULTADO+R_EFLAGS], eax
    mov eax, G_FIN
    vmcall
    ud2
invitado_fin:

    .balign 4
invitado_pos:
    .long a0 - invitado_inicio, a1 - invitado_inicio, a2 - invitado_inicio, a3 - invitado_inicio
    .long a4 - invitado_inicio, a5 - invitado_inicio, a6 - invitado_inicio, a7 - invitado_inicio
    .long a8 - invitado_inicio, a9 - invitado_inicio, a10 - invitado_inicio, a11 - invitado_inicio
    .long a12 - invitado_inicio, a13 - invitado_inicio, a14 - invitado_inicio, a15 - invitado_inicio
    .long a16 - invitado_inicio, a17 - invitado_inicio, a18 - invitado_inicio, a19 - invitado_inicio
    .long a_salida - invitado_inicio
    .long b_rep - invitado_inicio
    .long c_rep - invitado_inicio
    .long d0 - invitado_inicio, d1 - invitado_inicio, d2 - invitado_inicio, d3 - invitado_inicio
    .long d4 - invitado_inicio, d_salida - invitado_inicio

/* The REP string instructions, for the counts of RF of D-349 (2). */
invitado_rep:
    .long b_rep - invitado_inicio, b_cmp - invitado_inicio, c_rep - invitado_inicio, c_cmp - invitado_inicio

    .code64
    .att_syntax
    .section .note.GNU-stack, "", @progbits
