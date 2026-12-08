; Entry of ECO.EXE (Spec H8, R5; D-37), as the one of H6.EXE: calls eco_main
; with system linkage and ends with DosExit(EXIT_PROCESS, result).
.386p
.model flat
extrn eco_main:near
extrn DosExit:near

_TEXT segment dword public use32 'CODE'
eco_inicio proc near
    call eco_main
    push eax
    push 1
    call DosExit
fin:
    jmp fin
eco_inicio endp
_TEXT ends

STACK segment dword stack use32 'STACK'
    db 4000h dup(?)
STACK ends
end eco_inicio
