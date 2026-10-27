/*
 * Simulated seL4 interface for the host tests of the memory server (Spec
 * S10, R1): only the types, constants and invocations that servers/memory
 * uses outside objetos.c and arch/. The invocations are implemented by the
 * test (test_centinela.c), which records them.
 */

#pragma once

#include <stdint.h>

typedef uint64_t seL4_Word;
typedef seL4_Word seL4_CPtr;
typedef struct {
    seL4_Word words[1];
} seL4_CapRights_t;

typedef enum {
    seL4_NoError = 0,
    seL4_InvalidArgument,
    seL4_InvalidCapability,
    seL4_IllegalOperation,
    seL4_RangeError,
    seL4_AlignmentError,
    seL4_FailedLookup,
    seL4_TruncatedMessage,
    seL4_DeleteFirst,
    seL4_RevokeFirst,
    seL4_NotEnoughMemory,
} seL4_Error;

#define seL4_WordBits 64
#define seL4_CanRead ((seL4_CapRights_t){ { 0x4 } })
#define seL4_ReadWrite ((seL4_CapRights_t){ { 0x6 } })
#define seL4_AllRights ((seL4_CapRights_t){ { 0xF } })

seL4_Error seL4_CNode_Revoke(seL4_CPtr root, seL4_Word index, uint8_t depth);
seL4_Error seL4_CNode_Delete(seL4_CPtr root, seL4_Word index, uint8_t depth);
seL4_Error seL4_CNode_Copy(seL4_CPtr root, seL4_Word index, uint8_t depth, seL4_CPtr src_root, seL4_Word src_index,
                           uint8_t src_depth, seL4_CapRights_t rights);
