; The x87 work of H10DE.EXE, case f1 (Spec H10, H10d, d2, part 2 f; rule 9).
;
;   fpu_sum(n, out)  _System: out = the sum of sqrt(i) for i = n down to 1,
;                    kept on the x87 stack for the whole loop, so that a
;                    handler that changed the x87 state without restoring it
;                    would change the result. fpu_sum_end marks its end, for
;                    the handler, which counts the signals that land inside.
;   fpu_dirty()      _System: what the handler does with the x87: FNINIT and
;                    three values left on the stack.
.386p
.387
.model flat

_TEXT segment dword public use32 'CODE'
    assume cs:_TEXT

public fpu_sum
public fpu_sum_end
public fpu_dirty

fpu_sum proc near
    push ebp
    mov ebp, esp
    mov ecx, [ebp + 8]
    fldz
siguiente:
    push ecx
    fild dword ptr [esp]
    fsqrt
    faddp st(1), st
    pop ecx
    dec ecx
    jnz siguiente
    mov eax, [ebp + 12]
    fstp qword ptr [eax]
    pop ebp
    ret
fpu_sum_end:
fpu_sum endp

fpu_dirty proc near
    fninit
    fld1
    fldpi
    fldz
    ret
fpu_dirty endp

_TEXT ends
end
