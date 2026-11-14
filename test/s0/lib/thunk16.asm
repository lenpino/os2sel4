; Transition from the 32-bit flat code of an S0 probe to a 16-bit _Far16
; _Pascal entry point (Spec H6, R1; decision of the first stop of R1). Test
; code of the probes, without runtime: one routine for every call. The C side
; builds the argument block already in _Pascal order (alpref.inf, toc:746:
; pushed from left to right, the callee removes them) and converts its
; pointers to 16:16 (lib/thunk16.h); this file only switches stacks and
; selectors.
;
; s0_pila16(base): base is the flat address of a 64 KB block aligned to
; 64 KB, below 512 MB, used as the 16-bit stack. Its selector is computed
; with the compatibility mapping (addendum.inf, toc:22; SG24-4640, toc:53).
;
; s0_llamar16(dir, args, cb): calls the 16:16 address dir with the cb bytes
; of args as its stack frame and returns AX zero-extended. Layout of the
; 16-bit stack, from its top (TOPE):
;   TOPE-4   16:16 target (paso16 calls through SS:BP)
;   TOPE-8   CS of the 32-bit code (dword)
;   TOPE-12  EIP of vuelta32 (dword); paso16 returns with a 32-bit RETF
;   below    the cb bytes of args, the lowest address at SP
; The registers preserved by _Far16 _Pascal have no source: every register
; the 32-bit code uses is saved and restored here (EBX, ESI, EDI, EBP, DS,
; ES, FS and GS; EAX, ECX and EDX are not preserved by __syscall).
.386p

TOPE equ 0FFF0h

; --- 16-bit code ----------------------------------------------------------------

_TEXT16 segment word public use16 'CODE'
; 16:16 address of paso16, written by the loader (fixup to the 16:16 alias).
paso16_ptr dd paso16

paso16 proc far
    call dword ptr [bp]     ; SS:BP -> 16:16 target; the callee pops args
    db 66h                  ; operand size 32: RETF pops EIP and CS of 32 bits
    retf
paso16 endp
_TEXT16 ends

; --- 32-bit code ----------------------------------------------------------------

_DATA segment dword public use32 'DATA'
pila16 dd 0             ; flat base of the 16-bit stack; 0 = not set
destino16 dd 0          ; far pointer 16:32 to paso16: offset ...
          dw 0          ; ... and selector
guardado_esp dd 0
guardado_ss dw 0
_DATA ends

DGROUP group _DATA

_TEXT segment dword public use32 'CODE'
    assume cs:_TEXT, ds:DGROUP

public s0_pila16
s0_pila16 proc near
    mov eax, [esp + 4]
    mov pila16, eax
    ; Flat address first: a direct reference to a label of the USE16
    ; segment would be assembled with 16-bit addressing.
    mov eax, offset paso16_ptr
    mov eax, [eax]
    movzx ecx, ax
    mov destino16, ecx
    shr eax, 16
    mov word ptr destino16[4], ax
    ret
s0_pila16 endp

public s0_llamar16
s0_llamar16 proc near
    push ebp
    push ebx
    push esi
    push edi
    push ds
    push es
    push fs
    push gs
    ; [esp+36] dir, [esp+40] args, [esp+44] cb
    mov edx, pila16
    lea edi, [edx + TOPE]
    mov eax, [esp + 36]
    mov [edi - 4], eax
    xor eax, eax
    mov ax, cs
    mov [edi - 8], eax
    mov dword ptr [edi - 12], offset vuelta32
    mov ecx, [esp + 44]
    mov esi, [esp + 40]
    sub edi, 12
    sub edi, ecx
    mov ebx, edi            ; flat address of the 16-bit SP
    cld
    rep movsb
    mov guardado_esp, esp
    mov guardado_ss, ss
    mov eax, edx
    shr eax, 13
    or eax, 7               ; selector of the stack block
    sub ebx, edx            ; SP within the block
    mov ebp, TOPE - 4
    mov ss, ax
    mov esp, ebx
    jmp fword ptr destino16
vuelta32:
    mov ss, word ptr cs:guardado_ss
    mov esp, dword ptr cs:guardado_esp
    movzx eax, ax
    pop gs
    pop fs
    pop es
    pop ds
    pop edi
    pop esi
    pop ebx
    pop ebp
    cld
    ret
s0_llamar16 endp
_TEXT ends
end
