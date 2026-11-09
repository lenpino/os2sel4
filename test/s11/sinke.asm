; Processor helper of SINKMED (Spec S11, R0), system linkage:
;   sk_rdtsc()  returns the low 32 bits of the time stamp counter
.586p
.model flat
_TEXT segment dword public use32 'CODE'
public sk_rdtsc
sk_rdtsc proc near
    rdtsc
    ret
sk_rdtsc endp
_TEXT ends
end
