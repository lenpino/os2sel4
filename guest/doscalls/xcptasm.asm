; Exception handling of the guest DOSCALLS.DLL, the parts that need the
; registers (Spec H7b, R1; D-298, D-299, D-303). Written by hand; the C part
; is xcpt.c, whose comment gives the behaviours and their marks.
;
;   dos_raise_exception      356, _System: builds the CONTEXTRECORD of the
;                            caller and goes to xcpt_raise_c, which never
;                            returns (decision 2, point 7: EIP = the return
;                            address, ESP = the ESP of the caller after the
;                            return, EAX = 0, the other registers of the
;                            caller, ContextFlags 7)
;   dos_unwind_exception     357, _System: the same CONTEXTRECORD, with the
;                            EAX of the caller, and xcpt_unwind_c, which
;                            never returns
;   dos_exit_envoltorio      the export of 234 (decision 1 of R1) and, since
;                            R3, what the returns of trampolin.asm call:
;                            with an empty chain it jumps to the stub DosExit
;                            with the registers, the flags and the stack
;                            untouched; with a termination in course, to
;                            xcpt_dosexit_reentrada, with the same frame;
;                            otherwise it builds the same CONTEXTRECORD and
;                            calls xcpt_salida_c (the notice), which never
;                            returns
;   xcpt_llamar              calls a handler, _System with four arguments,
;                            with DF as in the context, and clears DF after
;   DOS_XCPT_ENTRY           (Spec H7b, R2) where the monitor delivers an
;                            exception of the hardware: [ESP] = 0, [ESP + 4]
;                            = pReport and [ESP + 8] = pContext, the frame
;                            that the monitor wrote below the ESP of the
;                            fault; DF as at the fault [OBS PILA]. It clears
;                            DF for the C code and goes to xcpt_hw_c, which
;                            never returns
;   DOS_SIGNAL_ENTRY         (Spec H10, H10d) where the monitor delivers a
;                            signal, with the same frame; it clears DF and
;                            goes to xcpt_signal_c, which never returns
;
; The CONTEXTRECORD layout is that of bsexcpt.h (monitor/contexto.h has the
; same offsets).
.386p
.model flat
extrn xcpt_raise_c:near
extrn xcpt_unwind_c:near
extrn xcpt_via_salida:near
extrn xcpt_salida_c:near
extrn xcpt_dosexit_reentrada:near
extrn xcpt_hw_c:near
extrn xcpt_signal_c:near
extrn DosExit:near

CTX_TAM     equ 0B0h
CTX_FLAGS   equ 00h
CTX_GS      equ 70h
CTX_FS      equ 74h
CTX_ES      equ 78h
CTX_DS      equ 7Ch
CTX_EDI     equ 80h
CTX_ESI     equ 84h
CTX_EAX     equ 88h
CTX_EBX     equ 8Ch
CTX_ECX     equ 90h
CTX_EDX     equ 94h
CTX_EBP     equ 98h
CTX_EIP     equ 9Ch
CTX_CS      equ 0A0h
CTX_EFLAGS  equ 0A4h
CTX_ESP     equ 0A8h
CTX_SS      equ 0ACh
; CONTEXT_CONTROL | CONTEXT_INTEGER | CONTEXT_SEGMENTS (bsexcpt.h)
CTX_COMPLETO equ 7

_TEXT segment dword public use32 'CODE'
    assume cs:_TEXT

