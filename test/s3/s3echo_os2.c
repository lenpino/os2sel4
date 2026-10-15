/*
 * Servidor de eco OS/2 (Spec S3, R8): ping y cycle, que recorre el ciclo de
 * vida completo de una tarea con el servicio task de la root task.
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_echo_mem_client.h"
#include "gen_echo_os2_demux.h"
#include "gen_task_client.h"
#include "os2sel4_boot.h"
#include "srvloop.h"

#define PRIO_HIJOS 100

/* Códigos de first_error para comprobaciones que no son un APIRET. */
#define E_CAPS 0x1001u        /* task_caps tras create */
#define E_FALLO 0x1002u       /* fault_info no coincide */
#define E_SEEN 0x1003u        /* seen no coincide */
#define E_CAPS_FIN 0x1004u    /* task_caps tras destroy */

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
    uint32_t lo = 0, hi = 0, n = 0;

    gen_task_stats(&lo, &hi, &n);
    return (uint64_t)hi << 32 | lo;
}

/* Espera el aviso de fallo de la root task (bit 0 de la notificación ligada). */
static void esperar_fallo(void)
{
    seL4_Word bits = 0;

    while (!(bits & OS2SEL4_NOTIFY_FAULT))
        seL4_Wait(GEN_SLOT_NOTIFY(0), &bits);
}

/* Una vuelta del ciclo. Devuelve 0 o el primer error. */
static uint32_t vuelta(uint32_t kind)
{
    const char *imagen = kind == GEN_KIND_OS2 ? "s3mon" : "s3child";
    uint32_t hilos = kind == GEN_KIND_OS2 ? 2 : 1;
    uint32_t pid = 0, ept = 0, vs = 0, st, tid;
    uint32_t fpid = 0, ftid = 0, ftipo = 0, ip_lo, ip_hi, dir_lo = 1, dir_hi = 1;

    if ((st = gen_task_create(kind, imagen, kind == GEN_KIND_OS2 ? 5 : 7, &pid)) != 0)
        return st;
    if ((st = gen_echo_mem_task_caps(pid, &ept, &vs)) != 0)
        return st;
    if (vs != 1 || ept != (kind == GEN_KIND_OS2))
        return E_CAPS;
    for (tid = 1; tid <= hilos; tid++) {
        if ((st = gen_task_create_thread(pid, tid, PRIO_HIJOS)) != 0)
            return st;
    }
    for (tid = 1; tid <= hilos; tid++) {
        if ((st = gen_task_start_thread(pid, tid)) != 0)
            return st;
    }
    esperar_fallo();
    if ((st = gen_task_fault_info(&fpid, &ftid, &ftipo, &ip_lo, &ip_hi, &dir_lo, &dir_hi)) != 0)
        return st;
    if (fpid != pid || ftipo != seL4_Fault_VMFault || dir_lo != 0 || dir_hi != 0)
        return E_FALLO;
    for (tid = 1; tid <= hilos; tid++) {
        uint32_t k = 0;

        if ((st = gen_echo_mem_seen(pid, tid, &k)) != 0)
            return st;
        if (k != kind)
            return E_SEEN;
    }
    if ((st = gen_task_quiesce(pid)) != 0 || (st = gen_task_destroy(pid)) != 0)
        return st;
    if ((st = gen_echo_mem_task_caps(pid, &ept, &vs)) != 0)
        return st;
    if (ept != 0 || vs != 0)
        return E_CAPS_FIN;
    return 0;
}

uint32_t echo_os2_cycle(const struct gen_caller *caller, uint32_t n, uint32_t kind, uint32_t *done,
                        uint32_t *first_error, uint32_t *leak_lo, uint32_t *leak_hi)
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
    *leak_lo = (uint32_t)fuga;
    *leak_hi = (uint32_t)(fuga >> 32);
    return 0;
}

static const struct srv_service servicios[] = {
    { 252, gen_echo_os2_demux },
};

int main(void)
{
    const struct os2sel4_boot *b = os2sel4_boot();
    const uint8_t *fs = (const uint8_t *)b->bootfs_base;

    /* El bootfs es el CPIO: empieza con la magia de newc. */
    if (b->bootfs_size < 6 || fs[0] != '0' || fs[1] != '7' || fs[2] != '0' || fs[3] != '7' || fs[4] != '0' ||
        fs[5] != '1')
        os2sel4_puts("S3 FALLA bootfs\n");
    gen_task_ready();
    srv_loop(servicios, 1);
}
