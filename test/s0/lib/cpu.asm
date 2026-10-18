; s0_cpuid(hoja, r) of the S0 output library (Spec S0, R1): CPUID with
; EAX = hoja and ECX = 0; r[0..3] = EAX, EBX, ECX, EDX. System linkage:
; preserves EBX and EDI.
.586p
.model flat
_TEXT segment dword public use32 'CODE'
public s0_cpuid
s0_cpuid proc near
    push ebx
    push edi
    mov eax, [esp + 12]
    mov edi, [esp + 16]
    xor ecx, ecx
    cpuid
    mov [edi], eax
    mov [edi + 4], ebx
    mov [edi + 8], ecx
    mov [edi + 12], edx
    pop edi
    pop ebx
    ret
s0_cpuid endp
_TEXT ends
end
