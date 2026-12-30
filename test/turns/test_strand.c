/*
 * Host tests of lib/turns/strand.c and of the change of stack (Spec SR, R1;
 * D-358): what the ABI makes a call preserve, alignment, floating point,
 * overflow, measured use and the sanitizers.
 */

#include "common.h"

int prueba_fallas;
int prueba_checks;

int abi_check(void (*call)(void));
void abi_clobber(void);
uint64_t abi_entry_sp(void);
void abi_round(int up);        /* SSE arithmetic of this stack: up or down */
void (*abi_inside)(void);

static uint8_t *stacks;
static struct strand a, b;

static void new_strands(void)
{
    if (stacks == 0)
        stacks = stacks_new(2, STACK_SIZE, STACK_STRIDE);
    strand_init(&a, stacks + STACK_STRIDE - STACK_SIZE, STACK_SIZE);
    strand_init(&b, stacks + 2 * STACK_STRIDE - STACK_SIZE, STACK_SIZE);
}

/* --- The ABI ----------------------------------------------------------------------- */

static int on_strand = -1, on_main = -1;

static void check_wait(void *arg)
{
    (void)arg;
    on_strand = abi_check(strand_wait);
}

static void clobber_wait(void *arg)
{
    (void)arg;
    abi_inside = strand_wait;
    abi_clobber();
}

static void start_b(void)
{
    strand_start(&b, clobber_wait, 0);
}

static void resume_b(void)
{
    strand_resume(&b);
}

static void resume_a(void)
{
    strand_resume(&a);
}

/* Every register that a call preserves, on the two sides of start, wait and resume. */
static void preserved(void)
{
    new_strands();
    strand_start(&a, check_wait, 0);
    CHECK_EQ(a.state, STRAND_WAITING);
    on_main = abi_check(start_b);          /* start: the strand leaves other values */
    CHECK_EQ(on_main, 0);
    abi_inside = resume_a;                 /* a goes on while main has other values */
    abi_clobber();
    CHECK_EQ(on_strand, 0);
    CHECK_EQ(a.state, STRAND_IDLE);
    on_main = abi_check(resume_b);         /* resume, and the end of a strand */
    CHECK_EQ(on_main, 0);
    CHECK_EQ(b.state, STRAND_IDLE);
}

struct seen {
    uint64_t sp, lo, hi;
    uint32_t mxcsr;
    char text[64];
};

static void look(void *arg)
{
    struct seen *s = arg;
    __attribute__((aligned(16))) volatile uint8_t v[16];

    s->sp = abi_entry_sp();
    v[0] = 1;
    s->lo = (uintptr_t)&v[0];
    /* Variadic with floating point: the compiler saves xmm registers with aligned moves. */
    snprintf(s->text, sizeof s->text, "%.2f %.2f %.2f", 1.5, 2.25, -3.0);
}

static void alignment(void)
{
    struct seen s = { 0 };

    new_strands();
    strand_start(&a, look, &s);
    CHECK_EQ(s.sp % 16, 0);
    CHECK_EQ(s.lo % 16, 0);
    CHECK_EQ(s.sp > (uintptr_t)a.low && s.sp <= (uintptr_t)a.low + a.size, 1);
    CHECK_EQ(strcmp(s.text, "1.50 2.25 -3.00"), 0);
}

static volatile double third_a[2], third_b[2];
static volatile double one = 1.0, three = 3.0;

/* A strand keeps its rounding mode, and does not leave it to the others. */
static void rounds(void *arg)
{
    volatile double *r = arg;

    abi_round(arg == third_a);
    r[0] = one / three;
    strand_wait();
    r[1] = one / three;
}

static void floating_point(void)
{
    double usual = one / three;

    new_strands();
    strand_start(&a, rounds, (void *)third_a);
    CHECK_EQ(one / three == usual, 1);
    strand_start(&b, rounds, (void *)third_b);
    CHECK_EQ(one / three == usual, 1);
    strand_resume(&a);
    strand_resume(&b);
    CHECK_EQ(one / three == usual, 1);
    CHECK_EQ(third_a[0] > third_b[0], 1);
    CHECK_EQ(third_a[1] == third_a[0] && third_b[1] == third_b[0], 1);
}

/* --- Order, reuse and states -------------------------------------------------------- */

static char trace[64];
static uint32_t n_trace;

static void mark(char c)
{
    if (n_trace < sizeof trace - 1)
        trace[n_trace++] = c;
}

static void two_waits(void *arg)
{
    const char *c = arg;

    mark(c[0]);
    strand_wait();
    mark(c[1]);
    strand_wait();
    mark(c[2]);
}

static void interleaved(void)
{
    new_strands();
    n_trace = 0;
    memset(trace, 0, sizeof trace);
    strand_start(&a, two_waits, "abc");
    strand_start(&b, two_waits, "xyz");
    CHECK_EQ(strand_current() == 0, 1);
    strand_resume(&b);
    strand_resume(&b);
    strand_resume(&a);
    strand_resume(&a);
    CHECK_EQ(strcmp(trace, "axyzbc"), 0);
    CHECK_EQ(a.state, STRAND_IDLE);
    CHECK_EQ(b.state, STRAND_IDLE);
}

