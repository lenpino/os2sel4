; WCERO.EXE (Spec S6b, case 12; D-172): DosWrite(1, NULL, 0, &n). A range of
; size 0 is not validated, so the call returns 0 with n = 0; the exit code
; is the APIRET, or 0x100 | n if n is not 0.
.386p
.model flat
extrn DosWrite:near
extrn DosExit:near
_DATA segment dword public use32 'DATA'
escrito dd 0EEEEEEEEh
_DATA ends
_TEXT segment dword public use32 'CODE'
public inicio
inicio proc near
    push offset escrito
    push 0
    push 0
    push 1
    call DosWrite
    add esp, 16
    mov ecx, escrito
    test ecx, ecx
    jz salir
    movzx eax, cl
    or eax, 100h
salir:
    push eax
    push 1
    call DosExit
inicio endp
_TEXT ends
STACK segment dword stack use32 'STACK'
    db 1000h dup(?)
STACK ends
end inicio
