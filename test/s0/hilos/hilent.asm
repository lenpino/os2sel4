; Thread entry of HILOS, case «entrada» (Spec S0, group G, added by Spec
; S10, R0; D-208), system linkage:
;   entrada_hilo(param)  first instruction of the new thread: saves EAX to
;                        EDI, EBP, ESP, EFLAGS, the segment registers,
;                        [ESP+0], [ESP+4] and the FPU control and status
;                        words, then jumps to entrada_c (hilos.c) with the
;                        same stack, so entrada_c returns to [ESP+0]
;   hilo_regs()          returns the address of the saved values
.386p
.387
.model flat
extrn entrada_c:near

_DATA segment dword public use32 'DATA'
r_gen   dd 8 dup(0)     ; eax, ebx, ecx, edx, esi, edi, ebp, esp
r_efl   dd 0
r_seg   dd 6 dup(0)     ; cs, ds, es, ss, fs, gs
r_pila  dd 2 dup(0)     ; [ESP+0], [ESP+4]
r_fcw   dd 0
r_fsw   dd 0
_DATA ends

_TEXT segment dword public use32 'CODE'
public entrada_hilo
entrada_hilo proc near
    mov r_gen[0], eax
    mov r_gen[4], ebx
    mov r_gen[8], ecx
    mov r_gen[12], edx
    mov r_gen[16], esi
    mov r_gen[20], edi
    mov r_gen[24], ebp
    mov r_gen[28], esp
    pushfd
    pop r_efl
    mov word ptr r_seg[0], cs
    mov word ptr r_seg[4], ds
    mov word ptr r_seg[8], es
    mov word ptr r_seg[12], ss
    mov word ptr r_seg[16], fs
    mov word ptr r_seg[20], gs
    mov eax, [esp]
    mov r_pila[0], eax
    mov eax, [esp + 4]
    mov r_pila[4], eax
    fnstcw word ptr r_fcw
    fnstsw word ptr r_fsw
    jmp entrada_c
entrada_hilo endp

public hilo_regs
hilo_regs proc near
    mov eax, offset r_gen
    ret
hilo_regs endp
_TEXT ends
end
