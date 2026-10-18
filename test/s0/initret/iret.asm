; IRET0.DLL, IRET1.DLL, IRET2.DLL and IRETM.DLL (Spec S0, INITRET; D-150):
; assembled with -dVALOR=<n>, the entry routine returns n in EAX both at
; initialization and at termination. IretFun gives an EXE something to
; import.
.386p
.model flat
_TEXT segment dword public use32 'CODE'
public IretEnt
IretEnt proc near
    mov eax, VALOR
    ret
IretEnt endp

public IretFun
IretFun proc near
    mov eax, VALOR
    ret
IretFun endp
_TEXT ends
end
