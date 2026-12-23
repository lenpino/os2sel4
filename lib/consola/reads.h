/*
 * Reads of the console input (Spec H10, H10c; D-347, 1, 2, 4, 6 and 7):
 * arbitration, ownership of the line and delivery. Standalone C, without
 * seL4 and without OS/2 headers: tested in the host (test/consola/). The
 * caller provides the storage and the functions that take a key, defer,
 * answer and drop a reply (struct reads_fn); the core never touches a
 * transport. The line itself is edited by the engine of line.h.
 *
 * Kinds of read. A line read (io.read of the console) edits and consumes
 * lines; a key read (text.key_read with a wait, KbdCharIn) takes one key
 * event. Both wait in the same queue.
 *
 * Arbitration (D-347, 6, provisional). The reads are served in order of
 * arrival. The first of the queue owns the input: a line read keeps it until
 * its line is finished and delivered, or until it is cancelled; a key read
 * until it gets a key. A read that cannot wait (a key read without a wait)
 * gets a key only when the queue is empty. Output is not part of this core,
 * so it is served meanwhile. Keys that come with no read waiting stay in the
 * queue of the session (type-ahead).
 *
 * Ownership (D-347, 7, provisional). A finished line becomes the rest of the
 * session, after the delivery rule of its API. A partly consumed rest stays
 * in the session even if the reading thread or process ends. A line still
 * being edited is dropped when its read is cancelled (reads_drain at the end
 * of a thread, reads_exit at the end of a process); its echo stays on the
 * screen.
 *
 * Delivery of io.read (D-347, 1; provisional rules of H10c), apart from the
 * engine and from the limit: reads_deliver_io_read.
 *  - A line read takes at most its length from the rest; the rest that does
 *    not fit stays for the next read, which returns at once. A read never
 *    waits for a second line to fill the length asked for (D-347, 5).
 *  - A read of 0 bytes waits until a line is finished and leaves it in the
 *    rest; with a rest already there it returns at once (observed, d8).
 *  - A rest of 0 bytes (a line of Ctrl+Z) is consumed by the first read with
 *    a length above 0, which returns 0 bytes; the next read waits for a new
 *    line (the console does not stay at end of file).
 *
 * Every deferred read is answered (fn.answer_line, fn.answer_key,
 * fn.answer_interrupted) or dropped (fn.drop) exactly once, and leaves the
 * queue at that moment. After reads_drain or reads_exit the core never
 * writes into the window of a dropped read again (D-223).
 *
 * Interruption (Spec H10, H10d, section 3; D-348, 4 and 6), with the marks
 * of lib/marks/:
 *  - reads_raise sets the mark of the thread and answers its read in the
 *    queue, if any, with INTERRUPTED. The line that read was editing is
 *    dropped (D-347, 7); the keys still in the queue of the session are
 *    kept, in order [PROV]; the line of a read of another thread goes on.
 *  - A request that can finish at once gives its result: a line read with a
 *    rest, a key read with a key and an empty queue of reads. One that would
 *    wait and finds the mark answers INTERRUPTED at once. [PROV] A marked
 *    line read with no rest does not start editing: it takes no key from the
 *    queue of the session, even if those keys hold a whole line.
 *  - The mark dies with reads_clear, reads_drain and reads_exit.
 */

#pragma once

#include <stdint.h>

#include "line.h"
#include "marks.h"
#include "os_tipos.h"
#include "textses.h"

/* The rest: a line of LINE_CAP bytes and its CR LF. */
#define READS_REST_CAP (LINE_CAP + 2u)

enum reads_kind {
    READS_LINE = 1,
    READS_KEY = 2,
};

struct reads_op {
    uint32_t kind;
    uint32_t pid, tid;   /* PID index and thread slot of the caller */
    uint64_t token;      /* token of the deferred reply */
    uint32_t len;        /* line read: bytes asked for */
    uint32_t limit;      /* line read: the length limit of its API */
    uint8_t *window;     /* line read: window of the caller, or 0 if the bytes go in the message */
};

