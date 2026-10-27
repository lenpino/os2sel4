/*
 * Test personality of the native S10 image (Spec S10). After task.ready it
 * runs the native cases of S10 and prints «S10N caso <n> <name> OK» for each,
 * then «S10N OK <config>», or «S10N FALLA <paso> <valor>» on COM2:
 *   1 libera   (R1, D-107; native path) in each of three rounds, s10nlibera
 *              reads a page after vm.release: VMFault at that address, thread
 *              1; the process ends with proc.terminate (FAULT). vmctl.stats
 *              and task.stats do not change between the first and the last
 *              round.
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_proc_client.h"
#include "gen_task_client.h"
#include "gen_vmctl_client.h"
#include "kal42_boot.h"
#include "s10n.h"

#define VUELTAS 3
#define PRIO_NATIVO 100
#define MOTIVO_FAULT 1u   /* reason of proc.terminate (Spec S9, D-197) */
#define KIND_NATIVO 2u

static void falla(const char *paso, uint64_t valor) __attribute__((noreturn));
static void falla(const char *paso, uint64_t valor)
{
    kal42_puts("S10N FALLA ");
    kal42_puts(paso);
    kal42_puts(" ");
    kal42_put_hex(valor);
    kal42_puts("\n");
    kal42_halt();
}

static void exigir(const char *paso, uint32_t st, uint32_t esperado)
{
    if (st != esperado)
        falla(paso, st);
}

static void caso(unsigned n, const char *nombre)
{
    kal42_puts("S10N caso ");
    kal42_put_dec(n);
    kal42_puts(" ");
    kal42_puts(nombre);
    kal42_puts(" OK\n");
}

struct contadores {
    uint64_t libres, usados;   /* vmctl.stats */
    uint8_t mem[60];           /* its tables, not compared */
    uint32_t n_mem;
    uint32_t espacios;
    uint64_t ut;               /* task.stats */
    uint32_t tareas;
};

static void contar(struct contadores *c)
{
    os_size_t ut = os_size(0);

    exigir("vmctl.stats", gen_vmctl_stats(&c->libres, &c->usados, &c->espacios, c->mem, sizeof c->mem, &c->n_mem), OS_OK);
    exigir("task.stats", gen_task_stats(&ut, &c->tareas), OS_OK);
    c->ut = os_size_v(ut);
}

static void iguales(const struct contadores *a, const struct contadores *b)
{
    if (a->libres != b->libres || a->usados != b->usados || a->espacios != b->espacios)
        falla("fuga en vmctl.stats", a->usados << 32 | b->usados);
    if (a->ut != b->ut || a->tareas != b->tareas)
        falla("fuga en task.stats", a->ut ^ b->ut);
}

/* Waits for the fault notice of the root task (bit 0 of the bound notification). */
static void esperar_fallo(void)
{
    seL4_Word bits = 0;

    while (!(bits & KAL42_NOTIFY_FAULT))
        seL4_Wait(GEN_SLOT_NOTIFY(0), &bits);
}

/* Creates the native process imagen with its space and thread 1, and starts it. */
static os_procid_t lanzar(const char *imagen, uint32_t largo)
{
    os_procid_t proc = os_procid(0);

    exigir("proc.create", gen_proc_create(KIND_NATIVO, imagen, largo, os_procid(0), &proc), OS_OK);
    exigir("vmctl.space_create", gen_vmctl_space_create(proc, KIND_NATIVO), OS_OK);
    exigir("task.create_thread", gen_task_create_thread(proc, 1, PRIO_NATIVO), OS_OK);
    exigir("task.start_thread", gen_task_start_thread(proc, 1), OS_OK);
    return proc;
}

/* Case 1: the read after vm.release faults at the released address. */
static void libera(void)
{
    static const char imagen[] = "s10nlibera";
    os_procid_t proc, fproc = os_procid(0);
    os_vaddr_t dir = os_vaddr(0);
    uint64_t ip = 0;
    uint32_t ftid = 0, ftipo = 0;

    proc = lanzar(imagen, sizeof imagen - 1);
    esperar_fallo();
    exigir("task.fault_info", gen_task_fault_info(&fproc, &ftid, &ftipo, &ip, &dir), OS_OK);
    if (os_procid_v(fproc) != os_procid_v(proc) || ftid != 1 || ftipo != seL4_Fault_VMFault)
        falla("fallo de s10nlibera", (uint64_t)ftipo << 32 | ftid);
    if (os_vaddr_v(dir) != S10N_NATIVO)
        falla("dirección del fallo de s10nlibera", os_vaddr_v(dir));
    exigir("proc.terminate", gen_proc_terminate(proc, MOTIVO_FAULT, ftipo), OS_OK);
}

int main(void)
{
    struct contadores primera, ultima;
    uint32_t i;

    gen_task_ready();
    for (i = 0; i < VUELTAS; i++) {
        libera();
        if (i == 0)
            contar(&primera);
    }
    contar(&ultima);
    iguales(&primera, &ultima);
    caso(1, "libera");
    kal42_puts("S10N OK " OS2SEL4_CONFIG "\n");
    kal42_halt();
}
