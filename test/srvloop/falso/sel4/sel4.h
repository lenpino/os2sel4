/*
 * Minimal stand-in of <sel4/sel4.h> for the host tests of lib/srvloop/defer.c
 * (Spec ST, R3): only the types and calls defer.c and transport_sel4.h use.
 * test_defer.c implements the calls.
 */

#pragma once

#include <stdint.h>

typedef uint64_t seL4_Word;
typedef seL4_Word seL4_CPtr;
typedef enum { seL4_NoError = 0, seL4_FailedLookup = 6 } seL4_Error;
typedef struct {
    seL4_Word words[1];
} seL4_MessageInfo_t;

#define seL4_WordBits 64
#define seL4_MsgMaxLength 120

seL4_Error seL4_CNode_SaveCaller(seL4_CPtr root, seL4_Word index, uint8_t depth);
seL4_Error seL4_CNode_Delete(seL4_CPtr root, seL4_Word index, uint8_t depth);
