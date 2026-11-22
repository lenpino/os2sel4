; DosFlatToSel (DOSCALLS 425) and DosSelToFlat (426), local entries of the
; guest DOSCALLS.DLL (Spec H6b, R4; D-276). Convention observed in ArcaOS
; with the probe LDT (docs/fuentes.md, «DosFlatToSel y DosSelToFlat»): the
; argument and the result in EAX; neither uses nor removes anything from the
; stack; the other registers are kept; CF is clear on return. They are not
; _System APIs. The other flags (PF, OF) are not reproduced (D-276).
;
; dos_flat_to_sel: (address >> 13 | 7) << 16 | (address & 0xFFFF) below
; 512 MB, the tiled region (D-03), and 0 from there on. With the address as
; H:L (16 bits each) and H < 0x2000, address >> 13 is H << 3 | L >> 13, and
; L >> 13 has only three bits, which the | 7 covers: the result is
; (H << 3 | 7):L, computed in EAX alone.
;
; dos_sel_to_flat: (selector >> 3) * 64 KB + offset, without validating the
; selector: (sel >> 3):off, in EAX alone.
.386p
.model flat

REGION_TILED equ 20000000h    ; 512 MB (D-03)

_TEXT segment dword public use32 'CODE'
    assume cs:_TEXT

public dos_flat_to_sel
dos_flat_to_sel proc near
    cmp eax, REGION_TILED
    jae alto
    rol eax, 16               ; L:H
    shl ax, 3                 ; L:(H << 3)
    or ax, 7                  ; L:selector
    rol eax, 16               ; selector:L
    clc
    ret
alto:
    xor eax, eax              ; also clears CF
    ret
dos_flat_to_sel endp

public dos_sel_to_flat
dos_sel_to_flat proc near
    rol eax, 16               ; off:sel
    shr ax, 3                 ; off:(sel >> 3)
    rol eax, 16               ; (sel >> 3):off
    clc
    ret
dos_sel_to_flat endp

_TEXT ends
end
