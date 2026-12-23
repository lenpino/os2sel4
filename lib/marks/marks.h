/*
 * Interruption marks of a neutral server (Spec H10, H10d, section 3; D-348,
 * 4 and its precision of 23 December 2026). Standalone C, without seL4 and
 * without OS/2 headers: shared by the cores of console (lib/consola/reads.c),
 * pipes (lib/pipes/pipes.c) and time (servers/time/plazos.c), and tested in
 * the host (test/marks/, test/h10d/).
 *
 * One mark per thread slot of a process: (PID index of the badge, thread
 * slot). The server knows no signal: a mark only says that the operation of
 * that thread must not wait.
 *
 *  - raise (interrupt.raise) sets the mark; the core then takes the pending
 *    call of the thread, if any, out of its queue and answers INTERRUPTED.
 *  - A request decides with marks_decide: one that can finish gives its
 *    result; one that would wait and finds the mark answers INTERRUPTED at
 *    once; otherwise it waits.
 *  - The mark dies with clear (interrupt.clear, inside signal_take), with
 *    the end of the thread (xfer.drain, or time.drop in time) and with the
 *    end of the process (proclife.exit).
 *
 * The badge carries the PID index without its generation, so a reused PID
 * or slot inherits no mark only because the personality clears it before
 * the reuse (guarantee 3 of section 3).
 */

#pragma once

#include <stdint.h>

/* What a request does (marks_decide). */
enum marks_decision {
    MARKS_ANSWER = 0,        /* it can finish: it gives its result */
    MARKS_WAIT = 1,          /* it would wait and there is no mark: it waits */
    MARKS_INTERRUPTED = 2,   /* it would wait and finds the mark: INTERRUPTED at once */
};

struct marks {
    uint8_t *m;              /* max_pids × max_tids bytes, 1 = marked */
    uint32_t max_pids, max_tids;
};

/* mem holds max_pids × max_tids bytes; every mark starts clear. */
void marks_init(struct marks *k, uint8_t *mem, uint32_t max_pids, uint32_t max_tids);

/* A pid or tid outside the table is ignored (the server validates before). */
void marks_set(struct marks *k, uint32_t pid, uint32_t tid);
void marks_clear(struct marks *k, uint32_t pid, uint32_t tid);
void marks_clear_process(struct marks *k, uint32_t pid);
int marks_test(const struct marks *k, uint32_t pid, uint32_t tid);

/* The decision of a request of thread tid of pid: can_finish is 1 when it
 * has its result at once. */
enum marks_decision marks_decide(const struct marks *k, uint32_t pid, uint32_t tid, int can_finish);

/* For the tests and the counters: how many marks are set. */
uint32_t marks_count(const struct marks *k);
