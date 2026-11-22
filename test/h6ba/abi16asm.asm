; 16-bit calls of the test of the segmented ABI (Spec H6b, R6; D-274) and of
; the measurement VIOMED (test/h6bm). Test code without runtime. Unlike
; test/s0/lib/thunk16.asm, which saves and restores every register around
; the call, this transition loads known values into the registers that the
; entry must keep, and records them right after the entry returns, in 16-bit
; code, before anything else changes them.
;
; The C side fills a control block at offset CTL of a 64 KB stack block,
; aligned to 64 KB below 512 MB, and puts the arguments, already in _Pascal
; order, at offset sp of the same block (sp < CTL). Its selector comes from
; the compatibility mapping, (address >> 13) | 7 (docs/fuentes.md,
; «Transición a 16 bits de las sondas»). The offsets of the block are the
; ABI_* constants of abi16.h.
;
; abi_llamar(pila, sp, cual) switches SS:SP to the block and jumps to one of
; the 16-bit routines:
;   cual 0, abi_paso16: loads EBX, ECX, EDX, ESI, EDI, EBP, DS, ES, FS and
;     GS from the block, sets or clears DF, optionally reads ES:[0], records
;     EFLAGS and SP, calls the 16:16 target, then writes a mark and records
;     SP, EFLAGS, EAX to EBP and DS, ES, FS, GS and SS.
;   cual 1, abi_bucle16: calls the target ABI_VECES times, pushing each time
;     the frame of VioGetCurPos (two 16:16 pointers and an hvio of 0), and
;     records how many calls did not return 0.
; It returns to the 32-bit code with the registers of the caller restored.
;
; abi_plano(dir16) calls dir16 from 16-bit code with SS and ESP still the
; flat 32-bit stack of the thread: a frame that the monitor must reject as
; #SS (Spec H6b, R5). It does not return.
;
; The 16:16 addresses of the VIOCALLS and KBDCALLS entries are fixups that
; the loader fills (abi16.lnk binds every name to its ordinal; docs/fuentes.md,
; «Ordinales de 16 bits del subconjunto»).
.386p

CTL equ 0FF00h

C_DESTINO equ 0
C_EIP32 equ 4
C_CS32 equ 8
E_EBX equ 12
E_ECX equ 16
E_EDX equ 20
E_ESI equ 24
E_EDI equ 28
E_EBP equ 32
E_DS equ 36
E_ES equ 38
E_FS equ 40
E_GS equ 42
E_DF equ 44
E_TOCAR equ 46
S_FLAGS_ANTES equ 48
S_SP_ANTES equ 52
S_SP_DESPUES equ 56
S_MARCA equ 60
S_EAX equ 64
S_EBX equ 68
S_ECX equ 72
S_EDX equ 76
S_ESI equ 80
S_EDI equ 84
S_EBP equ 88
S_FLAGS equ 92
S_DS equ 96
S_ES equ 98
S_FS equ 100
S_GS equ 102
S_SS equ 104
B_VECES equ 108
B_P1 equ 112
B_P2 equ 116
B_ERRORES equ 120

MARCA equ 0A5h

extrn VIO16GETMODE:far
extrn VIO16GETCURPOS:far
extrn VIO16SETCURPOS:far
extrn VIO16WRTTTY:far
extrn VIO16WRTCELLSTR:far
extrn VIO16READCELLSTR:far
extrn VIO16SCROLLUP:far
extrn KBD16FLUSHBUFFER:far

; --- 16-bit code ----------------------------------------------------------------

_TEXT16 segment word public use16 'CODE'
; 16:16 addresses written by the loader (fixups to the 16:16 alias and to the
; imports). The order of tabla16 is the one of the ABI_E_* indexes of abi16.h.
rutinas16 label dword
    dd abi_paso16
    dd abi_bucle16
plano16_ptr dd abi_plano16
tabla16 label dword
    dd VIO16GETMODE
    dd VIO16GETCURPOS
    dd VIO16SETCURPOS
    dd VIO16WRTTTY
    dd VIO16WRTCELLSTR
    dd VIO16READCELLSTR
    dd VIO16SCROLLUP
    dd KBD16FLUSHBUFFER
    dd abi_vacia16
fin16 label dword

abi_paso16 proc far
    mov ebx, dword ptr ss:[CTL + E_EBX]
    mov ecx, dword ptr ss:[CTL + E_ECX]
    mov edx, dword ptr ss:[CTL + E_EDX]
    mov esi, dword ptr ss:[CTL + E_ESI]
    mov edi, dword ptr ss:[CTL + E_EDI]
    mov ebp, dword ptr ss:[CTL + E_EBP]
    mov ax, word ptr ss:[CTL + E_DS]
    mov ds, ax
    mov ax, word ptr ss:[CTL + E_ES]
    mov es, ax
    mov ax, word ptr ss:[CTL + E_FS]
    mov fs, ax
    mov ax, word ptr ss:[CTL + E_GS]
    mov gs, ax
    test word ptr ss:[CTL + E_TOCAR], 1
    jz no_tocar
    mov al, byte ptr es:[0]
no_tocar:
    test word ptr ss:[CTL + E_DF], 1
    jz df_cero
    std
    jmp short df_hecho
df_cero:
    cld
