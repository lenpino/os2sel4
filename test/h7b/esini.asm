; ESINI.DLL (Spec H7b, review of ES before R4): its INITINSTANCE routine
; returns with ES = the flat CS, a readable code segment that cannot be
; written. DOS_TRAMPOLINE runs its own code after it (step 3) and must not
; depend on ES.
.386p
.model flat

_TEXT segment dword public use32 'CODE'
    assume cs:_TEXT
public EsIni
EsIni proc near
    mov ax, cs
    mov es, ax
    mov eax, 1
    ret
EsIni endp

public EsiniFun
EsiniFun proc near
    mov eax, 1
    ret
EsiniFun endp
_TEXT ends
end
