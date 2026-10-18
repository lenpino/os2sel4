; Test EXE without imports (Spec S6b, R4, implementation decision 7):
; DOSCALLS is loaded implicitly.
.386p
.model flat
_TEXT segment dword public use32 'CODE'
public inicio
inicio proc near
    ret
inicio endp
_TEXT ends
STACK segment dword stack use32 'STACK'
    db 2000h dup(?)
STACK ends
end inicio
