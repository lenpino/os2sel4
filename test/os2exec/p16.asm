; Test EXE of the 16-bit fixups (Spec H6b, R2; D-273): its USE16 object has a
; 16:16 pointer to an import of VIOCALLS (13h by ordinal), one to its own far
; routine (13h internal) and a 16:32 pointer back to the 32-bit code (06h).
; The link file binds Vio16 to the ordinal under test.
.386p
extrn Vio16:far

_TEXT16 segment word public use16 'CODE'
tabla16 dd Vio16
        dd rutina16
vuelta  df inicio
rutina16 proc far
    retf
rutina16 endp
_TEXT16 ends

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
