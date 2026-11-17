; Calls of the probe LDT (Spec H6b, R0) to DOSCALLS 425 (DosFlatToSel) and
; 426 (DosSelToFlat), whose convention has no source: nothing about it is
; assumed. ldt_llamar(cual, eax_in, pila_in, out) puts eax_in in EAX and
; pila_in on the stack as one doubleword, known values in the other
; registers and CF set, calls the import and records what comes back:
;   out[0] EAX  out[1] EBX  out[2] ECX  out[3] EDX
;   out[4] ESI  out[5] EDI  out[6] EBP  out[7] EFLAGS
;   out[8] bytes the call removed from the stack (ESP after - ESP before)
; cual = 0 calls DosFlatToSel and 1 DosSelToFlat. ESP and the registers of
; the caller are restored from memory afterwards, whatever the call did.
;
; ldt_leer(sel, off) (corrida LDT2, D-275, 8) loads sel in ES, reads the
; doubleword at ES:off and restores ES: the base of the descriptor is
; compared with a flat read of the same bytes, which are the probe's own.
;
; s0_lar(sel, r) and s0_lsl(sel, r): LAR and LSL on the selector sel; r[0]
; gets the access rights (as LAR loads them) or the limit; they return 1 if
; ZF was set (the descriptor is visible from ring 3) and 0 if not. Neither
; reads memory. They live here, not in lib/cpu.asm, so that the other probes
; keep their code unchanged (their dual references compare code sizes).
;
; s0_ptr16() returns the 16:16 pointer to rutina16, fixed by the loader
; with a 16:16 fixup with the alias flag: its selector is the one of the
; 16:16_ALIAS object of this probe.
;
; s0_sldt() (LDTD, Spec H6b, R3) returns the selector that LDTR holds, with
; SLDT; it is not privileged while CR4.UMIP is 0.
;
; With LDT_DUAL (LDTD.EXE, the dual variant of R3) ldt_llamar and its imports
; are left out: os2sel4 has no DOSCALLS 425 and 426 before R4.
.386p
.model flat
ifndef LDT_DUAL
extrn DosFlatToSel:near
extrn DosSelToFlat:near
endif

_TEXT16 segment word public use16 'CODE'
ptr16 dd rutina16
rutina16 proc far
    retf
rutina16 endp
_TEXT16 ends

_DATA segment dword public use32 'DATA'
g_out dd 0
g_cual dd 0
g_eax dd 0
g_pila dd 0
g_esp dd 0
g_antes dd 0
g_res dd 0
g_fl dd 0
_DATA ends

DGROUP group _DATA

_TEXT segment dword public use32 'CODE'
    assume cs:_TEXT, ds:DGROUP

public s0_ptr16
s0_ptr16 proc near
    mov eax, offset ptr16
    mov eax, [eax]
    ret
s0_ptr16 endp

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

public ldt_leer
ldt_leer proc near
    mov ecx, [esp + 4]
    mov edx, [esp + 8]
    push es
    mov es, cx
    mov eax, es:[edx]
    pop es
    ret
ldt_leer endp

public s0_sldt
s0_sldt proc near
    xor eax, eax
    sldt ax
    ret
s0_sldt endp

ifndef LDT_DUAL
public ldt_llamar
ldt_llamar proc near
    push ebp
    push ebx
    push esi
    push edi
    mov eax, [esp + 20]
    mov g_cual, eax
    mov eax, [esp + 24]
    mov g_eax, eax
    mov eax, [esp + 28]
    mov g_pila, eax
    mov eax, [esp + 32]
    mov g_out, eax
    mov g_esp, esp
    push g_pila
    mov g_antes, esp
    mov ebx, 0B0B0B0B0h
    mov ecx, 0C0C0C0C0h
    mov edx, 0D0D0D0D0h
    mov esi, 51515151h
    mov edi, 0D1D1D1D1h
    mov ebp, 0E0E0E0E0h
    mov eax, g_eax
    cmp g_cual, 0
    jne s2f
    stc
    call DosFlatToSel
    jmp despues
s2f:
    stc
    call DosSelToFlat
despues:
    mov g_res, eax
    pushfd
    pop eax
    mov g_fl, eax
    mov eax, g_out
    push ecx
    mov ecx, g_res
    mov [eax], ecx
    pop ecx
    mov [eax + 4], ebx
    mov [eax + 8], ecx
    mov [eax + 12], edx
    mov [eax + 16], esi
    mov [eax + 20], edi
    mov [eax + 24], ebp
    mov ecx, g_fl
    mov [eax + 28], ecx
    mov ecx, esp
    sub ecx, g_antes
    mov [eax + 32], ecx
    mov esp, g_esp
    pop edi
    pop esi
    pop ebx
    pop ebp
    ret
ldt_llamar endp
endif
_TEXT ends
end
