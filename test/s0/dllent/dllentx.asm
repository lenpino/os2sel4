; DLLENTA.DLL and DLLENTB.DLL (Spec S0, DLLENT), assembled with -dDLL_A or
; -dDLL_B: their entry routine saves its state and notes it in DLLENTL.DLL.
; DLLENTA also exports DllentaOrden, which forwards to DllentOrden, so that
; DLLENT.EXE imports only DLLENTA and DLLENTB.
.386p
.model flat
include estado.inc
extrn DllentAnotar:near
ifdef DLL_A
extrn DllentOrden:near
endif

_DATA segment dword public use32 'DATA'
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

ifdef DLL_A
public DllentaOrden
DllentaOrden proc near
    jmp DllentOrden
DllentaOrden endp
endif
_TEXT ends
end
