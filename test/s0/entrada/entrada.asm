; ENTRADA.EXE (Spec S0, group A; D-37, D-40, D-41, D-151): entry of the EXE
; written in assembly, before any runtime code. It saves EAX to EDI, EBP,
; ESP, EFLAGS, the segment registers, [ESP+0..16], LSL of 0x150B, the first
; 0x30 bytes of the thread block (fs:[0..2Fh]) and the 0x10 bytes at the
; address in fs:[0Ch] (TIB2), then calls informe(&estado) (informe.c) and
; returns to [ESP+0] with EAX = 42: the exit code shows whether returning
; from the entry ends the process with DosExit(EXIT_PROCESS, EAX).
.386p
.model flat
extrn informe:near

_DATA segment dword public use32 'DATA'
public estado
estado label dword
s_gen   dd 8 dup(0)     ; eax, ebx, ecx, edx, esi, edi, ebp, esp
s_efl   dd 0
s_seg   dd 6 dup(0)     ; cs, ds, es, ss, fs, gs
s_pila  dd 5 dup(0)     ; [ESP+0], +4, +8, +12, +16
s_lslok dd 0            ; 1 if LSL set ZF
s_lsl   dd 0
s_tib   db 30h dup(0)   ; fs:[0..2Fh]
s_tib2  db 10h dup(0)   ; [fs:[0Ch] .. +0Fh]
_DATA ends

_TEXT segment dword public use32 'CODE'
inicio proc near
    mov s_gen[0], eax
    mov s_gen[4], ebx
    mov s_gen[8], ecx
    mov s_gen[12], edx
    mov s_gen[16], esi
    mov s_gen[20], edi
    mov s_gen[24], ebp
    mov s_gen[28], esp
    pushfd
    pop s_efl
    mov word ptr s_seg[0], cs
    mov word ptr s_seg[4], ds
    mov word ptr s_seg[8], es
    mov word ptr s_seg[12], ss
    mov word ptr s_seg[16], fs
    mov word ptr s_seg[20], gs
    mov eax, [esp]
    mov s_pila[0], eax
    mov eax, [esp + 4]
    mov s_pila[4], eax
    mov eax, [esp + 8]
    mov s_pila[8], eax
    mov eax, [esp + 12]
    mov s_pila[12], eax
    mov eax, [esp + 16]
    mov s_pila[16], eax

    mov eax, 150Bh
    lsl edx, eax
    jnz sin_lsl
    mov s_lslok, 1
    mov s_lsl, edx
sin_lsl:

    xor ecx, ecx
copia_tib:
    mov al, fs:[ecx]
    mov s_tib[ecx], al
    inc ecx
    cmp ecx, 30h
    jb copia_tib

    mov edx, fs:[0Ch]
    test edx, edx
    jz sin_tib2
    xor ecx, ecx
copia_tib2:
    mov al, [edx + ecx]
    mov s_tib2[ecx], al
    inc ecx
    cmp ecx, 10h
    jb copia_tib2
sin_tib2:

    push offset estado
    call informe
    add esp, 4
    mov eax, 42
    ret
inicio endp
_TEXT ends

STACK segment dword stack use32 'STACK'
    db 8000h dup(?)
STACK ends
end inicio