struct reads_fn {
    void *ctx;
    /* Takes the next key of the queue of the session; 0 if there is none. */
    int (*key)(void *ctx, struct textses_tecla *t);
    /* Saves the caller of the request in progress; 0 if the bank is full. */
    uint64_t (*defer)(void *ctx);
    /* Answers a deferred line read with n bytes; data is 0 when they are
     * already in the window of the caller, or the bytes of the message. */
    void (*answer_line)(void *ctx, uint64_t token, const uint8_t *data, uint32_t n);
    /* Answers a deferred key read with its key. */
    void (*answer_key)(void *ctx, uint64_t token, const struct textses_tecla *t);
    /* Frees the token without answering (D-200). */
    void (*drop)(void *ctx, uint64_t token);
    /* Answers a deferred read of kind READS_LINE or READS_KEY with
     * INTERRUPTED (Spec H10, H10d). */
    void (*answer_interrupted)(void *ctx, uint64_t token, uint32_t kind);
    /* Echo and column of the engine. */
    struct line_fn line;
};

struct reads {
    struct reads_op *ops;   /* ring of max_ops records, in order of arrival */
    uint32_t max_ops;
    uint32_t first, n;
    struct line line;       /* the line of the first read, while editing */
    int editing;
    uint8_t rest[READS_REST_CAP];
    uint32_t rest_first, rest_n;
    int has_rest;           /* a finished line is in the rest, maybe of 0 bytes */
    int busy;               /* reads_advance is running (echo may call it again) */
    struct reads_fn fn;
    struct marks *marks;    /* interruption marks of the server (Spec H10, H10d) */
};

void reads_init(struct reads *r, struct reads_op *ops, uint32_t max_ops, const struct reads_fn *fn,
                struct marks *marks);

/*
 * Delivery rule of io.read for a finished line of n bytes (without CR): the
 * bytes and CR LF; [PROV] with a Ctrl+Z (0x1A), only the bytes before the
 * first one, without CR LF. Writes the result into rest (READS_REST_CAP
 * bytes) and returns its length.
 */
uint32_t reads_deliver_io_read(const uint8_t *b, uint32_t n, uint8_t *rest);

/*
 * io.read of a chunk of at most len bytes into buf (the window if window,
 * else the message) by thread tid of process pid; limit is the length limit
 * of the API (at most LINE_CAP). continuation: the chunk is not the first of
 * the call, so it never waits (D-296, 2): it takes what the rest has, or 0.
 * OS_OK with *n bytes in buf, or *deferred = 1 (the reply comes from
 * fn.answer_line). OS_INTERRUPTED: it would wait and the thread is marked.
 * OS_IO_ERROR: no free record or token (cannot happen with the bank sized
 * for every thread).
 */
enum os_status reads_line(struct reads *r, uint32_t pid, uint32_t tid, uint8_t *buf, uint32_t len, int window,
                          int continuation, uint32_t limit, uint32_t *n, int *deferred);

/*
 * A key read: with wait = 0, *got = 1 and the key in *t if the queue of
 * reads is empty and the session has a key, else *got = 0. With wait = 1,
 * the same when it can be served at once; otherwise *deferred = 1 (the reply
 * comes from fn.answer_key). OS_INTERRUPTED and OS_IO_ERROR as reads_line.
 */
enum os_status reads_key(struct reads *r, uint32_t pid, uint32_t tid, int wait, struct textses_tecla *t, int *got,
                         int *deferred);

/* Serves the queue with the keys of the session: after a key arrives, and
 * after any request that may have drained keys. Reentrant calls (from the
 * echo) return at once; the running call goes on. */
void reads_advance(struct reads *r);

/* xfer.drain (D-223, 2): drops without answering the reads of (pid, tid)
 * and clears its mark. */
void reads_drain(struct reads *r, uint32_t pid, uint32_t tid);

/* proclife.exit: drops without answering the reads of the process pid and
 * clears its marks. */
void reads_exit(struct reads *r, uint32_t pid);

/* interrupt.raise: marks (pid, tid) and answers its read in the queue, if
 * any, with INTERRUPTED. */
void reads_raise(struct reads *r, uint32_t pid, uint32_t tid);

/* interrupt.clear: clears the mark of (pid, tid). */
void reads_clear(struct reads *r, uint32_t pid, uint32_t tid);

/* For the tests: reads waiting, whether a line is being edited, and the
 * bytes of the rest (-1 without a rest). */
void reads_counts(const struct reads *r, uint32_t *waiting, int *editing, int32_t *rest);
