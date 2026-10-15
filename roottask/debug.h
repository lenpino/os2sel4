/*
 * Salida de depuración de la root task (lib/boot/rt.c, seL4_DebugPutChar).
 */

#pragma once

#include "os2sel4_boot.h"

#define put_str os2sel4_puts
#define put_dec os2sel4_put_dec
