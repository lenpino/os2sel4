; Helpers of XCPRUEBA (Spec H7b, R1), system linkage (arguments on the
; stack, the caller removes them):
;   xp_registros(prep)   EBX, ESI, EDI and EBP set to patterns and DF set;
;                        DosRaiseException(prep), which a handler continues;
;                        returns a mask: bit 0 ESP equal after removing the
;                        argument, bits 1 to 4 EBX, ESI, EDI and EBP equal,
;                        bit 5 DF still set, bit 6 EAX = 0
;   xp_flags(prep)       DosRaiseException(prep); returns EFLAGS right after
;                        the return, before anything changes it, then CLD
;   xp_vmcall(pctx)      the VMCALL of DOS_XCPT_CONTEXT (DOSCALLS 0xFFF8) with
;                        pctx, with EBX, ESI, EDI and EBP set to patterns;
;                        returns its APIRET; xp_mascara: bits 0 to 3, the four
;                        registers equal after it
;   xp_cargo_mal         target of a context that must be rejected: ends
;                        the process with DosExit(EXIT_PROCESS, 77)
;   xp_falla_ss(sel, esp)    (Spec H7b, R2) loads SS with sel and ESP with esp
;                        and executes UD2 at once: the frame of the delivery
;                        goes below that SS:SP; never returns
;   xp_falla_esp(esp)    the same with the flat SS
;   xp_falla_ss_espera(sel, esp, pcargado, plisto)   the same as xp_falla_ss,
;                        but after loading SS:ESP it sets *pcargado to 1 and
;                        spins until *plisto is not 0 (through the flat DS)
;   xp_fs0(), xp_poner_fs0(v), xp_segs(p)   fs:[0], and CS, DS, ES, FS, GS
;                        and SS into p[0..5]
; With ES = the flat CS, a readable code segment that cannot be written (review
; of ES before R4); ES is restored before they return:
;   xp_es_raise(prep)    DosRaiseException(prep), which a handler continues:
;                        bit 0 EAX = 0, bit 1 ES still the flat CS
;   xp_es_unwind()       DosUnwindException(END_OF_CHAIN, label, 0): bit 0 the
;                        control arrived at the label, bit 1 ES still the flat
;                        CS there
;   xp_es_exit(code)     DosExit(EXIT_PROCESS, code); never returns
.386p
.model flat
extrn DosRaiseException:near
extrn DosExit:near
extrn DosUnwindException:near

_DATA segment dword public use32 'DATA'
esp_antes dd 0
public _xp_mascara
_xp_mascara dd 0
_DATA ends

DGROUP group _DATA

P_EBX equ 11111111h
P_ESI equ 22222222h
P_EDI equ 33333333h
P_EBP equ 44444444h
EAX_CONTEXTO equ 0001FFF8h   ; (DOSCALLS id 1 << 16) | 0xFFF8, api/doscalls.toml

_TEXT segment dword public use32 'CODE'
    assume cs:_TEXT, ds:DGROUP

public xp_es_raise
xp_es_raise proc near
    mov ecx, [esp + 4]
    push es
    mov ax, cs
    mov es, ax
    push ecx
    call DosRaiseException
    lea esp, [esp + 4]
    xor edx, edx
    test eax, eax
    jnz er1
    or edx, 1
er1:
    mov ax, es
    mov cx, cs
    cmp ax, cx
    jne er2
    or edx, 2
er2:
    pop es
    mov eax, edx
    ret
xp_es_raise endp

public xp_es_unwind
xp_es_unwind proc near
    push ebx
    push esi
    push edi
    push ebp
    push es
    mov esp_antes, esp
    mov ax, cs
    mov es, ax
    push 0
    push offset eu_llego
    push 0FFFFFFFFh
    call DosUnwindException
    xor edx, edx
    jmp eu_fin
eu_llego:
    mov edx, 1
    mov ax, es
    mov cx, cs
    cmp ax, cx
    jne eu_fin
    or edx, 2
eu_fin:
    mov esp, esp_antes
    pop es
    pop ebp
    pop edi
    pop esi
    pop ebx
    mov eax, edx
    ret
xp_es_unwind endp

public xp_es_exit
xp_es_exit proc near
    mov ecx, [esp + 4]
    mov ax, cs
    mov es, ax
    push ecx
    push 1
    call DosExit
