/*
 * Strands. See strand.h.
 */

#include "strand.h"
#include "strand_arch.h"

#ifdef __SANITIZE_ADDRESS__
#include <sanitizer/common_interface_defs.h>
#define NO_ASAN __attribute__((no_sanitize_address))
#else
#define NO_ASAN
#endif

#define PATTERN 0x53A3A5C35AC3A335ull   /* not an address, nor a small number */

static struct strand *current;          /* 0 on the main stack */
static void *main_sp;

#ifdef __SANITIZE_ADDRESS__
static void *main_fake;
static const void *main_low;
static size_t main_size;
#endif

/* The words of the stack, read and written also where AddressSanitizer marked a frame. */
NO_ASAN static void fill(struct strand *s)
{
    volatile uint64_t *w = (volatile uint64_t *)(void *)s->low;
    uint64_t i;

    for (i = 0; i < s->size / sizeof *w; i++)
        w[i] = PATTERN;
}

NO_ASAN static uint64_t untouched(const struct strand *s, uint64_t max)
{
    const volatile uint64_t *w = (const volatile uint64_t *)(const void *)s->low;
    uint64_t i;

    for (i = 0; i < max && w[i] == PATTERN; i++)
        ;
    return i;
}

void strand_init(struct strand *s, void *low, uint64_t size)
{
    if (((uintptr_t)low | size) % STRAND_STACK_ALIGN != 0 || size < STRAND_STACK_MIN)
        strand_fatal("strand: stack without alignment or too small");
    s->sp = 0;
    s->low = low;
    s->size = size;
    s->fn = 0;
    s->arg = 0;
    s->state = STRAND_IDLE;
    s->fake = 0;
    fill(s);
}

/* The strand arrived at its stack: from the main one, always. */
static void arrived(struct strand *s)
{
#ifdef __SANITIZE_ADDRESS__
    __sanitizer_finish_switch_fiber(s->fake, &main_low, &main_size);
#else
    (void)s;
#endif
}

/* Back to the main stack; last: the strand does not come back to this frame. */
static void leave(struct strand *s, int last)
{
#ifdef __SANITIZE_ADDRESS__
    __sanitizer_start_switch_fiber(last ? 0 : &s->fake, main_low, main_size);
#else
    (void)last;
#endif
    strand_arch_switch(&s->sp, main_sp);
}

static void entry(void)
{
    struct strand *s = current;

    arrived(s);
    s->fn(s->arg);
    s->state = STRAND_IDLE;
    leave(s, 1);
    strand_fatal("strand: an ended strand went on");
}

/* From the main stack to s, and back. */
static void enter(struct strand *s)
{
    current = s;
    s->state = STRAND_RUNNING;
#ifdef __SANITIZE_ADDRESS__
    __sanitizer_start_switch_fiber(&main_fake, s->low, s->size);
#endif
    strand_arch_switch(&main_sp, s->sp);
#ifdef __SANITIZE_ADDRESS__
    __sanitizer_finish_switch_fiber(main_fake, 0, 0);
#endif
    current = 0;
    if (untouched(s, STRAND_GUARD_WORDS) != STRAND_GUARD_WORDS)
        strand_fatal("strand: stack overflow");
}

void strand_start(struct strand *s, void (*fn)(void *arg), void *arg)
{
    if (current != 0)
        strand_fatal("strand: start outside the main stack");
    if (s->state != STRAND_IDLE)
        strand_fatal("strand: start of a strand that is not idle");
    s->fn = fn;
    s->arg = arg;
    s->fake = 0;
    s->sp = strand_arch_prepare(s->low + s->size, entry);
    enter(s);
}

void strand_resume(struct strand *s)
{
    if (current != 0)
        strand_fatal("strand: resume outside the main stack");
    if (s->state != STRAND_WAITING)
        strand_fatal("strand: resume of a strand that does not wait");
    enter(s);
}

void strand_wait(void)
{
    struct strand *s = current;

    if (s == 0)
        strand_fatal("strand: wait on the main stack");
    s->state = STRAND_WAITING;
    leave(s, 0);
    arrived(s);
}

struct strand *strand_current(void)
{
    return current;
}

uint64_t strand_stack_used(const struct strand *s)
{
    return s->size - untouched(s, s->size / sizeof(uint64_t)) * sizeof(uint64_t);
}
