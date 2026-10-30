; Thread entry of HILOSB, case «entrada» (Spec S10, R7; D-208), system
; linkage, as hilent.asm of HILOS:
;   hb_entrada(param)  first instruction of the new thread: saves EAX to EDI,
;                      EBP, ESP, EFLAGS, the segment registers, [ESP+0],
;                      [ESP+4] and the FPU control and status words, then
;                      jumps to hb_cuerpo (hilosb.c), which never returns: the
;                      tests of R7 do not end a secondary thread
;   hb_regs()          returns the address of the saved values
.386p
.387
.model flat
extrn hb_cuerpo:near

_DATA segment dword public use32 'DATA'
r_gen   dd 8 dup(0)     ; eax, ebx, ecx, edx, esi, edi, ebp, esp
r_efl   dd 0
r_seg   dd 6 dup(0)     ; cs, ds, es, ss, fs, gs
r_pila  dd 2 dup(0)     ; [ESP+0], [ESP+4]
r_fcw   dd 0
r_fsw   dd 0
_DATA ends

_TEXT segment dword public use32 'CODE'
public hb_entrada
hb_entrada proc near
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
    jmp hb_cuerpo
hb_entrada endp

public hb_regs
hb_regs proc near
    mov eax, offset r_gen
    ret
hb_regs endp
_TEXT ends
end
