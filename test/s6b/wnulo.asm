; WNULO.EXE (Spec S6b, case 11; D-172): DosWrite(1, NULL, 5, &n). The map
; declares on_bad_pointer = "exception" for DosWrite, so the process must end
; with motivo=excepcion; reaching DosExit would end it with code 1.
.386p
.model flat
extrn DosWrite:near
extrn DosExit:near
_DATA segment dword public use32 'DATA'
escrito dd 0
_DATA ends
_TEXT segment dword public use32 'CODE'
public inicio
inicio proc near
    push offset escrito
    push 5
    push 0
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
