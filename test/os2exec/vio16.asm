; Fake 16-bit module of the os2exec tests (Spec H6b, R2): one far USE16
; routine exported by ordinal, like the shims of VIOCALLS and KBDCALLS will
; be (wlink exports it as a 32-bit entry, type 03h). Not a shim: the tests
; only load it.
.386p
_TEXT16 segment word public use16 'CODE'
public Vio16Fun
Vio16Fun proc far
    retf 6
Vio16Fun endp
_TEXT16 ends
end
