/*
 * Fake <sel4/sel4.h> for the host test of the PS/2 backend (test_i8042.c,
 * BUG-016): only the port read that servers/console/arch/x86_64/i8042.c
 * uses. The test gives each read its value.
 */

#pragma once

#include <stdint.h>

typedef unsigned long seL4_CPtr;

enum { seL4_NoError = 0 };

typedef struct {
    int error;
    uint8_t result;
} seL4_X86_IOPort_In8_t;

seL4_X86_IOPort_In8_t seL4_X86_IOPort_In8(seL4_CPtr cap, uint16_t port);
