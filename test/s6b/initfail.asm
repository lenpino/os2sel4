; INITFAIL.EXE (Spec S6b, case 5): imports INITFAIL.DLL. If its entry were
; reached it would write a line to COM1, which test-s6b.sh treats as a
; failure.
.386p
.model flat
extrn IfFun:near
extrn DosWrite:near
extrn DosExit:near
_DATA segment dword public use32 'DATA'
texto   db 'INITFAIL: la aplicacion no debe ejecutarse', 13, 10
LARGO   equ $ - texto
escrito dd 0
_DATA ends
_TEXT segment dword public use32 'CODE'
public inicio
inicio proc near
    call IfFun
    push offset escrito
    push LARGO
    push offset texto
    push 1
    call DosWrite
    add esp, 16
    push 1
    push 1
    call DosExit
inicio endp
_TEXT ends
STACK segment dword stack use32 'STACK'
    db 1000h dup(?)
STACK ends
end inicio
