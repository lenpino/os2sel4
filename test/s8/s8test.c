/*
 * Test personality of the S8 image (Spec S8, «Imagen S8»). Runs cycle(10):
 * in every round it creates s8native with the native sequence (task, vmctl,
 * objects.install of 0, 1 and 2 towards the console, thread), checks the
 * install and vmctl statuses, waits for the deliberate fault of s8native and
 * ends the process with the D-133 sequence. It compares, after the first and
 * the last round, vmctl.stats, task.stats, objects.stats and console.stats
 * (no leaks) and prints «S8 OK <config>» or «S8 FALLA <paso> <valor>» on COM2.
 */

#include <sel4/sel4.h>

#include "gen_console_client.h"
#include "gen_cspace.h"
#include "gen_objects_client.h"
#include "gen_proc_client.h"
#include "gen_task_client.h"
#include "gen_vmctl_client.h"
#include "kal42_boot.h"
#include "s8.h"

#define VUELTAS 10
#define PRIO_NATIVO 100
#define MOTIVO_FAULT 1u   /* reason of proc.terminate (Spec S9, D-197) */
#define IMAGEN "s8native"
#define KIND_NATIVO 2u

static void falla(const char *paso, uint64_t valor) __attribute__((noreturn));
static void falla(const char *paso, uint64_t valor)
{
    kal42_puts("S8 FALLA ");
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

struct contadores {
    uint64_t libres, usados;   /* vmctl.stats */
    uint8_t mem[60];           /* its tables, not compared */
    uint32_t n_mem;
    uint32_t espacios;
    uint64_t ut;               /* task.stats */
    uint32_t tareas;
    uint32_t handles, tablas;  /* objects.stats */
    uint32_t refs;             /* console.stats */
};

static void contar(struct contadores *c)
{
    os_size_t ut = os_size(0);

    exigir("vmctl.stats", gen_vmctl_stats(&c->libres, &c->usados, &c->espacios, c->mem, sizeof c->mem, &c->n_mem), OS_OK);
    exigir("task.stats", gen_task_stats(&ut, &c->tareas), OS_OK);
    exigir("objects.stats", gen_objects_stats(&c->handles, &c->tablas), OS_OK);
    exigir("console.stats", gen_console_stats(&c->refs), OS_OK);
    c->ut = os_size_v(ut);
}

static void iguales(const struct contadores *a, const struct contadores *b)
{
    if (a->libres != b->libres || a->usados != b->usados || a->espacios != b->espacios)
        falla("fuga en vmctl.stats", a->usados << 32 | b->usados);
    if (a->ut != b->ut || a->tareas != b->tareas)
        falla("fuga en task.stats", a->ut ^ b->ut);
    if (a->handles != b->handles || a->tablas != b->tablas)
        falla("fuga en objects.stats", (uint64_t)a->handles << 32 | b->handles);
    if (a->refs != b->refs)
        falla("fuga en console.stats", (uint64_t)a->refs << 32 | b->refs);
}

/* Waits for the fault notice of the root task (bit 0 of the bound notification). */
static void esperar_fallo(void)
{
    seL4_Word bits = 0;

    while (!(bits & KAL42_NOTIFY_FAULT))
        seL4_Wait(GEN_SLOT_NOTIFY(0), &bits);
}

static void vuelta(void)
{
    os_procid_t proc = os_procid(0), fproc = os_procid(0);
    os_handle_t h = os_handle(0);
    os_vaddr_t dir = os_vaddr(0);
    uint64_t ip = 0;
    uint32_t i, ftid = 0, ftipo = 0;

    /* Creation of a native test process (Spec S8, «Secuencias»). */
    exigir("proc.create", gen_proc_create(KIND_NATIVO, IMAGEN, sizeof IMAGEN - 1, os_procid(0), &proc), OS_OK);
    exigir("vmctl.space_create", gen_vmctl_space_create(proc, KIND_NATIVO), OS_OK);
    for (i = 0; i < 3; i++) {
        exigir("objects.install", gen_objects_install(proc, i, GEN_SERVER_CONSOLE, os_objid(S8_OBJ_CONSOLA),
                                                      S8_WRITE | S8_QUERY, 0, &h),
               OS_OK);
        if (os_handle_index(h) != i)
            falla("índice de install", os_handle_v(h));
    }

    /* install and vmctl statuses. */
    exigir("objects.install en índice ocupado",
           gen_objects_install(proc, 1, GEN_SERVER_CONSOLE, os_objid(S8_OBJ_CONSOLA), S8_WRITE, 0, &h),
           OS_ALREADY_EXISTS);
    exigir("objects.install con obj 2 (rechazo de la consola)",
           gen_objects_install(proc, 3, GEN_SERVER_CONSOLE, os_objid(2), S8_WRITE, 0, &h), OS_NOT_FOUND);
    exigir("vmctl.space_create repetido", gen_vmctl_space_create(proc, KIND_NATIVO), OS_ALREADY_EXISTS);
    exigir("vmctl de otra generación",
           gen_vmctl_load_unmap(os_procid_make(os_procid_index(proc), os_procid_gen(proc) + 1)), OS_NOT_FOUND);

    exigir("task.create_thread", gen_task_create_thread(proc, 1, PRIO_NATIVO), OS_OK);
    exigir("task.start_thread", gen_task_start_thread(proc, 1), OS_OK);
    esperar_fallo();
    exigir("task.fault_info", gen_task_fault_info(&fproc, &ftid, &ftipo, &ip, &dir), OS_OK);
    if (os_procid_v(fproc) != os_procid_v(proc) || ftid != 1 || ftipo != seL4_Fault_VMFault ||
        os_vaddr_v(dir) != 0)
        falla("fallo de s8native", (uint64_t)ftipo << 32 | ftid);

    /* Termination through proc (Spec S9): quiesce, proclife of objects and memory, destroy. */
    exigir("proc.terminate", gen_proc_terminate(proc, MOTIVO_FAULT, ftipo), OS_OK);
    exigir("proc.terminate repetido", gen_proc_terminate(proc, MOTIVO_FAULT, ftipo), OS_NOT_FOUND);
}

int main(void)
{
    struct contadores primera, ultima;
    uint32_t i;

    gen_task_ready();
    for (i = 0; i < VUELTAS; i++) {
        vuelta();
        if (i == 0)
            contar(&primera);
    }
    contar(&ultima);
    iguales(&primera, &ultima);
    if (ultima.usados != 0 || ultima.espacios != 0 || ultima.handles != 0 || ultima.tablas != 0 || ultima.refs != 0)
        falla("contadores al terminar", (uint64_t)ultima.handles << 32 | ultima.refs);
    kal42_puts("S8 OK " OS2SEL4_CONFIG "\n");
    kal42_halt();
}
