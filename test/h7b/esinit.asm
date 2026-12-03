; Entry of ESINIT.EXE (review of ES before R4): saves ES as the trampoline left
; it, makes it the flat data segment again and goes on as lib/inicio.asm.
.386p
.model flat
extrn sonda:near
extrn DosExit:near

_DATA segment dword public use32 'DATA'
entrada dd 3 dup(0)     ; S0_ENTRADA: hmod, entorno, linea
public _es_entrada
_es_entrada dd 0
_DATA ends

_TEXT segment dword public use32 'CODE'
es_inicio proc near
    xor eax, eax
    mov ax, es
    mov _es_entrada, eax
    push ds
    pop es
    mov eax, [esp + 4]
    mov entrada[0], eax
    mov eax, [esp + 12]
    mov entrada[4], eax
    mov eax, [esp + 16]
    mov entrada[8], eax
    push offset entrada
    call sonda
    add esp, 4
    push eax
    push 1
    call DosExit
fin:
    jmp fin
es_inicio endp
_TEXT ends

STACK segment dword stack use32 'STACK'
    db 8000h dup(?)
STACK ends
end es_inicio
