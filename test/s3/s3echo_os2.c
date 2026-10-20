/*
 * OS/2 echo server (Spec S3, R8): ping and cycle, which walks the whole life
 * cycle of a task with the task service of the root task.
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_echo_mem_client.h"
#include "gen_echo_os2_demux.h"
#include "gen_proc_client.h"
#include "gen_task_client.h"
#include "os2sel4_boot.h"
#include "srvloop.h"

#define PRIO_HIJOS 100
#define MOTIVO_FAULT 1u   /* reason of proc.terminate (Spec S9, D-197) */

/* first_error codes for checks that are not a neutral status. */
#define E_CAPS 0x1001u        /* task_caps after create */
#define E_FALLO 0x1002u       /* fault_info does not match */
#define E_SEEN 0x1003u        /* seen does not match */
#define E_CAPS_FIN 0x1004u    /* task_caps after destroy */
#define E_GENERACION 0x1005u  /* the destroyed procid does not give NOT_FOUND */

uint32_t echo_os2_ping(const struct gen_caller *caller, uint32_t x, uint32_t *echo, uint32_t *kind, uint32_t *pid,
                       uint32_t *tid)
{
    *echo = x;
    *kind = caller->kind;
    *pid = caller->pid;
    *tid = caller->tid;
    return 0;
}

static uint64_t libres(void)
{
    os_size_t libre = os_size(0);
    uint32_t n = 0;

    gen_task_stats(&libre, &n);
    return os_size_v(libre);
}

/* Waits for the fault notice of the root task (bit 0 of the bound notification). */
static void esperar_fallo(void)
{
    seL4_Word bits = 0;

    while (!(bits & OS2SEL4_NOTIFY_FAULT))
        seL4_Wait(GEN_SLOT_NOTIFY(0), &bits);
}

/* One round of the cycle. Returns 0 or the first error. */
static uint32_t vuelta(uint32_t kind)
{
    const char *imagen = kind == GEN_KIND_OS2 ? "s3mon" : "s3child";
    uint32_t hilos = kind == GEN_KIND_OS2 ? 2 : 1;
    os_procid_t proc = os_procid(0), fproc = os_procid(0);
    os_vaddr_t dir = os_vaddr(1);
    uint64_t ip = 0;
    uint32_t pid, guest_space = 0, vs = 0, st, tid, ftid = 0, ftipo = 0;

    if ((st = gen_proc_create(kind, imagen, kind == GEN_KIND_OS2 ? 5 : 7, os_procid(0), &proc)) != OS_OK)
        return st;
    pid = os_procid_index(proc);
    if ((st = gen_echo_mem_task_caps(pid, &guest_space, &vs)) != 0)
        return st;
    if (vs != 1 || guest_space != (kind == GEN_KIND_OS2))
        return E_CAPS;
    for (tid = 1; tid <= hilos; tid++) {
        if ((st = gen_task_create_thread(proc, tid, PRIO_HIJOS)) != OS_OK)
            return st;
    }
    for (tid = 1; tid <= hilos; tid++) {
        if ((st = gen_task_start_thread(proc, tid)) != OS_OK)
            return st;
    }
    esperar_fallo();
    if ((st = gen_task_fault_info(&fproc, &ftid, &ftipo, &ip, &dir)) != OS_OK)
        return st;
    if (os_procid_v(fproc) != os_procid_v(proc) || ftipo != seL4_Fault_VMFault || os_vaddr_v(dir) != 0)
        return E_FALLO;
    for (tid = 1; tid <= hilos; tid++) {
        uint32_t k = 0;

        if ((st = gen_echo_mem_seen(pid, tid, &k)) != 0)
            return st;
        if (k != kind)
            return E_SEEN;
    }
    /* Termination through proc (Spec S9): quiesce, proclife and destroy. */
    if ((st = gen_proc_terminate(proc, MOTIVO_FAULT, ftipo)) != OS_OK)
        return st;
    /* The destroyed procid stops being valid (D-132), in proc and in the root task. */
    if ((st = gen_proc_terminate(proc, MOTIVO_FAULT, ftipo)) != OS_NOT_FOUND)
        return E_GENERACION;
    if ((st = gen_task_quiesce(proc)) != OS_NOT_FOUND)
        return E_GENERACION;
    if ((st = gen_echo_mem_task_caps(pid, &guest_space, &vs)) != 0)
        return st;
    if (guest_space != 0 || vs != 0)
        return E_CAPS_FIN;
    return 0;
}

uint32_t echo_os2_cycle(const struct gen_caller *caller, uint32_t n, uint32_t kind, uint32_t *done,
                        uint32_t *first_error, os_size_t *leak)
{
    uint64_t primera = 0, fuga = 0;
    uint32_t i;

    (void)caller;
    *done = 0;
    *first_error = 0;
    for (i = 0; i < n; i++) {
        uint32_t st = vuelta(kind);

        if (st != 0) {
            *first_error = st;
            break;
        }
        (*done)++;
        if (i == 0)
            primera = libres();
    }
    if (*done > 0)
        fuga = primera - libres();
    *leak = os_size(fuga);
    return 0;
}

static const struct srv_service servicios[] = {
    { 252, gen_echo_os2_demux },
};

int main(void)
{
    const struct os2sel4_boot *b = os2sel4_boot();
    const uint8_t *fs = (const uint8_t *)b->bootfs_base;

    /* The bootfs is the CPIO: it starts with the newc magic. */
    if (b->bootfs_size < 6 || fs[0] != '0' || fs[1] != '7' || fs[2] != '0' || fs[3] != '7' || fs[4] != '0' ||
        fs[5] != '1')
        os2sel4_puts("S3 FALLA bootfs\n");
    gen_task_ready();
    srv_loop(servicios, 1);
}