static void small(void *arg)
{
    volatile uint32_t v[64];
    uint32_t i;

    for (i = 0; i < 64; i++)
        v[i] = i;
    strand_wait();
    for (i = 0; i < 64; i++)
        *(uint64_t *)arg += v[i];
}

/* The end of a strand gives all of its stack back, also the one of AddressSanitizer. */
static void reused(void)
{
    uint64_t sum = 0, first = 0;
    uint32_t i;

    new_strands();
    for (i = 0; i < 20000; i++) {
        strand_start(&a, small, &sum);
        strand_resume(&a);
        if (i == 0)
            first = strand_stack_used(&a);
    }
    CHECK_EQ(sum, 20000ull * 2016);
    CHECK_EQ(strand_stack_used(&a), first);
}

static void nothing(void *arg)
{
    (void)arg;
}

static void waits(void *arg)
{
    (void)arg;
    strand_wait();
}

static void starts_other(void *arg)
{
    (void)arg;
    strand_start(&b, nothing, 0);
}

static void die_wait(void) { strand_wait(); }
static void die_idle(void) { strand_resume(&a); }
static void die_start(void) { strand_start(&a, waits, 0); strand_start(&a, waits, 0); }
static void die_nested(void) { strand_start(&a, starts_other, 0); }
static void die_small(void) { strand_init(&a, stacks + STACK_STRIDE - STACK_SIZE, 64); }
static void die_align(void) { strand_init(&a, stacks + STACK_STRIDE - STACK_SIZE + 8, 8192); }

static void wrong_states(void)
{
    new_strands();
    CHECK_DIES(die_wait, "wait on the main stack");
    CHECK_DIES(die_idle, "does not wait");
    CHECK_DIES(die_start, "not idle");
    CHECK_DIES(die_nested, "outside the main stack");
    CHECK_DIES(die_small, "too small");
    CHECK_DIES(die_align, "without alignment");
}

/* --- Overflow and measured use -------------------------------------------------------- */

static uint32_t deep(uint32_t n)
{
    volatile uint8_t frame[512];

    frame[0] = (uint8_t)n;
    return n == 0 ? frame[0] : deep(n - 1) + frame[0];
}

static void recursion(void *arg)
{
    deep(*(uint32_t *)arg);
}

static void overflow(void)
{
    uint32_t n = 100000;

    guard_low = a.low - (STACK_STRIDE - STACK_SIZE);
    guard_high = a.low;
    strand_start(&a, recursion, &n);
}

/* The lowest word, written without a fault: found when the strand comes back. */
static void lowest(void *arg)
{
    *(volatile uint64_t *)arg = 0;
    strand_wait();
}

static void touch_guard(void) { strand_start(&a, lowest, a.low + 8 * (STRAND_GUARD_WORDS - 1)); }

static void overflows(void)
{
    uint32_t n = 20;
    uint64_t little, more;

    new_strands();
    CHECK_EQ(strand_stack_used(&a), 0);
    CHECK_EQ(child(overflow, 1), EXIT_GUARD);
    CHECK_DIES(touch_guard, "overflow");
    strand_start(&a, recursion, &n);
    little = strand_stack_used(&a);
    n = 60;
    strand_start(&a, recursion, &n);
    more = strand_stack_used(&a);
    CHECK_EQ(little >= 20 * 512 && more >= 60 * 512 && more > little, 1);
    CHECK_EQ(more < STACK_SIZE, 1);
    CHECK_EQ(strand_stack_used(&b), 0);
}

/* --- The sanitizers see the strands ---------------------------------------------------- */

#ifdef __SANITIZE_ADDRESS__
static volatile uint32_t past = 40;

__attribute__((noipa)) static void fills(volatile uint8_t *v)
{
    v[0] = 0;
}

static void writes_past(void *arg)
{
    volatile uint8_t v[40];

    (void)arg;
    fills(v);
    strand_wait();
    v[past] = 1;
}

static void asan_child(void)
{
    strand_start(&a, writes_past, 0);
    strand_resume(&a);
}

/* An error of a strand after a wait is found, and not only on the main stack. */
static void sanitizer(void)
{
    int code;

    new_strands();
    code = child(asan_child, 0);
    CHECK_EQ(code != 0 && code != EXIT_FATAL, 1);
}
#endif

static volatile uint32_t *lent;

static void lends(void *arg)
{
    volatile uint32_t v = 7;

    (void)arg;
    lent = &v;
    strand_wait();
    *(uint32_t *)arg = v;
}

/* While a strand waits, the main stack may write in its data: it is how a result arrives. */
static void shared_data(void)
{
    uint32_t out = 0;

    new_strands();
    strand_start(&a, lends, &out);
    CHECK_EQ(*lent, 7);
    *lent = 9;
    strand_resume(&a);
    CHECK_EQ(out, 9);
}

int main(void)
{
    PRUEBA(preserved);
    PRUEBA(alignment);
    PRUEBA(floating_point);
    PRUEBA(interleaved);
    PRUEBA(reused);
    PRUEBA(wrong_states);
    PRUEBA(overflows);
#ifdef __SANITIZE_ADDRESS__
    PRUEBA(sanitizer);
#endif
    PRUEBA(shared_data);
    return PRUEBA_FIN();
}
