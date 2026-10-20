/*
 * x86_64 part of sel4arch.h (Spec SP, R2): size of the register context.
 * seL4_UserContext of x86_64 has 20 words (18 general registers, fs_base and
 * gs_base); sel4arch.c checks it.
 */

#pragma once

#define SEL4ARCH_CONTEXT_WORDS 20
