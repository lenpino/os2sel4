; Entry of H6.EXE (Spec H6, R8; D-37). Calls h6_main with system linkage and
; ends with DosExit(EXIT_PROCESS, result). No runtime code runs before it, and
; the arguments of the D-37 frame are not used: the program takes none.
.386p
.model flat
extrn h6_main:near
extrn DosExit:near

_TEXT segment dword public use32 'CODE'
h6_inicio proc near
    call h6_main
    push eax
    push 1
    call DosExit
fin:
    jmp fin
h6_inicio endp
_TEXT ends

STACK segment dword stack use32 'STACK'
    db 8000h dup(?)
STACK ends
end h6_inicio
