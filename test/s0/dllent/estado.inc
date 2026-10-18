; State saved by the entry routines of the DLLENT DLLs (Spec S0, group A;
; D-150): EAX to EDI, EBP, ESP, EFLAGS, the six segment registers and
; [ESP+0..8], 18 doublewords in the layout that dllent.c reads.
;   GUARDAR est   saves the state in est (no register changes before)
; After GUARDAR, [ESP+8] tells initialization (0) from termination (1).

GUARDAR macro est
    mov est[0], eax
    mov est[4], ebx
    mov est[8], ecx
    mov est[12], edx
    mov est[16], esi
    mov est[20], edi
    mov est[24], ebp
    mov est[28], esp
    pushfd
    pop est[32]
    mov word ptr est[36], cs
    mov word ptr est[40], ds
    mov word ptr est[44], es
    mov word ptr est[48], ss
    mov word ptr est[52], fs
    mov word ptr est[56], gs
    mov eax, [esp]
    mov est[60], eax
    mov eax, [esp + 4]
    mov est[64], eax
    mov eax, [esp + 8]
    mov est[68], eax
endm
