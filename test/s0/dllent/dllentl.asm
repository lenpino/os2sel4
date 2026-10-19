; DLLENTL.DLL (Spec S0, DLLENT): imported by DLLENTA.DLL and DLLENTB.DLL.
; Its entry routine saves its own state and notes it first; DllentAnotar
; (system linkage) notes the others in the order they call it; DllentOrden
; returns the address of the list: n, then n pairs (name, state).
; DllentPropia returns the address of its own record (Spec S0, R5): the
; number of initializations it saw, then its state.
.386p
.model flat
include estado.inc

_DATA segment dword public use32 'DATA'
lista   dd 0            ; n
pares   dd 16 dup(0)    ; up to 8 pairs (address of the name, address of the state)
propia  dd 0            ; own record: initializations, then est
est     dd 18 dup(0)
nombre  db 'DLLENTL', 0
_DATA ends

_TEXT segment dword public use32 'CODE'
public EntL
EntL proc near
    GUARDAR est
    cmp dword ptr [esp + 8], 0
    jne salir
    inc propia
    push offset est
    push offset nombre
    call DllentAnotar
    add esp, 8
salir:
    mov eax, 1
    ret
EntL endp

public DllentAnotar
DllentAnotar proc near
    mov ecx, lista
    cmp ecx, 8
    jae lleno
    mov eax, [esp + 4]
    mov pares[ecx * 8], eax
    mov eax, [esp + 8]
    mov pares[ecx * 8 + 4], eax
    inc lista
lleno:
    ret
DllentAnotar endp

public DllentOrden
DllentOrden proc near
    mov eax, offset lista
    ret
DllentOrden endp

public DllentPropia
DllentPropia proc near
    mov eax, offset propia
    ret
DllentPropia endp
_TEXT ends
end