ee_nunca:
    jmp ee_nunca
xp_es_exit endp

public xp_registros
xp_registros proc near
    push ebx
    push esi
    push edi
    push ebp
    mov ecx, [esp + 20]
    mov ebx, P_EBX
    mov esi, P_ESI
    mov edi, P_EDI
    mov ebp, P_EBP
    mov esp_antes, esp
    std
    push ecx
    call DosRaiseException
    pushfd
    pop ecx
    lea esp, [esp + 4]
    cld
    xor edx, edx
    cmp esp, esp_antes
    jne r1
    or edx, 1
r1: cmp ebx, P_EBX
    jne r2
    or edx, 2
r2: cmp esi, P_ESI
    jne r3
    or edx, 4
r3: cmp edi, P_EDI
    jne r4
    or edx, 8
r4: cmp ebp, P_EBP
    jne r5
    or edx, 16
r5: test ecx, 400h
    jz r6
    or edx, 32
r6: test eax, eax
    jnz r7
    or edx, 64
r7: mov eax, edx
    pop ebp
    pop edi
    pop esi
    pop ebx
    ret
xp_registros endp

public xp_flags
xp_flags proc near
    push dword ptr [esp + 4]
    call DosRaiseException
    pushfd
    pop eax
    lea esp, [esp + 4]
    cld
    ret
xp_flags endp

public xp_vmcall
xp_vmcall proc near
    push ebx
    push esi
    push edi
    push ebp
    mov ecx, [esp + 20]
    mov ebx, P_EBX
    mov esi, P_ESI
    mov edi, P_EDI
    mov ebp, P_EBP
    push ecx
    mov edx, esp
    mov eax, EAX_CONTEXTO
    db 0Fh, 01h, 0C1h          ; vmcall
    lea esp, [esp + 4]
    xor edx, edx
    cmp ebx, P_EBX
    jne v1
    or edx, 1
v1: cmp esi, P_ESI
    jne v2
    or edx, 2
v2: cmp edi, P_EDI
    jne v3
    or edx, 4
v3: cmp ebp, P_EBP
    jne v4
    or edx, 8
v4: mov _xp_mascara, edx
    pop ebp
    pop edi
    pop esi
    pop ebx
    ret
xp_vmcall endp

public xp_cargo_mal
xp_cargo_mal proc near
    push 77
    push 1
    call DosExit
xm: jmp xm
xp_cargo_mal endp

public xp_falla_ss
xp_falla_ss proc near
    mov ecx, [esp + 4]
    mov eax, [esp + 8]
    mov ss, cx
    mov esp, eax
    db 0Fh, 0Bh                ; ud2
fs1: jmp fs1
xp_falla_ss endp

public xp_falla_ss_espera
xp_falla_ss_espera proc near
    mov ecx, [esp + 12]
    mov edx, [esp + 16]
    mov eax, [esp + 8]
    mov ebx, [esp + 4]
    mov ss, bx
    mov esp, eax
    mov dword ptr [ecx], 1
fe1:
    db 0F3h, 90h               ; pause
    cmp dword ptr [edx], 0
    je fe1
    db 0Fh, 0Bh                ; ud2
fe2: jmp fe2
xp_falla_ss_espera endp

public xp_falla_esp
xp_falla_esp proc near
    mov eax, [esp + 4]
    mov esp, eax
    db 0Fh, 0Bh                ; ud2
fs2: jmp fs2
xp_falla_esp endp

public xp_fs0
xp_fs0 proc near
    mov eax, fs:[0]
    ret
xp_fs0 endp

public xp_poner_fs0
xp_poner_fs0 proc near
    mov eax, [esp + 4]
    mov fs:[0], eax
    ret
xp_poner_fs0 endp

public xp_segs
xp_segs proc near
    mov ecx, [esp + 4]
    xor eax, eax
    mov ax, cs
    mov [ecx], eax
    mov ax, ds
    mov [ecx + 4], eax
    mov ax, es
    mov [ecx + 8], eax
    mov ax, fs
    mov [ecx + 12], eax
    mov ax, gs
    mov [ecx + 16], eax
    mov ax, ss
    mov [ecx + 20], eax
    ret
xp_segs endp
_TEXT ends
end
