; Entry of HITO5.EXE (Spec H5, H5a; D-37, D-227). Calls h5_main with system
; linkage and ends with DosExit(EXIT_PROCESS, result). No runtime code runs
; before it. The arguments of the D-37 frame are not used.
.386p
.model flat
extrn h5_main:near
extrn DosExit:near

_TEXT segment dword public use32 'CODE'
h5_inicio proc near
    call h5_main
    push eax
    push 1
    call DosExit
fin:
    jmp fin
h5_inicio endp
_TEXT ends

STACK segment dword stack use32 'STACK'
    db 8000h dup(?)
STACK ends
end h5_inicio
