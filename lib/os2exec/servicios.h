/*
 * Core services of lib/os2exec over seL4 (Spec S6b, R7; D-154): the
 * generated clients of task, vmctl and objects, the load window of the
 * personality (D-82) and the bootfs (D-53). Shared by the OS/2 server and
 * s4test; not part of the host tests, which use fake services.
 */

#pragma once

#include "os2exec.h"

extern const struct os2exec_ops os2exec_ops_sel4;
