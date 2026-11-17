/*
 * Selectors of the GDT of every OS/2 thread (D-17, D-88): the flat code and
 * data selectors, with DPL 3. Defined once for the two components that need
 * them: the monitor, which writes the GDT (monitor/gdt.c), and the loader of
 * the personality (lib/os2exec), which writes the selector of a 16:32 fixup
 * (Spec H6b, R2; D-273). Header only.
 */

#pragma once

#define SEL_DATOS 0x53u
#define SEL_CODIGO 0x5Bu
