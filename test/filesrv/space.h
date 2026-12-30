/*
 * Included before every file of these tests: the addresses that the root task maps for
 * the server, the windows of the threads and the stacks of the turns, are memory of the
 * test.
 */

#pragma once

#include "gen_cspace.h"

#ifndef __ASSEMBLER__
extern unsigned char *test_windows, *test_stacks;
#endif

#undef GEN_WINDOW_SERVER
#define GEN_WINDOW_SERVER(pid, k) (test_windows + ((uint64_t)(pid) * GEN_MAX_THREADS + (k)) * GEN_WINDOW_BYTES)
#undef GEN_REQUEST_STACKS
#define GEN_REQUEST_STACKS test_stacks
