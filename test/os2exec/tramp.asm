; DOS_TRAMPOLINE of the test DOSCALLS (Spec S6b, R4): only its address
; matters in the host; the real trampoline is in guest/doscalls/.
.386p
.model flat
_TEXT segment dword public use32 'CODE'
public DOS_TRAMPOLINE
DOS_TRAMPOLINE proc near
    ret
DOS_TRAMPOLINE endp
_TEXT ends
end