; captura: on entry [esp] = EFLAGS of the caller (pushed), [esp + 4] = return
; address, [esp + 8] = first argument; esp - CTX_TAM is the record. Leaves the
; record at esp; clears DF. Destroys EAX and ECX.
captura macro
    local ceros
    sub esp, CTX_TAM
    mov [esp + CTX_EAX], eax
    mov [esp + CTX_EBX], ebx
    mov [esp + CTX_ECX], ecx
    mov [esp + CTX_EDX], edx
    mov [esp + CTX_ESI], esi
    mov [esp + CTX_EDI], edi
    mov [esp + CTX_EBP], ebp
    mov eax, [esp + CTX_TAM + 4]
    mov [esp + CTX_EIP], eax
    lea eax, [esp + CTX_TAM + 8]
    mov [esp + CTX_ESP], eax
    mov eax, [esp + CTX_TAM]
    mov [esp + CTX_EFLAGS], eax
    xor eax, eax
    mov ax, cs
    mov [esp + CTX_CS], eax
    mov ax, ds
    mov [esp + CTX_DS], eax
    mov ax, es
    mov [esp + CTX_ES], eax
    mov ax, fs
    mov [esp + CTX_FS], eax
    mov ax, gs
    mov [esp + CTX_GS], eax
    mov ax, ss
    mov [esp + CTX_SS], eax
    mov dword ptr [esp + CTX_FLAGS], CTX_COMPLETO
    cld
    ; The floating-point area is not loaded (ContextFlags without bit 8): zeros.
    ; Through SS: a handler runs with the ES of the fault [OBS PILA], which may
    ; be a selector that cannot be written (SEL_LIMITE, SEL_SOLOLECTURA; R3).
    mov ecx, (CTX_GS - 4) / 4
ceros:
    mov dword ptr [esp + ecx * 4], 0
    dec ecx
    jnz ceros
    endm

public dos_raise_exception
dos_raise_exception proc near
    pushfd
    captura
    mov dword ptr [esp + CTX_EAX], 0
    mov eax, esp
    push eax                              ; pctx
    push dword ptr [esp + CTX_TAM + 12]   ; pexcept
    call xcpt_raise_c
nunca:
    jmp nunca
dos_raise_exception endp

public dos_unwind_exception
dos_unwind_exception proc near
    pushfd
    captura
    mov eax, esp
    push eax                              ; pctx
    push dword ptr [esp + CTX_TAM + 20]   ; pERepRec
    push dword ptr [esp + CTX_TAM + 20]   ; pTargetIP
    push dword ptr [esp + CTX_TAM + 20]   ; phandler
    call xcpt_unwind_c
nunca_des:
    jmp nunca_des
dos_unwind_exception endp

public dos_exit_envoltorio
dos_exit_envoltorio proc near
    pushfd
    push eax
    push ecx
    push edx
    cld
    call xcpt_via_salida
    cmp eax, 1                            ; VIA_STUB, VIA_REENTRADA, VIA_AVISO; pop keeps the flags
    pop edx
    pop ecx
    pop eax
    je reentrada
    ja aviso
    popfd
    jmp DosExit
aviso:
    captura
    mov eax, esp
    push eax                              ; pctx
    push dword ptr [esp + CTX_TAM + 16]   ; result
    push dword ptr [esp + CTX_TAM + 16]   ; action
    call xcpt_salida_c
nunca_sal:
    jmp nunca_sal
reentrada:
    popfd
    jmp xcpt_dosexit_reentrada
dos_exit_envoltorio endp

; ULONG xcpt_llamar(fn, pReport, pRegistro, pContexto, pDespachador, df), _System.
public xcpt_llamar
xcpt_llamar proc near
    push ebp
    mov ebp, esp
    push ebx
    push esi
    push edi
    push dword ptr [ebp + 24]   ; pDespachador
    push dword ptr [ebp + 20]   ; pContexto
    push dword ptr [ebp + 16]   ; pRegistro
    push dword ptr [ebp + 12]   ; pReport
    mov eax, [ebp + 8]
    cmp dword ptr [ebp + 28], 0
    je sin_df
    std
sin_df:
    call eax
    cld
    add esp, 16
    pop edi
    pop esi
    pop ebx
    pop ebp
    ret
xcpt_llamar endp

public DOS_XCPT_ENTRY
DOS_XCPT_ENTRY proc near
    cld
    jmp xcpt_hw_c
DOS_XCPT_ENTRY endp

public DOS_SIGNAL_ENTRY
DOS_SIGNAL_ENTRY proc near
    cld
    jmp xcpt_signal_c
DOS_SIGNAL_ENTRY endp

_TEXT ends
end
