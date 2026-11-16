; Processor helpers of the S0 library (Spec S0, R1 and R2), system linkage:
;   s0_cpuid(hoja, r)  CPUID with EAX = hoja and ECX = 0; r[0..3] = EAX, EBX,
;                      ECX, EDX; preserves EBX and EDI
;   s0_fs(off)         returns the doubleword at fs:[off] (thread block)
;   s0_sgdt(p)         SGDT: p[0] = limit, p[1] = base
;   s0_lar(sel, r)     LAR on the selector sel: r[0] = the access rights
;                      (the doubleword LAR loads, already masked by the
;                      CPU), returns 1 if ZF was set (the descriptor is
;                      visible), 0 otherwise (Spec H6b, R0, probe LDT)
;   s0_lsl(sel, r)     LSL on the selector sel: r[0] = the limit, returns
;                      1 if ZF was set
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

public s0_fs
s0_fs proc near
    mov eax, [esp + 4]
    mov eax, fs:[eax]
    ret
s0_fs endp

public s0_sgdt
s0_sgdt proc near
    sub esp, 8
    sgdt fword ptr [esp]
    mov ecx, [esp + 12]
    movzx eax, word ptr [esp]
    mov [ecx], eax
    mov eax, [esp + 2]
    mov [ecx + 4], eax
    add esp, 8
    ret
s0_sgdt endp

public s0_lar
s0_lar proc near
    mov ecx, [esp + 4]
    xor eax, eax
    lar eax, ecx
    mov edx, [esp + 8]
    mov [edx], eax
    setz al
    movzx eax, al
    ret
s0_lar endp

public s0_lsl
s0_lsl proc near
    mov ecx, [esp + 4]
    xor eax, eax
    lsl eax, ecx
    mov edx, [esp + 8]
    mov [edx], eax
    setz al
    movzx eax, al
    ret
s0_lsl endp
_TEXT ends
end
