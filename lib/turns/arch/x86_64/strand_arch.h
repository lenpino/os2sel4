/*
 * Change of stack on x86_64 (Spec SR, 3.2; D-143). ABI: System V Application
 * Binary Interface, AMD64 Architecture Processor Supplement, 3.2 (docs/fuentes.md).
 */

#pragma once

#include <stdint.h>

/*
 * Saves on the present stack the state that a function must preserve for its
 * caller (rbx, rbp, r12 to r15, the control bits of MXCSR and the control word of
 * the x87), leaves the stack pointer in *save and goes on with the one of to.
 * Everything else belongs to the caller, and the compiler already saved it.
 */
void strand_arch_switch(void **save, void *to);

/*
 * First stack pointer of a stack that ends at top, for strand_arch_switch. The
 * strand begins in entry, which does not return, with the control state of the
 * floating point that the present thread has now.
 */
void *strand_arch_prepare(void *top, void (*entry)(void));
