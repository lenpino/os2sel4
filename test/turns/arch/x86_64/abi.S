/*
 * int abi_check(void (*call)(void)): gives a known value to every register that
 * the ABI makes call preserve, calls it, and returns a mask of those that changed:
 * bit 0 rbx, 1 rbp, 2 r12, 3 r13, 4 r14, 5 r15, 6 stack pointer, 7 MXCSR, 8 x87,
 * 9 direction flag set. MXCSR and the x87 get rounding modes that are not the usual ones.
 */
    .section .text
    .global abi_check
    .type abi_check, @function
abi_check:
    pushq %rbp
    pushq %rbx
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    subq $40, %rsp                      /* 16-byte alignment at the call */
    stmxcsr 0(%rsp)                     /* those of the caller */
    fnstcw 4(%rsp)
    movl $0x3F80, 8(%rsp)               /* round down (bits 13 and 14: 01) */
    ldmxcsr 8(%rsp)
    movw $0x077F, 12(%rsp)              /* x87: round down, 64-bit precision */
    fldcw 12(%rsp)
    movq %rsp, 16(%rsp)
    movabsq $0x1111111111111111, %rbx
    movabsq $0x2222222222222222, %rbp
    movabsq $0x3333333333333333, %r12
    movabsq $0x4444444444444444, %r13
    movabsq $0x5555555555555555, %r14
    movabsq $0x6666666666666666, %r15
    call *%rdi
    xorl %eax, %eax
    pushfq
    popq %rcx
    btl $10, %ecx
    jnc 1f
    orl $0x200, %eax
    cld
1:
    .macro same reg, value, bit
    movabsq $\value, %rcx
    cmpq %rcx, \reg
    je 2f
    orl $\bit, %eax
2:
    .endm
    same %rbx, 0x1111111111111111, 0x01
    same %rbp, 0x2222222222222222, 0x02
    same %r12, 0x3333333333333333, 0x04
    same %r13, 0x4444444444444444, 0x08
    same %r14, 0x5555555555555555, 0x10
    same %r15, 0x6666666666666666, 0x20
    cmpq %rsp, 16(%rsp)
    je 3f
    orl $0x40, %eax
3:  stmxcsr 24(%rsp)
    movl 24(%rsp), %ecx
    andl $0xFFC0, %ecx                  /* only the control bits: the status ones are volatile */
    cmpl $0x3F80, %ecx
    je 4f
    orl $0x80, %eax
4:  fnstcw 28(%rsp)
    cmpw $0x077F, 28(%rsp)
    je 5f
    orl $0x100, %eax
5:  ldmxcsr 0(%rsp)
    fldcw 4(%rsp)
    addq $40, %rsp
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %rbx
    popq %rbp
    ret
    .size abi_check, . - abi_check

/* void abi_clobber(void): other values in all of them, as a function that preserves them may do inside. */
    .global abi_clobber
    .type abi_clobber, @function
abi_clobber:
    pushq %rbp
    pushq %rbx
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    subq $8, %rsp
    movq $-1, %rbx
    movq $-1, %rbp
    movq $-1, %r12
    movq $-1, %r13
    movq $-1, %r14
    movq $-1, %r15
    movq abi_inside(%rip), %rax
    call *%rax                          /* goes to the other stack with these values */
    addq $8, %rsp
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %rbx
    popq %rbp
    ret
    .size abi_clobber, . - abi_clobber

/* uint64_t abi_entry_sp(void): stack pointer that the caller had before the call. */
    .global abi_entry_sp
    .type abi_entry_sp, @function
abi_entry_sp:
    leaq 8(%rsp), %rax
    ret
    .size abi_entry_sp, . - abi_entry_sp

/* void abi_round(int up): rounding mode of the SSE arithmetic, up or down. */
    .global abi_round
    .type abi_round, @function
abi_round:
    movl $0x3F80, -4(%rsp)
    testl %edi, %edi
    jz 1f
    movl $0x5F80, -4(%rsp)
1:  ldmxcsr -4(%rsp)
    ret
    .size abi_round, . - abi_round

    .section .note.GNU-stack, "", @progbits
