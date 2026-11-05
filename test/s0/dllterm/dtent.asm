; Entry routine of the DLLs of DLLTERM (Spec S13, R0). Saves FS, the general
; registers and EFLAGS exactly as the loader left them, calls
; DtEntrada(&bloque) with system linkage and returns its EAX with every
; other register and EFLAGS restored. The block, from low to high address:
;   fs eax ebx ecx edx esi edi ebp eflags | return address, [ESP+4], [ESP+8]
; so the ESP at the entry is the address of the return address.
.386p
.model flat
extrn DtEntrada:near

_TEXT segment dword public use32 'CODE'
public DtEnt
DtEnt proc near
    pushfd
    push ebp
    push edi
    push esi
    push edx
    push ecx
    push ebx
    push eax
    xor eax, eax
    mov ax, fs
    push eax
    mov eax, esp
    push eax
    call DtEntrada
    add esp, 8
    mov [esp], eax
    pop eax
    pop ebx
    pop ecx
    pop edx
    pop esi
    pop edi
    pop ebp
    popfd
    ret
DtEnt endp
_TEXT ends
end
