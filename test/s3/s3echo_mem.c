/*
 * Servidor de eco de memoria (Spec S3, R8): ping, pool, seen y task_caps.
 * Registra el último kind de cada (pid, tid) que hace ping.
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_echo_mem_demux.h"
#include "gen_task_client.h"
#include "os2sel4_boot.h"
#include "srvloop.h"

static uint32_t visto[GEN_MAX_TASKS][GEN_MAX_THREADS];

uint32_t echo_mem_ping(const struct gen_caller *caller, uint32_t x, uint32_t *echo, uint32_t *kind, uint32_t *pid,
                       uint32_t *tid)
{
    if (caller->pid < GEN_MAX_TASKS && caller->tid < GEN_MAX_THREADS)
        visto[caller->pid][caller->tid] = caller->kind;
    *echo = x;
    *kind = caller->kind;
    *pid = caller->pid;
    *tid = caller->tid;
    return 0;
}

uint32_t echo_mem_pool(const struct gen_caller *caller, uint32_t *count, uint32_t *bytes_lo, uint32_t *bytes_hi)
{
    const struct os2sel4_boot *b = os2sel4_boot();

    (void)caller;
    *count = (uint32_t)b->pool_count;
    *bytes_lo = (uint32_t)b->pool_bytes;
    *bytes_hi = (uint32_t)(b->pool_bytes >> 32);
    return 0;
}

uint32_t echo_mem_seen(const struct gen_caller *caller, uint32_t pid, uint32_t tid, uint32_t *kind)
{
    (void)caller;
    *kind = pid < GEN_MAX_TASKS && tid < GEN_MAX_THREADS ? visto[pid][tid] : 0;
    return 0;
}

uint32_t echo_mem_task_caps(const struct gen_caller *caller, uint32_t pid, uint32_t *ept, uint32_t *vspace)
{
    (void)caller;
    if (pid == 0 || pid >= GEN_MAX_TASKS)
        return 87;
    *ept = seL4_DebugCapIdentify(GEN_SLOT_EPT(pid)) != 0;
    *vspace = seL4_DebugCapIdentify(GEN_SLOT_PROC_VSPACE(pid)) != 0;
    return 0;
}

static const struct srv_service servicios[] = {
    { 250, gen_echo_mem_demux },
};

int main(void)
{
    gen_task_ready();
    srv_loop(servicios, 1);
}
