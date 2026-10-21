/*
 * Personality of the ST image (Spec ST, R4): the test server. Serves stctl to
 * the native parent sttest: cancels a wait with time.cancel (only the
 * personality and proc may), and creates stespera as its owner (proc.create
 * without parent, thread 1 with the priority of sttest) so that it can end it
 * with proc.terminate while it waits.
 */

#include <sel4/sel4.h>

#include "gen_proc_client.h"
#include "gen_stctl_demux.h"
#include "gen_task_client.h"
#include "gen_time_client.h"
#include "os2sel4_boot.h"
#include "srvloop.h"

#define PRIO_HIJO 100u   /* that of sttest (servers.toml) */
#define KILLED 2u        /* reason of proc (D-197) */

static const char imagen[] = "stespera";

uint32_t stctl_cancelar(const struct gen_caller *caller, os_procid_t proc, uint32_t tid, uint32_t *estado)
{
    (void)caller;
    *estado = gen_time_cancel(proc, tid);
    return 0;
}

uint32_t stctl_lanzar(const struct gen_caller *caller, uint32_t *estado, os_procid_t *proc)
{
    enum os_status st;

    (void)caller;
    *proc = os_procid(0);
    st = gen_proc_create(GEN_KIND_NATIVE, imagen, sizeof imagen - 1, os_procid(0), proc);
    if (st == OS_OK)
        st = gen_task_create_thread(*proc, 1, PRIO_HIJO);
    if (st == OS_OK)
        st = gen_task_start_thread(*proc, 1);
    *estado = st;
    return 0;
}

uint32_t stctl_terminar(const struct gen_caller *caller, os_procid_t proc, uint32_t *estado)
{
    (void)caller;
    *estado = gen_proc_terminate(proc, KILLED, 0);
    return 0;
}

static const struct srv_service servicios[] = {
    { 252, gen_stctl_demux },
};

int main(void)
{
    gen_task_ready();
    srv_loop(servicios, sizeof servicios / sizeof servicios[0]);
}
