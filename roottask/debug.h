/*
 * Debug output of the root task (lib/boot/rt.c, seL4_DebugPutChar).
 */

#pragma once

#include "kal42_boot.h"

#define put_str kal42_puts
#define put_dec kal42_put_dec
