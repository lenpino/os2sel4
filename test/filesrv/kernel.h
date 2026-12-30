/*
 * What surrounds the files server in the host tests (Spec SR, R2): the IPC of seL4
 * and the threads that call. A thread has one request at a time. Its request is encoded
 * and its answer decoded by the generated clients, so nothing here knows a layout.
 */

#pragma once

#include <stdint.h>

#include "gen_transport.h"
#include "os_tipos.h"

/* The threads that call. */
enum who { P1A, P1B, P2A, N3A, OBJECTS, PROC, OS2, WHO };

enum op_kind {
    OP_NONE, OP_OPEN, OP_ADD, OP_DROP, OP_DROP_ALL, OP_EXIT, OP_DRAIN,
    OP_WRITE, OP_READ, OP_SEEK, OP_FLUSH, OP_QUERY, OP_IO_STAT, OP_IO_SET,
    OP_HOLD, OP_RELEASE, OP_READ_HOLD, OP_LIST_HOLD, OP_EXISTS, OP_LIST, OP_REMOVE, OP_RENAME, OP_MKDIR, OP_RMDIR,
    OP_STAT, OP_SET, OP_KINDS
};

struct op {
    enum op_kind kind;
    enum who who;
    os_procid_t proc;        /* for objref, files.hold, xfer and proclife */
    os_handle_t h;
    const char *path, *to;
    uint32_t mode, disp, size, seed;
    int64_t off;
    uint32_t hold;           /* also the slot of a drain */
    uint64_t obj;
};

struct answer {
    int done;
    enum os_status st;
    uint32_t hold;
    uint64_t obj;
    char text[400];          /* status and outputs, without the numbers that nobody can compare */
};

extern struct answer answers[WHO];
extern int kernel_slept;     /* the server waited with nothing to receive */
extern uint64_t kernel_told;          /* bits of the notices that the server delivered */
extern unsigned kernel_received;
extern unsigned kernel_serial[WHO];    /* requests of each thread, from 1 */

void kernel_init(void);
/* who sends the request; it is in the endpoint. */
void kernel_call(const struct op *o);
int kernel_busy(enum who w);
/* The thread was stopped: its message, or its place as a caller, is gone. */
void kernel_stop(enum who w);
/* A notification to the server. */
void kernel_signal(uint64_t bits);
int kernel_waiting(void);    /* messages and notices in the endpoint */
/* The name of the request, for the messages of a failure. */
const char *op_text(const struct op *o);
