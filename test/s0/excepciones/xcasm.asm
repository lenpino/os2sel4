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
; Spec H7b, R0:
;   xc_leer_df(dir)           std; mov eax, [ecx] with ecx = dir; cld: the
;                             fault of the case PILA happens with DF set
;   xc_pila_entrada           handler of the case PILA: saves in xc_ent the
;                             ESP at its entry (it points at the return
;                             address), EFLAGS and CS, DS, ES, SS, FS and GS,
;                             clears DF and jumps to xc_pila_c with the four
;                             arguments untouched
;   xc_ud2()                  the instruction UD2 (case ILEGAL)
;   xc_hlt()                  the instruction HLT at ring 3 (case PRIVILEGIADA)
; Spec H7b, R3:
;   xc_int3()                 EAX = 0, INT 3 (one byte, at xc_int3_dir) and two
;                             INC EAX of one byte: the result is 2 if the
;                             execution resumed right after the INT 3
;   xc_hilo_retorna(preg)     function of a thread: registers xc_hilo2_h with a
;                             record above the ESP that its own return leaves,
;                             stores the address of the record in [preg] and
;                             returns 50 to the system
;   xc_retornar(esp, h, cod)  returns cod from the entry of the EXE, whose ESP
;                             was esp, with the handler h registered in a
;                             record at esp + 4
.386p
.model flat
extrn DosUnwindException:near
extrn xc_pila_c:near
extrn DosSetExceptionHandler:near
extrn xc_hilo2_h:near

_DATA segment dword public use32 'DATA'
guardado dd 0
public _xc_delta
_xc_delta dd 0
public _xc_retorno
_xc_retorno dd 0
; xc_ent: ESP at the entry of the handler, EFLAGS, CS, DS, ES, SS, FS, GS.
public _xc_ent
_xc_ent dd 8 dup(0)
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

public xc_leer_df
xc_leer_df proc near
    mov ecx, [esp + 4]
    std
    mov eax, [ecx]
    cld
    ret
xc_leer_df endp

public xc_pila_entrada
xc_pila_entrada proc near
    mov _xc_ent, esp
    pushfd
    pop dword ptr _xc_ent + 4
    mov word ptr _xc_ent + 8, cs
    mov word ptr _xc_ent + 12, ds
    mov word ptr _xc_ent + 16, es
    mov word ptr _xc_ent + 20, ss
    mov word ptr _xc_ent + 24, fs
    mov word ptr _xc_ent + 28, gs
    cld
    jmp xc_pila_c
xc_pila_entrada endp

public xc_ud2
xc_ud2 proc near
    db 0Fh, 0Bh
    ret
xc_ud2 endp

public xc_hlt
xc_hlt proc near
    hlt
    ret
xc_hlt endp

public xc_int3
public xc_int3_dir
xc_int3 proc near
    xor eax, eax
xc_int3_dir:
    db 0CCh
    inc eax
    inc eax
    ret
xc_int3 endp

public xc_hilo_retorna
xc_hilo_retorna proc near
    mov eax, [esp]                  ; return address
    mov ecx, [esp + 4]              ; preg
    sub esp, 16
    mov [esp], eax
    mov [esp + 4], ecx
    mov dword ptr [esp + 8], 0      ; the record
    mov dword ptr [esp + 12], offset xc_hilo2_h
    lea eax, [esp + 8]
    mov [ecx], eax
    push eax
    call DosSetExceptionHandler
    add esp, 4
    mov eax, 50
    ret
xc_hilo_retorna endp

public xc_retornar
xc_retornar proc near
    mov edx, [esp + 4]
    mov ecx, [esp + 8]
    mov eax, [esp + 12]
    mov esp, edx
    mov dword ptr [esp + 4], 0      ; the record, over hmod and the 0
    mov [esp + 8], ecx
    push eax
    lea eax, [esp + 8]
    push eax
    call DosSetExceptionHandler
    add esp, 4
    pop eax
    ret
xc_retornar endp
_TEXT ends
end
