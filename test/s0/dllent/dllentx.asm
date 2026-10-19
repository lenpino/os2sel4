; DLLENTA.DLL and DLLENTB.DLL (Spec S0, DLLENT), assembled with -dDLL_A or
; -dDLL_B: their entry routine saves its state and notes it in DLLENTL.DLL.
; DLLENTA also exports DllentaOrden, which forwards to DllentOrden, so that
; DLLENT.EXE imports only DLLENTA and DLLENTB. Variant of R5 (Spec S0): every
; DLL counts its own initializations in its own memory; DllentxPropia
; returns the address of that record (count, then state) and DllentaPropiaL
; forwards to DllentPropia of DLLENTL.
.386p
.model flat
include estado.inc
extrn DllentAnotar:near
ifdef DLL_A
extrn DllentOrden:near
extrn DllentPropia:near
endif

_DATA segment dword public use32 'DATA'
propia  dd 0            ; own record: initializations, then est
est     dd 18 dup(0)
ifdef DLL_A
nombre  db 'DLLENTA', 0
else
nombre  db 'DLLENTB', 0
endif
_DATA ends

_TEXT segment dword public use32 'CODE'
public EntX
EntX proc near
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
EntX endp

; Returns the first character of the name of the DLL ('A' or 'B').
public DllentxLetra
DllentxLetra proc near
    movzx eax, byte ptr nombre[6]
    ret
DllentxLetra endp

public DllentxPropia
DllentxPropia proc near
    mov eax, offset propia
    ret
DllentxPropia endp

ifdef DLL_A
public DllentaOrden
DllentaOrden proc near
    jmp DllentOrden
DllentaOrden endp

public DllentaPropiaL
DllentaPropiaL proc near
    jmp DllentPropia
DllentaPropiaL endp
endif
_TEXT ends
end
