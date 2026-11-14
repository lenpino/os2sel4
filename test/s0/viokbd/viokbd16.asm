; 16:16 addresses of the VIOCALLS and KBDCALLS entries of VIOKBD (Spec H6,
; R1). The imports are declared in the USE16 segment: each dd is a 16:16
; pointer fixup that the loader fills (viokbd16.lnk binds every name to its
; ordinal; docs/fuentes.md, «Ordinales de 16 bits del subconjunto»). The
; order is the one of the V16_* indexes of viokbd.c.
.386p

extrn VIO16GETMODE:far
extrn VIO16GETCURPOS:far
extrn VIO16SETCURPOS:far
extrn VIO16WRTTTY:far
extrn VIO16WRTCHARSTR:far
extrn VIO16WRTCELLSTR:far
extrn VIO16READCELLSTR:far
extrn VIO16SCROLLUP:far
extrn VIO16GETANSI:far
extrn VIO16SETANSI:far
extrn KBD16CHARIN:far
extrn KBD16PEEK:far
extrn KBD16FLUSHBUFFER:far
extrn KBD16GETSTATUS:far

_TEXT16 segment word public use16 'CODE'
tabla16 label dword
    dd VIO16GETMODE
    dd VIO16GETCURPOS
    dd VIO16SETCURPOS
    dd VIO16WRTTTY
    dd VIO16WRTCHARSTR
    dd VIO16WRTCELLSTR
    dd VIO16READCELLSTR
    dd VIO16SCROLLUP
    dd VIO16GETANSI
    dd VIO16SETANSI
    dd KBD16CHARIN
    dd KBD16PEEK
    dd KBD16FLUSHBUFFER
    dd KBD16GETSTATUS
fin16 label dword
_TEXT16 ends

_TEXT segment dword public use32 'CODE'
    assume cs:_TEXT

; ULONG __syscall viokbd_dir16(ULONG i): the 16:16 address of entry i, or 0
; if i is out of the table.
public viokbd_dir16
viokbd_dir16 proc near
    mov ecx, [esp + 4]
    xor eax, eax
    cmp ecx, (offset fin16 - offset tabla16) / 4
    jae fuera
    ; Flat address first: a direct reference to a label of the USE16
    ; segment would be assembled with 16-bit addressing.
    mov eax, offset tabla16
    mov eax, [eax + ecx * 4]
fuera:
    ret
viokbd_dir16 endp
_TEXT ends
end
