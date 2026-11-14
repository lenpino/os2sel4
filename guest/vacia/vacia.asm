; Module without exports of the guest (Spec H6, R2; decision 4 of H6):
; VIOCALLS.DLL and KBDCALLS.DLL are linked from this object, so that a program
; that declares those modules loads. One byte of code: wlink needs an object.
.386p
.model flat

_TEXT segment dword public use32 'CODE'
    ret
_TEXT ends
end
