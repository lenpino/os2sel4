/*
 * Guest support of x86_64 (Spec SP, R6): the EPT exists only with VT-x
 * (configuration B). Kept apart from arch.c so that test processes can link
 * it alone.
 */

#include "arch.h"

int arch_guest_supported(void)
{
#ifdef CONFIG_VTX
    return 1;
#else
    return 0;
#endif
}
