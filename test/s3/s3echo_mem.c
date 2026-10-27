/*
 * Memory echo server (Spec S3, R8): ping, pool, seen and task_caps. It
 * records the last kind of every (pid, tid) that pings.
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_echo_mem_demux.h"
#include "gen_proclife_demux.h"
#include "gen_task_client.h"
#include "os2sel4_boot.h"
#include "srvloop.h"

static uint32_t visto[GEN_MAX_TASKS][GEN_MAX_THREADS];

enum os_status kal42_ipc_echo_mem_ping(const struct gen_caller *caller, uint32_t x, uint32_t *echo, uint32_t *kind,
                                       uint32_t *pid, uint32_t *tid)
{
    if (caller->pid < GEN_MAX_TASKS && caller->tid < GEN_MAX_THREADS)
        visto[caller->pid][caller->tid] = caller->kind;
    *echo = x;
    *kind = caller->kind;
    *pid = caller->pid;
    *tid = caller->tid;
    return OS_OK;
}

enum os_status kal42_ipc_echo_mem_pool(const struct gen_caller *caller, uint32_t *count, os_size_t *bytes)
{
    const struct os2sel4_boot *b = os2sel4_boot();

    (void)caller;
    *count = (uint32_t)b->pool_count;
    *bytes = os_size(b->pool_bytes);
    return OS_OK;
}

enum os_status kal42_ipc_echo_mem_seen(const struct gen_caller *caller, uint32_t pid, uint32_t tid, uint32_t *kind)
{
    (void)caller;
    *kind = pid < GEN_MAX_TASKS && tid < GEN_MAX_THREADS ? visto[pid][tid] : 0;
    return OS_OK;
}

enum os_status kal42_ipc_echo_mem_task_caps(const struct gen_caller *caller, uint32_t pid, uint32_t *guest_space,
                                            uint32_t *vspace)
{
    (void)caller;
    if (pid == 0 || pid >= GEN_MAX_TASKS)
        return OS_INVALID_ARGUMENT;
    *guest_space = seL4_DebugCapIdentify(GEN_SLOT_GUEST_SPACE(pid)) != 0;
    *vspace = seL4_DebugCapIdentify(GEN_SLOT_PROC_VSPACE(pid)) != 0;
    return OS_OK;
}

/* proclife.exit (Spec S9): answers OK and logs the PID it received. */
enum os_status kal42_ipc_proclife_exit(const struct gen_caller *caller, os_procid_t proc)
{
    (void)caller;
    os2sel4_puts("S3 eco memoria: proclife.exit pid=");
    os2sel4_put_dec(os_procid_index(proc));
    os2sel4_puts("\n");
    return OS_OK;
}

static const struct srv_service servicios[] = {
    { 250, gen_echo_mem_demux },
    { 13, gen_proclife_demux },
};

int main(void)
{
    gen_task_ready();
    srv_loop(servicios, sizeof servicios / sizeof servicios[0]);
}
