; Helpers of EXCEPCIONES (Spec H7, R0; evidence for H7b), system linkage
; (arguments on the stack, the caller removes them):
;   xc_leer_ecx(dir)          mov ecx, dir; mov eax, [ecx]: the handler of
;                             the case continuar changes ECX in the context
;   xc_escribir(dir)          writes the byte 1 at dir
;   xc_cargar_es(sel)         loads ES with sel and restores it
;   xc_leer_es(sel, off)      reads the byte es:[off] with ES = sel
;   xc_escribir_es(sel, off)  writes the byte 1 at es:[off]
;   xc_lsl(sel, plim)         LSL: *plim = limit; returns ZF
;   xc_desenrollar(reg)       DosUnwindException(reg, destino, 0) with the
;                             registers it must keep saved here: returns 1
;                             if control arrived at destino (xc_delta = ESP
;                             there minus the ESP saved before the call) and
;                             0xFFFFFFFF if DosUnwindException returned
;                             (xc_retorno = its APIRET)
;   xc_fs0()                  the doubleword at fs:[0]
.386p
.model flat
extrn DosUnwindException:near

_DATA segment dword public use32 'DATA'
guardado dd 0
public _xc_delta
_xc_delta dd 0
public _xc_retorno
_xc_retorno dd 0
_DATA ends

DGROUP group _DATA

_TEXT segment dword public use32 'CODE'
    assume cs:_TEXT, ds:DGROUP

public xc_leer_ecx
xc_leer_ecx proc near
    mov ecx, [esp + 4]
    mov eax, [ecx]
    ret
xc_leer_ecx endp

public xc_escribir
xc_escribir proc near
    mov ecx, [esp + 4]
    mov byte ptr [ecx], 1
    ret
xc_escribir endp

public xc_cargar_es
xc_cargar_es proc near
    mov ecx, [esp + 4]
    push es
    mov es, cx
    pop es
    ret
xc_cargar_es endp

public xc_leer_es
xc_leer_es proc near
    mov ecx, [esp + 4]
    mov edx, [esp + 8]
    push es
    mov es, cx
    movzx eax, byte ptr es:[edx]
    pop es
    ret
xc_leer_es endp

public xc_escribir_es
xc_escribir_es proc near
    mov ecx, [esp + 4]
    mov edx, [esp + 8]
    push es
    mov es, cx
    mov byte ptr es:[edx], 1
    pop es
    ret
xc_escribir_es endp

public xc_lsl
xc_lsl proc near
    mov ecx, [esp + 4]
    xor eax, eax
    lsl eax, ecx
    mov edx, [esp + 8]
    mov [edx], eax
    setz al
    movzx eax, al
    ret
xc_lsl endp

public xc_fs0
xc_fs0 proc near
    mov eax, fs:[0]
    ret
xc_fs0 endp

public xc_desenrollar
xc_desenrollar proc near
    push ebx
    push esi
    push edi
    push ebp
    mov ecx, [esp + 20]
    mov guardado, esp
    push 0
    push offset destino
    push ecx
    call DosUnwindException
    add esp, 12
    mov _xc_retorno, eax
    mov eax, 0FFFFFFFFh
    jmp fin
destino:
    mov eax, esp
    sub eax, guardado
    mov _xc_delta, eax
    mov esp, guardado
    mov eax, 1
fin:
    pop ebp
    pop edi
    pop esi
    pop ebx
    ret
xc_desenrollar endp
_TEXT ends
end
