; LIBERA.EXE (Spec S10, R1; D-212): DosAllocMem of one committed writable
; page, a write and a read of it, DosFreeMem and a second read of the same
; address. The second read must end the process with an exception
; (motivo=excepcion): the freed page is no longer mapped for the guest.
; Reaching DosExit ends it with code 1; a failing API, with code 2 or 3.
; COM1: «LIBERA antes» after the first read, «LIBERA despues» only if the
; second read completes. A functional regression test: in B (nested VT-x)
; it does not tell whether the translation was invalidated (test/s10).
.386p
.model flat
extrn DosAllocMem:near
extrn DosFreeMem:near
extrn DosWrite:near
extrn DosExit:near
_DATA segment dword public use32 'DATA'
pagina  dd 0
escrito dd 0
antes   db 'LIBERA antes', 0Dh, 0Ah
ANTES_LARGO equ $ - antes
despues db 'LIBERA despues', 0Dh, 0Ah
DESPUES_LARGO equ $ - despues
_DATA ends
_TEXT segment dword public use32 'CODE'
public inicio
inicio proc near
    push 13h                    ; PAG_COMMIT | PAG_WRITE | PAG_READ
    push 1000h
    push offset pagina
    call DosAllocMem
    add esp, 12
    mov ecx, 2
    test eax, eax
    jnz salir
    mov edx, pagina
    mov dword ptr [edx], 5A5A5A5Ah
    mov eax, [edx]
    push offset escrito
    push ANTES_LARGO
    push offset antes
    push 1
    call DosWrite
    add esp, 16
    push pagina
    call DosFreeMem
    add esp, 4
    mov ecx, 3
    test eax, eax
    jnz salir
    mov edx, pagina
    mov eax, [edx]              ; must raise the exception
    push offset escrito
    push DESPUES_LARGO
    push offset despues
    push 1
    call DosWrite
    add esp, 16
    mov ecx, 1
salir:
    push ecx
    push 1
    call DosExit
inicio endp
_TEXT ends
STACK segment dword stack use32 'STACK'
    db 1000h dup(?)
STACK ends
end inicio
