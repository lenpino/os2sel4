/*
 * Entry of the threads with tid > 1 on x86_64 (Spec S3; Spec SP, R4; D-181):
 * the root task sets RIP to this symbol, RDI = tid and RSP to the top of the
 * thread stack (sel4arch_thread_regs). It clears the frame pointer, aligns
 * the stack to 16 bytes and calls os2sel4_thread_start (boot.c), which does
 * not return. Every ELF that links lib/boot contains it: lib/CMakeLists.txt
 * requires the symbol at link time.
 */

    .section .text
    .global os2sel4_thread_entry
os2sel4_thread_entry:
    xorq %rbp, %rbp
    andq $-16, %rsp
    call os2sel4_thread_start
1:  jmp 1b
