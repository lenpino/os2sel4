; ENTRADA.EXE (Spec S6b, case 4): saves the registers, EFLAGS, FS, GS and
; [ESP+0..16] at entry, before changing anything, and writes them to COM1
; with DosWrite in two lines that test-s6b.sh compares with D-37 and D-150:
;   ENTRADA eax=… ebx=… ecx=… edx=… esi=… edi=… ebp=… esp=… efl=… fs=… gs=…
;   ENTRADA p0=… p4=… p8=… p12=… p16=… env=<first 2 bytes> linea=<text>
; Then it ends with DosExit(EXIT_PROCESS, 0).
.386p
.model flat
extrn DosWrite:near
extrn DosExit:near

_DATA segment dword public use32 'DATA'
s_reg   dd 8 dup(0)     ; eax, ebx, ecx, edx, esi, edi, ebp, esp
s_efl   dd 0
s_fs    dd 0
s_gs    dd 0
s_pila  dd 5 dup(0)     ; [ESP+0], +4, +8, +12, +16
digitos db '0123456789ABCDEF'
e_reg   db ' eax=', 0, ' ebx=', 0, ' ecx=', 0, ' edx=', 0, ' esi=', 0, ' edi=', 0, ' ebp=', 0, ' esp=', 0
e_efl   db ' efl=', 0
e_fs    db ' fs=', 0
e_gs    db ' gs=', 0
e_pila  db ' p0=', 0, ' p4=', 0, ' p8=', 0, ' p12=', 0, ' p16=', 0
e_env   db ' env=', 0
e_linea db ' linea=', 0
e_ini   db 'ENTRADA', 0
e_fin   db 13, 10, 0
escrito dd 0
buf     db 512 dup(0)
_DATA ends

_TEXT segment dword public use32 'CODE'

public inicio
inicio proc near
    mov s_reg[0], eax
    mov s_reg[4], ebx
    mov s_reg[8], ecx
    mov s_reg[12], edx
    mov s_reg[16], esi
    mov s_reg[20], edi
    mov s_reg[24], ebp
    mov s_reg[28], esp
    pushfd
    pop s_efl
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
    xor eax, eax
    mov ax, fs
    mov s_fs, eax
    mov ax, gs
    mov s_gs, eax

    ; First line: registers.
    mov edi, offset buf
    mov esi, offset e_ini
    call texto
    mov esi, offset e_reg
    mov ebx, offset s_reg
    mov ebp, 8
regs:
    call texto
    mov eax, [ebx]
    call hex8
    add ebx, 4
    dec ebp
    jnz regs
    mov esi, offset e_efl
    call texto
    mov eax, s_efl
    call hex8
    mov esi, offset e_fs
    call texto
    mov eax, s_fs
    call hex4
    mov esi, offset e_gs
    call texto
    mov eax, s_gs
    call hex4
    mov esi, offset e_fin
    call texto
    call escribir

    ; Second line: the D-37 frame, the environment and the command line.
    mov edi, offset buf
    mov esi, offset e_ini
    call texto
    mov esi, offset e_pila
    mov ebx, offset s_pila
    mov ebp, 5
pila:
    call texto
    mov eax, [ebx]
    call hex8
    add ebx, 4
    dec ebp
    jnz pila
    mov esi, offset e_env
    call texto
    mov edx, s_pila[12]
    movzx eax, word ptr [edx]
    call hex4
    mov esi, offset e_linea
    call texto
    mov esi, s_pila[16]
    mov ecx, 64
    call texto_n
    mov esi, offset e_fin
    call texto
    call escribir

    push 0
    push 1
    call DosExit
fin:
    jmp fin
inicio endp

; Copies the zero-terminated text at esi to edi; leaves esi after the zero.
texto proc near
t1: lodsb
    test al, al
    jz t2
    stosb
    jmp t1
t2: ret
texto endp

; Like texto, with at most ecx bytes.
texto_n proc near
n1: lodsb
    test al, al
    jz n2
    stosb
    loop n1
n2: ret
texto_n endp

; eax as 8 hexadecimal digits at edi.
hex8 proc near
    mov ecx, 8
    jmp hex
hex8 endp

; The low 16 bits of eax as 4 hexadecimal digits at edi.
hex4 proc near
    shl eax, 16
    mov ecx, 4
hex4 endp

hex proc near
h1: rol eax, 4
    mov edx, eax
    and edx, 0Fh
    mov dl, digitos[edx]
    mov [edi], dl
    inc edi
    loop h1
    ret
hex endp

; DosWrite(1, buf, edi - buf, &escrito).
escribir proc near
    mov eax, edi
    sub eax, offset buf
    push offset escrito
    push eax
    push offset buf
    push 1
    call DosWrite
    add esp, 16
    ret
escribir endp

_TEXT ends
STACK segment dword stack use32 'STACK'
    db 2000h dup(?)
STACK ends
end inicio
