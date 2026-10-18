; IRCAD.DLL (Spec S0, INITRET, variant CADENA): imports IRTERM.DLL, so that
; IRTERM initializes first, and its own entry routine returns 0.
.386p
.model flat
extrn IrtermFun:near
_TEXT segment dword public use32 'CODE'
public IrcadEnt
IrcadEnt proc near
    xor eax, eax
    ret
IrcadEnt endp

public IrcadFun
IrcadFun proc near
    jmp IrtermFun
IrcadFun endp
_TEXT ends
end
