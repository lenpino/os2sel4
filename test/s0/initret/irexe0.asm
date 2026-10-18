; IREXE0.EXE (Spec S0, INITRET, variant EXEC): imports IRET0.DLL, whose
; entry routine returns 0. If it ever runs, it ends with code 51.
.386p
.model flat
extrn IretFun:near
extrn DosExit:near
_TEXT segment dword public use32 'CODE'
inicio proc near
    call IretFun
    push 51
    push 1
    call DosExit
fin:
    jmp fin
inicio endp
_TEXT ends
STACK segment dword stack use32 'STACK'
    db 2000h dup(?)
STACK ends
end inicio
