; Entry of the S0 probes written in C (Spec S0, R1). Saves the D-37 frame
; ([ESP+4] hmod, [ESP+12] environment, [ESP+16] command line), calls
; sonda(&entrada) with system linkage and ends with
; DosExit(EXIT_PROCESS, result). No runtime code runs before it.
.386p
.model flat
extrn sonda:near
extrn DosExit:near

_DATA segment dword public use32 'DATA'
entrada dd 3 dup(0)     ; S0_ENTRADA: hmod, entorno, linea
_DATA ends

_TEXT segment dword public use32 'CODE'
inicio proc near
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
inicio endp
_TEXT ends

STACK segment dword stack use32 'STACK'
    db 8000h dup(?)
STACK ends
end inicio
