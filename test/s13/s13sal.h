/*
 * Output of the programs and DLLs of the S13 image (Spec S13, R3): lines
 * «S0 <name>.<case> <field>=<value>», as the S0 probes, written with one
 * DosWrite each. Own module, so that the library of the S0 probes, whose
 * binaries are compared with their ArcaOS references, does not change.
 */

#ifndef S13SAL_H
#define S13SAL_H

#include "s0.h"

/* Name of the lines that follow (no header line). */
void __syscall s13_nombre(const char *nombre);
void __syscall s13_dec(const char *caso, const char *campo, ULONG v);   /* decimal */
void __syscall s13_hex(const char *caso, const char *campo, ULONG v);   /* 0x%08X */

#endif
