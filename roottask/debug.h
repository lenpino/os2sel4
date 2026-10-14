/*
 * Salida de depuración por seL4_DebugPutChar, sin libc.
 */

#pragma once

#include <sel4/sel4.h>

void put_str(const char *s);
void put_dec(seL4_Word n);
