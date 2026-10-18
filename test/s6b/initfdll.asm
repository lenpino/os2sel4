; INITFAIL.DLL (Spec S6b, case 5): its entry routine returns 0, so the
; trampoline calls os2proc.start_fail and the server ends the process with
; reason 295. Linked with INITINSTANCE TERMINSTANCE (D-148).
.386p
.model flat
_TEXT segment dword public use32 'CODE'
public IfEntrada
IfEntrada proc near
    xor eax, eax
    ret
IfEntrada endp
public IfFun
IfFun proc near
    xor eax, eax
    ret
IfFun endp
_TEXT ends
end
