/*
 * strand_arch_switch and the first instructions of a strand (strand_arch.h).
 *
 * Frame that strand_arch_switch leaves and strand_arch_prepare builds, from the
 * saved stack pointer: MXCSR (4 bytes) and the control word of the x87 (2 bytes and
 * 2 without use), r15, r14, r13, r12, rbx, rbp and the return address.
 */

    .section .text

    .global strand_arch_switch
    .type strand_arch_switch, @function
strand_arch_switch:                     /* rdi = save, rsi = to */
    .cfi_startproc
    pushq %rbp
    .cfi_adjust_cfa_offset 8
    pushq %rbx
    .cfi_adjust_cfa_offset 8
    pushq %r12
    .cfi_adjust_cfa_offset 8
    pushq %r13
    .cfi_adjust_cfa_offset 8
    pushq %r14
    .cfi_adjust_cfa_offset 8
    pushq %r15
    .cfi_adjust_cfa_offset 8
    subq $8, %rsp
    .cfi_adjust_cfa_offset 8
    stmxcsr (%rsp)
    fnstcw 4(%rsp)
    movq %rsp, (%rdi)
    /* The two stacks have the same frame here, so the CFI above also holds after it. */
    movq %rsi, %rsp
    ldmxcsr (%rsp)
    fldcw 4(%rsp)
    addq $8, %rsp
    .cfi_adjust_cfa_offset -8
    popq %r15
    .cfi_adjust_cfa_offset -8
    popq %r14
    .cfi_adjust_cfa_offset -8
    popq %r13
    .cfi_adjust_cfa_offset -8
    popq %r12
    .cfi_adjust_cfa_offset -8
    popq %rbx
    .cfi_adjust_cfa_offset -8
    popq %rbp
    .cfi_adjust_cfa_offset -8
    ret
    .cfi_endproc
    .size strand_arch_switch, . - strand_arch_switch

/*
 * A new strand arrives here from the ret above, with the entry in rbx and the
 * stack pointer aligned to 16 bytes, as the ABI asks before a call. The frame
 * pointer is 0 and there is no caller: a debugger ends the list of calls here.
 */
    .global strand_arch_first
    .type strand_arch_first, @function
strand_arch_first:
    .cfi_startproc
    .cfi_undefined rip
    call *%rbx
    ud2                                 /* entry does not return */
    .cfi_endproc
    .size strand_arch_first, . - strand_arch_first

    .section .note.GNU-stack, "", @progbits
