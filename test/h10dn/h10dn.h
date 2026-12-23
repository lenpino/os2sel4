/*
 * Constants shared by the personality h10dnper and its native client h10dnc
 * (Spec H10, H10d, d2, part 1c; test/h10dn/README.md). The addresses and
 * flags are those of h9cn (test/h9cn/h9cn.h).
 */

#pragma once

#include "h9cn.h"

#define H10DN_HANDLE_CONSOLE H9CN_HANDLE_CONSOLA   /* installed by h10dnper */
#define H10DN_STEPS 5u                             /* break keys the personality attends */
#define H10DN_WRITER_TID 2u                        /* the thread that writes the pipe in step 5 */
#define H10DN_PIPE_SIZE 4096u
