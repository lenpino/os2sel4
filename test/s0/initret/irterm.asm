; IRTERM.DLL (Spec S0, INITRET, variant CADENA): its entry routine returns 1;
; at initialization it writes «S0 INITRET.irterm init=1» to handle 1 and at
; termination «S0 INITRET.irterm term=1» to handle 2.
.386p
.model flat
extrn DosWrite:near

_DATA segment dword public use32 'DATA'
m_init  db 'S0 INITRET.irterm init=1', 13, 10
l_init  equ $ - m_init
m_term  db 'S0 INITRET.irterm term=1', 13, 10
l_term  equ $ - m_term
escrito dd 0
_DATA ends

_TEXT segment dword public use32 'CODE'
public IrtermEnt
IrtermEnt proc near
    cmp dword ptr [esp + 8], 0
    jne termina
    push offset escrito
    push l_init
    push offset m_init
    push 1
    jmp escribe
termina:
    push offset escrito
    push l_term
    push offset m_term
    push 2
escribe:
    call DosWrite
    add esp, 16
    mov eax, 1
    ret
IrtermEnt endp

public IrtermFun
IrtermFun proc near
    mov eax, 1
    ret
IrtermFun endp
_TEXT ends
end
