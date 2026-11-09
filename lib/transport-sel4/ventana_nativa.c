/*
 * Transfer window of a native process with a space and a window (Spec S11,
 * D-101): the strong definition of gen_client_window. A native program that
 * has a window created by whoever creates its space links this file; without
 * it, the weak definition of call.c gives NULL and the write above the
 * threshold returns INVALID_ARGUMENT.
 */

#include "gen_cspace.h"
#include "gen_transport.h"
#include "kal42_boot.h"

uint8_t *gen_client_window(void)
{
    return (uint8_t *)GEN_WINDOW_TASK(kal42_tid());
}
