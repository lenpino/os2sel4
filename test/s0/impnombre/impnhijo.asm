; IMPNEXA.EXE, IMPNMAY.EXE and IMPNMIN.EXE (Spec S0, IMPNOMBRE): call
; ImpnLlamada, which every link imports by name from IMPN.DLL with another
; combination of case (ImpnFuncion, IMPNFUNCION, impnfuncion), and end with
; its result (42) as exit code.
.386p
.model flat
extrn ImpnLlamada:near
extrn DosExit:near
_TEXT segment dword public use32 'CODE'
inicio proc near
    call ImpnLlamada
    push eax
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
