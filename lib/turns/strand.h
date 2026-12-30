/*
 * Strands: the execution of a request on a stack of its own (Spec SR, 3.2 and
 * 3.4; D-358). One thread of the server runs all of them, one at a time: the
 * main stack starts or resumes a strand, and the strand gives the processor
 * back when it waits or ends. There is no preemption between strands.
 *
 * Portable C, without seL4: only strand_arch.h (arch/<arch>/) depends on the
 * processor. The thread is the same one, so its thread pointer and its IPC
 * buffer are shared by all the strands.
 *
 * The stack belongs to the caller, which must leave memory that is not mapped
 * below it: an overflow then faults and reaches no data. Two more checks find
 * what a fault does not: a pattern in the lowest words of the stack, checked
 * each time that the strand gives the processor back, and the highest use,
 * which strand_stack_used measures.
 *
 * With AddressSanitizer the changes of stack are announced to it.
 */

#pragma once

#include <stdint.h>

#define STRAND_STACK_ALIGN 16u      /* of the address and of the size of a stack */
#define STRAND_STACK_MIN 4096u
#define STRAND_GUARD_WORDS 8u       /* lowest words, never used: checked at each change */

enum strand_state {
    STRAND_IDLE = 0,    /* no function: strand_start is possible */
    STRAND_RUNNING,
    STRAND_WAITING,     /* inside strand_wait: strand_resume is possible */
};

struct strand {
    void *sp;                       /* saved stack pointer while it does not run */
    uint8_t *low;                   /* stack: [low, low + size) */
    uint64_t size;
    void (*fn)(void *arg);
    void *arg;
    enum strand_state state;
    void *fake;                     /* AddressSanitizer: its state of this stack */
};

/*
 * An error of the program that cannot go on (a wait on the main stack, a
 * broken guard, a strand in the wrong state). The user of the library defines
 * it; it does not return. It may be called on any stack.
 */
void strand_fatal(const char *reason) __attribute__((noreturn));

/* Prepares s over [low, low + size) and fills the stack with the pattern. */
void strand_init(struct strand *s, void *low, uint64_t size);

/* Main stack only: runs fn(arg) on s, which is idle. Returns when it waits or ends. */
void strand_start(struct strand *s, void (*fn)(void *arg), void *arg);

/* Main stack only: s goes on after its strand_wait. Returns when it waits or ends. */
void strand_resume(struct strand *s);

/* On a strand only: gives the processor back to the main stack until strand_resume. */
void strand_wait(void);

/* The strand that runs, or 0 on the main stack. */
struct strand *strand_current(void);

/* Highest use of the stack since strand_init, in bytes. */
uint64_t strand_stack_used(const struct strand *s);
