/*
 * Personality of the S9 image (Spec S9, R5): the test server. Serves s9ctl to
 * the native processes: keeps the procid and thread whose proc.wait it
 * cancels when s9cancela asks for it (proc.cancel, D-197), and measures the
 * counters of the leak check (task.stats, objects.stats and vmctl.stats,
 * which only the personality may read).
 */

#include <sel4/sel4.h>

#include "gen_objects_client.h"
#include "gen_proc_client.h"
#include "gen_s9ctl_demux.h"
#include "gen_task_client.h"
#include "gen_vmctl_client.h"
#include "kal42_boot.h"
#include "srvloop.h"

static os_procid_t registrado;
static uint32_t registrado_tid;

uint32_t s9ctl_registrar(const struct gen_caller *caller, os_procid_t proc, uint32_t tid)
{
    (void)caller;
    registrado = proc;
    registrado_tid = tid;
    return 0;
}

uint32_t s9ctl_cancelar(const struct gen_caller *caller, uint32_t *estado)
{
    (void)caller;
    *estado = gen_proc_cancel(registrado, registrado_tid);
    return 0;
}

uint32_t s9ctl_medir(const struct gen_caller *caller, os_size_t *ut, uint32_t *tareas, uint32_t *handles,
                     uint32_t *tablas, uint64_t *usados, uint32_t *espacios)
{
    uint64_t libres = 0;
    uint8_t mem[60];
    uint32_t n_mem = 0;

    (void)caller;
    if (gen_task_stats(ut, tareas) != OS_OK || gen_objects_stats(handles, tablas) != OS_OK ||
        gen_vmctl_stats(&libres, usados, espacios, mem, sizeof mem, &n_mem) != OS_OK)
        kal42_puts("S9 FALLA medir\n");
    return 0;
}

static const struct srv_service servicios[] = {
    { 253, gen_s9ctl_demux },
};

int main(void)
{
    gen_task_ready();
    srv_loop(servicios, sizeof servicios / sizeof servicios[0]);
}
