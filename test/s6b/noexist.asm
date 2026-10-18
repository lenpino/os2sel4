; NOEXIST.EXE (Spec S6b, case 6): imports a module that is not in the
; bootfs; the load fails with NOT_FOUND and the startup list goes on.
.386p
.model flat
extrn Ausente:near
_TEXT segment dword public use32 'CODE'
public inicio
inicio proc near
    call Ausente
    ret
inicio endp
_TEXT ends
STACK segment dword stack use32 'STACK'
    db 1000h dup(?)
STACK ends
end inicio