df_hecho:
    pushfd
    pop dword ptr ss:[CTL + S_FLAGS_ANTES]
    mov word ptr ss:[CTL + S_SP_ANTES], sp
    call dword ptr ss:[CTL + C_DESTINO]
    ; The resume point: the instruction right after the far call.
    mov byte ptr ss:[CTL + S_MARCA], MARCA
    mov word ptr ss:[CTL + S_SP_DESPUES], sp
    pushfd
    pop dword ptr ss:[CTL + S_FLAGS]
    mov dword ptr ss:[CTL + S_EAX], eax
    mov dword ptr ss:[CTL + S_EBX], ebx
    mov dword ptr ss:[CTL + S_ECX], ecx
    mov dword ptr ss:[CTL + S_EDX], edx
    mov dword ptr ss:[CTL + S_ESI], esi
    mov dword ptr ss:[CTL + S_EDI], edi
    mov dword ptr ss:[CTL + S_EBP], ebp
    mov word ptr ss:[CTL + S_DS], ds
    mov word ptr ss:[CTL + S_ES], es
    mov word ptr ss:[CTL + S_FS], fs
    mov word ptr ss:[CTL + S_GS], gs
    mov word ptr ss:[CTL + S_SS], ss
    push dword ptr ss:[CTL + C_CS32]
    push dword ptr ss:[CTL + C_EIP32]
    db 66h                  ; operand size 32: RETF pops EIP and CS of 32 bits
    retf
abi_paso16 endp

abi_bucle16 proc far
    mov dword ptr ss:[CTL + B_ERRORES], 0
    mov ecx, dword ptr ss:[CTL + B_VECES]
otra:
    push dword ptr ss:[CTL + B_P1]
    push dword ptr ss:[CTL + B_P2]
    xor ax, ax
    push ax                 ; hvio 0
    call dword ptr ss:[CTL + C_DESTINO]
    test ax, ax
    jz bien
    inc dword ptr ss:[CTL + B_ERRORES]
bien:
    dec ecx
    jnz otra
    push dword ptr ss:[CTL + C_CS32]
    push dword ptr ss:[CTL + C_EIP32]
    db 66h
    retf
abi_bucle16 endp

; Entered with SS:ESP the flat stack and EBX the flat address of the 16:16
; target (DS is the flat data selector).
abi_plano16 proc far
    call dword ptr [ebx]
colgado:
    jmp short colgado
abi_plano16 endp

; An empty entry with the frame of VioGetCurPos (10 bytes): the cost of
; abi_bucle16 without the VMCALL.
abi_vacia16 proc far
    xor ax, ax
    retf 10
abi_vacia16 endp
_TEXT16 ends

; --- 32-bit code ----------------------------------------------------------------

_DATA segment dword public use32 'DATA'
destino16 dd 0          ; far pointer 16:32 to a 16-bit routine: offset ...
          dw 0          ; ... and selector
guardado_esp dd 0
guardado_ss dw 0
objetivo_plano dd 0     ; 16:16 target of abi_plano
_DATA ends

DGROUP group _DATA

_TEXT segment dword public use32 'CODE'
    assume cs:_TEXT, ds:DGROUP

; Leaves in destino16 the 16:16 address in EAX as a far pointer 16:32.
poner_destino proc near
    movzx ecx, ax
    mov destino16, ecx
    shr eax, 16
    mov word ptr destino16[4], ax
    ret
poner_destino endp

; ULONG __syscall abi_dir16(ULONG i): the 16:16 address of entry i of
; tabla16, or 0 if i is out of the table.
public abi_dir16
abi_dir16 proc near
    mov ecx, [esp + 4]
    xor eax, eax
    cmp ecx, (offset fin16 - offset tabla16) / 4
    jae fuera
    ; Flat address first: a direct reference to a label of the USE16
    ; segment would be assembled with 16-bit addressing.
    mov eax, offset tabla16
    mov eax, [eax + ecx * 4]
fuera:
    ret
abi_dir16 endp

; void __syscall abi_llamar(ULONG pila, ULONG sp, ULONG cual)
public abi_llamar
abi_llamar proc near
    push ebp
    push ebx
    push esi
    push edi
    push ds
    push es
    push fs
    push gs
    ; [esp+36] pila, [esp+40] sp, [esp+44] cual
    mov ecx, [esp + 44]
    mov eax, offset rutinas16
    mov eax, [eax + ecx * 4]
    call poner_destino
    mov edx, [esp + 36]
    mov dword ptr [edx + CTL + C_EIP32], offset vuelta32
    xor eax, eax
    mov ax, cs
    mov [edx + CTL + C_CS32], eax
    mov ebx, [esp + 40]
    mov guardado_esp, esp
    mov guardado_ss, ss
    mov eax, edx
    shr eax, 13
    or eax, 7               ; selector of the stack block
    mov ss, ax
    mov esp, ebx
    jmp fword ptr destino16
vuelta32:
    mov ss, word ptr cs:guardado_ss
    mov esp, dword ptr cs:guardado_esp
    pop gs
    pop fs
    pop es
    pop ds
    pop edi
    pop esi
    pop ebx
    pop ebp
    cld
    ret
abi_llamar endp

; void __syscall abi_plano(ULONG dir16)
public abi_plano
abi_plano proc near
    mov eax, [esp + 4]
    mov objetivo_plano, eax
    mov eax, offset plano16_ptr
    mov eax, [eax]
    call poner_destino
    mov ebx, offset objetivo_plano
    jmp fword ptr destino16
abi_plano endp
_TEXT ends
end
