/*
 * Interruption marks of a neutral server (Spec H10, H10d, section 3). See
 * marks.h.
 */

#include "marks.h"

static int inside(const struct marks *k, uint32_t pid, uint32_t tid)
{
    return pid < k->max_pids && tid < k->max_tids;
}

void marks_init(struct marks *k, uint8_t *mem, uint32_t max_pids, uint32_t max_tids)
{
    uint32_t i;

    k->m = mem;
    k->max_pids = max_pids;
    k->max_tids = max_tids;
    for (i = 0; i < max_pids * max_tids; i++)
        mem[i] = 0;
}

void marks_set(struct marks *k, uint32_t pid, uint32_t tid)
{
    if (inside(k, pid, tid))
        k->m[pid * k->max_tids + tid] = 1;
}

void marks_clear(struct marks *k, uint32_t pid, uint32_t tid)
{
    if (inside(k, pid, tid))
        k->m[pid * k->max_tids + tid] = 0;
}

void marks_clear_process(struct marks *k, uint32_t pid)
{
    uint32_t t;

    for (t = 0; pid < k->max_pids && t < k->max_tids; t++)
        k->m[pid * k->max_tids + t] = 0;
}

int marks_test(const struct marks *k, uint32_t pid, uint32_t tid)
{
    return inside(k, pid, tid) && k->m[pid * k->max_tids + tid] != 0;
}

enum marks_decision marks_decide(const struct marks *k, uint32_t pid, uint32_t tid, int can_finish)
{
    if (can_finish)
        return MARKS_ANSWER;
    return marks_test(k, pid, tid) ? MARKS_INTERRUPTED : MARKS_WAIT;
}

uint32_t marks_count(const struct marks *k)
{
    uint32_t i, n = 0;

    for (i = 0; i < k->max_pids * k->max_tids; i++)
        n += k->m[i] != 0;
    return n;
}
