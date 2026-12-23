/*
 * The signal core of os2 (lib/os2signal/) behind the interface of driver.h,
 * for the host test of level 1 of H10d (Spec H10, H10d, section 5). The
 * adapter only translates: a RAISE or CLEAR of the core becomes one effect
 * per server that implements interrupt, in the order console, pipes, time;
 * the rest passes as it is. The state of the core (its table of processes)
 * lives in the buffer of the test.
 */

#include <stddef.h>
#include <string.h>

#include "driver.h"
#include "os2signal.h"

struct state {
    struct os2signal s;
    struct os2signal_proc p[H10D_MAX_PROCS];
};

_Static_assert(sizeof(struct state) <= H10D_OS2_STATE, "the state of the core does not fit");
_Static_assert((int)H10D_INTR == (int)OS2SIGNAL_INTR && (int)H10D_KILLPROC == (int)OS2SIGNAL_KILLPROC,
               "the types of the test and of the core differ");

static void reset(void *mem, const struct h10d_setup *setup)
{
    struct state *st = mem;
    unsigned i;

    os2signal_init(&st->s, st->p, H10D_MAX_PROCS);
    for (i = 0; i < setup->nprocs && i < H10D_MAX_PROCS; i++)
        os2signal_start(&st->s, i, setup->session[i]);
}

static unsigned handle(void *mem, const struct h10d_in *m, struct h10d_effect *e)
{
    struct state *st = mem;
    struct os2signal_effect ce[OS2SIGNAL_MAX_EFFECTS(H10D_MAX_PROCS)];
    uint32_t n = 0, i;
    unsigned k = 0, s;

    st->s.p = st->p;   /* the buffer may have been copied back from a snapshot */
    switch (m->kind) {
    case H10D_IN_BREAK:
        n = os2signal_key(&st->s, m->count, m->session, ce);
        break;
    case H10D_IN_TAKE:
        n = os2signal_take(&st->s, m->proc, ce);
        break;
    case H10D_IN_ACK:
    case H10D_IN_RETURN:
        n = os2signal_release(&st->s, m->proc, m->sig, m->kind == H10D_IN_RETURN, ce);
        break;
    case H10D_IN_WAIT:
        n = os2signal_wait(&st->s, m->proc,
                           m->wait == H10D_WAIT_EXEC ? OS2SIGNAL_WAIT_EXEC : OS2SIGNAL_WAIT_INTERRUPTIBLE, ce);
        break;
    case H10D_IN_WAIT_END:
        os2signal_wait_end(&st->s, m->proc);
        break;
    case H10D_IN_FOCUS:
        os2signal_focus(&st->s, m->proc, m->count, m->set);
        break;
    case H10D_IN_ENDING:
        os2signal_ending(&st->s, m->proc);
        break;
    case H10D_IN_END:
        os2signal_end(&st->s, m->proc);
        break;
    case H10D_IN_START:
        os2signal_start(&st->s, m->proc, m->session);
        break;
    }
    for (i = 0; i < n; i++) {
        switch (ce[i].kind) {
        case OS2SIGNAL_RAISE:
        case OS2SIGNAL_CLEAR:
            for (s = 0; s < H10D_SERVERS; s++, k++) {
                if (k >= H10D_MAX_EFFECTS)
                    return H10D_MAX_EFFECTS + 1u;   /* the test fails on more than the limit */
                memset(&e[k], 0, sizeof e[k]);
                e[k].kind = ce[i].kind == OS2SIGNAL_RAISE ? H10D_RAISE : H10D_CLEAR;
                e[k].proc = ce[i].slot;
                e[k].server = (uint8_t)s;
            }
            break;
        default:
            if (k >= H10D_MAX_EFFECTS)
                return H10D_MAX_EFFECTS + 1u;
            memset(&e[k], 0, sizeof e[k]);
            e[k].proc = ce[i].slot;
            if (ce[i].kind == OS2SIGNAL_NOTIFY) {
                e[k].kind = H10D_NOTIFY;
            } else if (ce[i].kind == OS2SIGNAL_CANCEL_WAIT) {
                e[k].kind = H10D_CANCEL_WAIT;
            } else {
                e[k].kind = H10D_REPLY;
                e[k].reply = ce[i].reply == OS2SIGNAL_DELIVER   ? H10D_DELIVER
                             : ce[i].reply == OS2SIGNAL_NOTHING ? H10D_NOTHING
                                                                : H10D_OK;
                e[k].sig = ce[i].sig;
            }
            k++;
            break;
        }
    }
    return k;
}

static int pending(const void *mem, unsigned proc, unsigned sig)
{
    const struct state *st = mem;

    return proc < H10D_MAX_PROCS && sig < H10D_SIGS && st->p[proc].pending[sig];
}

static int held(const void *mem, unsigned proc, unsigned sig)
{
    const struct state *st = mem;

    return proc < H10D_MAX_PROCS && sig < H10D_SIGS && st->p[proc].held[sig];
}

static unsigned deliveries(const void *mem, unsigned proc)
{
    const struct state *st = mem;

    return proc < H10D_MAX_PROCS ? st->p[proc].deliveries : 0;
}

const struct h10d_os2_ops h10d_core = {
    "núcleo de señales de os2 (lib/os2signal)", reset, handle, pending, held, deliveries,
};
