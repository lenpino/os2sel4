/*
 * Probe of R1 of Spec SR: lib/turns on seL4, with the stacks that the root task
 * maps. It is not part of the product. How to run it: README.md of this directory.
 *
 * 64 requests, one in each turn of 16 KB. Each one keeps integers and doubles of its
 * own over 40 waits, and makes a call to console by IPC between them; the main stack
 * also calls. With PROBE_OVERFLOW, the request of the turn 5 then recurses without
 * end: the root task must report a write below the stack of the turn 5.
 */

#include "gen_cspace.h"
#include "gen_objref_client.h"
#include <sel4/sel4.h>

#include "kal42_boot.h"
#include "turns.h"

#define N GEN_REQUEST_STACKS_OBJECTS
#define ROUNDS 40u

static struct turns t;
static struct turns_turn turn_of[N];
static struct turns_link places[N], steps[N];
static uint32_t pending[1], ended, bad;
static uint64_t ids[N];

void strand_fatal(const char *reason)
{
    kal42_puts("PROBE fatal: ");
    kal42_puts(reason);
    kal42_puts("\n");
    for (;;)
        seL4_Yield();
}

static enum os_status ipc(uint32_t h)
{
    return gen_objref_drop(GEN_SERVER_CONSOLE, (os_procid_t){1}, (os_handle_t){h});   /* no such reference: only the round trip */
}

#ifdef PROBE_OVERFLOW
static uint32_t endless(uint32_t n)
{
    volatile uint32_t v[16];

    if (n == 0xFFFFFFFFu)
        return 0;
    v[n % 16] = n;
    return endless(n + 1) + v[(n + 1) % 16];
}
#endif

static void begin(void *ctx, uint32_t turn, uint32_t place) { (void)ctx; (void)turn; (void)place; }
static void done(void *ctx, uint32_t owner) { (void)ctx; (void)owner; }
static void step(void *ctx, uint32_t turn, uint32_t owner) { (void)ctx; (void)turn; (void)owner; }
static void end(void *ctx, uint32_t turn, uint32_t place) { (void)ctx; (void)turn; (void)place; ended++; }

static void run(void *ctx, uint32_t turn, uint32_t place)
{
    uint64_t a = turn + 1, b = 3 * turn;
    double x = turn + 0.5;
    enum os_status first = ipc(place);
    uint32_t i;

    (void)ctx;
    for (i = 0; i < ROUNDS; i++) {
        uint64_t id = turns_expect(&t);

        ids[turn] = id;
        a = a * 6364136223846793005ull + i;
        x = x * 2.0 - turn;
        if (ipc(place) != first)
            bad++;
        turns_wait(&t, id);
        b += i;
    }
    for (i = 0; i < ROUNDS; i++) {               /* undo it: the locals must be those of this turn */
        x = (x + turn) / 2.0;
        b -= ROUNDS - 1 - i;
    }
    if (b != 3 * turn || x != turn + 0.5)
        bad++;
    for (i = 0, b = turn + 1; i < ROUNDS; i++)
        b = b * 6364136223846793005ull + i;
    if (a != b)
        bad++;
#ifdef PROBE_OVERFLOW
    if (turn == 5)
        bad += endless(0);
#endif
}

static const struct turns_ops ops = { begin, run, end, step, done };

void probe(void)
{
    const struct turns_config c = {
        .ops = &ops, .n_turns = N, .n_places = N, .n_owners = 1, .first_limit = 4, .turns = turn_of, .places = places,
        .steps = steps, .pending = pending, .stacks = (uint8_t *)(uintptr_t)GEN_REQUEST_STACKS,
        .stack_size = GEN_REQUEST_STACK_BYTES_OBJECTS, .stack_stride = GEN_REQUEST_STACK_STRIDE,
    };
    uint64_t used = 0, u;
    uint32_t i, r;

    turns_init(&t, &c);
    for (i = 0; i < N; i++)
        turns_enter(&t, i, i);
    for (r = 0; r <= ROUNDS; r++) {
        while (turns_run_one(&t))
            ;
        ipc(r);
        for (i = N; r < ROUNDS && i-- > 0;)
            turns_complete(&t, ids[i]);
    }
    for (i = 0; i < N; i++) {
        u = turns_stack_used(&t, i);
        used = u > used ? u : used;
    }
    kal42_puts("PROBE ended=");
    kal42_put_dec(ended);
    kal42_puts(" bad=");
    kal42_put_dec(bad);
    kal42_puts(" idle=");
    kal42_put_dec((uint32_t)turns_idle(&t));
    kal42_puts(" stale=");
    kal42_put_dec(t.stale);
    kal42_puts(" stack=");
    kal42_put_dec(used);
    kal42_puts("\n");
}
