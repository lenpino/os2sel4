; Test EXE of the os2exec tests (Spec S6b, R3): calls Externa, which every
; link file binds to a different import, and has a stack object.
.386p
.model flat
extrn Externa:near
_TEXT segment dword public use32 'CODE'
public inicio
inicio proc near
    call Externa
    ret
inicio endp
_TEXT ends
STACK segment dword stack use32 'STACK'
    db 2000h dup(?)
STACK ends
end inicio
