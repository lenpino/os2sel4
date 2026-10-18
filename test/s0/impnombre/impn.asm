; IMPN.DLL (Spec S0, IMPNOMBRE): exports ImpnFuncion (resident name,
; ordinal 1), which returns 42. No entry routine.
.386p
.model flat
_TEXT segment dword public use32 'CODE'
public ImpnFuncion
ImpnFuncion proc near
    mov eax, 42
    ret
ImpnFuncion endp
_TEXT ends
end
