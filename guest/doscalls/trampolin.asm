; DOSCALLS trampoline (Spec S6b, «Bloque de arranque y trampolín»; D-28,
; D-37, D-150, D-171). Hand-written for wasm.
;
; Entry state (os2proc.thread_start): EIP = DOS_TRAMPOLINE, ESP = exe_esp - 4
; with [ESP] = address of the startup block, EAX to EDI and EBP in 0, FS =
; TIB and GS = 0. The startup block (arranque.inc) is untrusted memory shared
; only with lib/os2exec; the trampoline keeps its own state in the data object
; of DOSCALLS, which every process instantiates privately (D-148).
;
; 1. For every init[i]: EAX to EDI and EBP in 0, EFLAGS = 0x202 (D-171),
;    push 0 and hmod, call the entry routine and restore ESP from the own
;    copy. If EAX = 0, call
;    os2proc.start_fail(hmod, eax) through its private stub (no return).
; 2. Copy the EXE data from the block, put ESP at exe_esp and build the D-37
;    frame: [ESP+16] command line, [ESP+12] environment, [ESP+8] 0, [ESP+4]
;    exe_hmod, [ESP+0] DOS_EXIT_STUB.
; 3. Zero the stack below the frame that the trampoline may have used.
; 4. Call os2proc.start_done through its private stub. From here on the
;    block is not read.
; 5. EAX to EDI and EBP in 0, EFLAGS = 0x202 (popfd) and jump to the entry of
;    the EXE.
;
; Since Spec S10 (R7), DOS_THREAD_ENTRY is the entry of the threads of
; DosCreateThread; it never reads the startup block.

.386p
.model flat

include arranque.inc

; Bytes zeroed below the D-37 frame (step 3), bounded by the stack base
; (tib_pstack, FS:[4]).
LIMPIEZA        equ 64

extrn DosExit:near
extrn DOS_START_FAIL:near
extrn DOS_START_DONE:near

_DATA segment dword public use32 'DATA'
tr_bloque       dd 0        ; address of the startup block
tr_esp          dd 0        ; exe_esp - 4: ESP before every entry routine
tr_i            dd 0        ; next element of init[]
tr_hmod         dd 0        ; hmod of the routine being called
tr_dest         dd 0        ; entry routine, then entry of the EXE
_DATA ends

_TEXT segment dword public use32 'CODE'

public DOS_TRAMPOLINE
DOS_TRAMPOLINE proc near
    mov esi, [esp]
    mov tr_bloque, esi
    mov tr_esp, esp
    mov tr_i, 0
siguiente:
    mov esi, tr_bloque
    mov ecx, tr_i
    cmp ecx, [esi + ARR_N_INIT]
    jae fin_init
    cmp ecx, ARR_MAX_INIT
    jae fin_init
    lea ebx, [esi + ecx * ARR_INIT_TAM + ARR_INIT]
    mov eax, [ebx + ARR_INIT_HMOD]
    mov tr_hmod, eax
    mov eax, [ebx + ARR_INIT_ENTRADA]
    mov tr_dest, eax
    ; Step 1: the program stack and the registers of LX §2.3.
    mov esp, tr_esp
    push 0
    push tr_hmod
    xor eax, eax
    xor ebx, ebx
    xor ecx, ecx
    xor edx, edx
    xor esi, esi
    xor edi, edi
    xor ebp, ebp
    push 202h                       ; the xors leave ZF and PF set (D-171)
    popfd
    call dword ptr tr_dest          ; its return address overwrites the EFLAGS word
    mov esp, tr_esp
    test eax, eax
    jz fallo
    inc tr_i
    jmp siguiente
fallo:
    push eax
    push tr_hmod
    call DOS_START_FAIL
parar:
    jmp parar
fin_init:
    ; Step 2: D-37 frame at exe_esp.
    mov esi, tr_bloque
    mov eax, [esi + ARR_EXE_ENTRADA]
    mov tr_dest, eax
    mov esp, [esi + ARR_EXE_ESP]
    push dword ptr [esi + ARR_LINEA]
    push dword ptr [esi + ARR_ENTORNO]
    push 0
    push dword ptr [esi + ARR_EXE_HMOD]
    push offset DOS_EXIT_STUB
    ; Step 3: zero [max(ESP - LIMPIEZA, tib_pstack), ESP).
    mov edi, esp
    sub edi, LIMPIEZA
    mov eax, dword ptr fs:[4]
    cmp edi, eax
    jae limpiar
    mov edi, eax
limpiar:
    mov ecx, esp
    sub ecx, edi
    jbe limpio
    shr ecx, 2
    xor eax, eax
    cld
    rep stosd
limpio:
    ; Step 4.
    call DOS_START_DONE
    ; Step 5.
    xor eax, eax
    xor ebx, ebx
    xor ecx, ecx
    xor edx, edx
    xor esi, esi
    xor edi, edi
    xor ebp, ebp
    push 202h
    popfd
    mov dword ptr [esp - 4], 0      ; return of start_done and EFLAGS word
    jmp dword ptr tr_dest
DOS_TRAMPOLINE endp

; Return of the entry of the EXE (D-37): DosExit(EXIT_PROCESS, EAX).
DOS_EXIT_STUB proc near
    push eax
    push 1
    call DosExit
salir:
    jmp salir
DOS_EXIT_STUB endp

; Entry of every thread of DosCreateThread (Spec S10, R7; D-208), exported
; at the private ordinal 0xFFF3. Entry state (os2proc.thread_start): ESP =
; top of the stack - 8 with [ESP] = pfn and [ESP+4] = param, EAX to EDI and
; EBP in 0, FS = TIB of the thread. It resets the FPU (FNINIT: control word
; 0x037F, observed in HILOS), turns [ESP] into the return address
; DOS_THREAD_EXIT and calls pfn near, with system linkage: at the first
; instruction of pfn, [ESP] = DOS_THREAD_EXIT, [ESP+4] = param, ESP = top - 8,
; EAX to EDI and EBP in 0 and EFLAGS = 0x202, as observed in HILOS. The return
; is a ret onto pfn, so that no register holds it.
public DOS_THREAD_ENTRY
DOS_THREAD_ENTRY proc near
    fninit
    pop eax                         ; pfn; [ESP] = param
    push offset DOS_THREAD_EXIT
    push eax
    xor eax, eax
    xor ebx, ebx
    xor ecx, ecx
    xor edx, edx
    xor esi, esi
    xor edi, edi
    xor ebp, ebp
    push 202h
    popfd
    mov dword ptr [esp - 4], 0      ; the EFLAGS word
    ret
DOS_THREAD_ENTRY endp

; Return of pfn (D-208): DosExit(EXIT_THREAD, EAX), with the EAX of pfn
; untouched.
DOS_THREAD_EXIT proc near
    push eax
    push 0
    call DosExit
hilo_salir:
    jmp hilo_salir
DOS_THREAD_EXIT endp

_TEXT ends
end
