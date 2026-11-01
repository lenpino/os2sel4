; Thread entry of REUSO (Spec S10, R9; D-208), system linkage, as hilent.asm
; of HILOS:
;   re_entrada(param)  first instruction of the new thread: saves EAX to EDI,
;                      EBP, EFLAGS and the FPU control word, then jumps to
;                      re_cuerpo (reuso.c) with the same stack, so re_cuerpo
;                      returns to [ESP+0], the exit point of DOSCALLS
;   re_regs()          returns the address of the saved values
;   re_ensuciar()      leaves the FPU control word at 0272h, so that the next
;                      thread on the same slot shows whether FNINIT ran
.386p
.387
.model flat
extrn re_cuerpo:near

_DATA segment dword public use32 'DATA'
r_gen   dd 7 dup(0)     ; eax, ebx, ecx, edx, esi, edi, ebp
r_efl   dd 0
r_fcw   dd 0
r_cw    dw 0272h
_DATA ends

_TEXT segment dword public use32 'CODE'
public re_entrada
re_entrada proc near
    mov r_gen[0], eax
    mov r_gen[4], ebx
    mov r_gen[8], ecx
    mov r_gen[12], edx
    mov r_gen[16], esi
    mov r_gen[20], edi
    mov r_gen[24], ebp
    pushfd
    pop r_efl
    fnstcw word ptr r_fcw
    jmp re_cuerpo
re_entrada endp

public re_regs
re_regs proc near
    mov eax, offset r_gen
    ret
re_regs endp

public re_ensuciar
re_ensuciar proc near
    fldcw r_cw
    mov eax, 0FFFFFFFFh             ; only the registers that system linkage does not keep
    mov ecx, eax
    mov edx, eax
    ret
re_ensuciar endp
_TEXT ends
end
