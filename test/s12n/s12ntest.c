/*
 * Test personality of the native s12n image (Spec S12, R5; D-101, D-254, 2;
 * D-256, 4). It creates the native processes s12na and s12nb, without a memory
 * space nor a window (their names fit in the message), installs the console
 * as handle S12N_HANDLE_CONSOLA in each one, which creates its table in
 * objects, and starts them together: they open files of the files server
 * with objects.open, check sharing between two processes and measure the
 * close of one while the other opens (test/s12n/README.md). Each one faults
 * at S12N_DIR_FALLO when it is done; this personality terminates both.
 * «S12N caso 1 dos_procesos OK», «S12N OK <config>» or «S12N FALLA <step>» on
 * COM2.
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_objects_client.h"
#include "gen_proc_client.h"
#include "gen_task_client.h"
#include "gen_time_client.h"
#include "kal42_boot.h"
#include "s12n.h"

#define PRIO_NATIVO 100
#define UN_MS 1000000u
#define MOTIVO_FAULT 1u   /* reason of proc.terminate (Spec S9, D-197) */
#define KIND_NATIVO 2u
#define OBJ_CONSOLA 1u    /* console object (Spec S8, «Consola») */
#define DER_WRITE 0x2u
#define DER_QUERY 0x8u
#define NATIVOS 2u

static void falla(const char *paso, uint64_t valor) __attribute__((noreturn));
static void falla(const char *paso, uint64_t valor)
{
    kal42_puts("S12N FALLA ");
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

static os_procid_t crear(const char *imagen, uint32_t largo)
{
    os_procid_t proc = os_procid(0);
    os_handle_t h = os_handle(0);

    exigir("proc.create", gen_proc_create(KIND_NATIVO, imagen, largo, os_procid(0), &proc), OS_OK);
    exigir("objects.install", gen_objects_install(proc, S12N_HANDLE_CONSOLA, GEN_SERVER_CONSOLE,
                                                  os_objid(OBJ_CONSOLA), DER_WRITE | DER_QUERY, 0, &h),
           OS_OK);
    exigir("task.create_thread", gen_task_create_thread(proc, 1, PRIO_NATIVO), OS_OK);
    return proc;
}

/* Waits for the fault at S12N_DIR_FALLO of each process and terminates it. */
static void concluir(const os_procid_t *procs)
{
    os_procid_t fproc = os_procid(0);
    os_vaddr_t dir = os_vaddr(0);
    uint64_t ip = 0;
    uint32_t ftid = 0, ftipo = 0, hechos = 0, i;
    int visto[NATIVOS] = {0, 0};

    /* Polls: no seL4_Wait here (A3 of docs/reglas-arquitectura.toml). */
    while (hechos < NATIVOS) {
        exigir("task.fault_info", gen_task_fault_info(&fproc, &ftid, &ftipo, &ip, &dir), OS_OK);
        if (os_procid_v(fproc) == 0) {
            gen_time_wait_for(os_duration(UN_MS));
            continue;
        }
        for (i = 0; i < NATIVOS && os_procid_v(procs[i]) != os_procid_v(fproc); i++)
            ;
        if (i == NATIVOS || visto[i] || ftid != 1 || ftipo != seL4_Fault_VMFault ||
            os_vaddr_v(dir) != S12N_DIR_FALLO)
            falla("fault", (uint64_t)ftipo << 32 | ftid);
        exigir("proc.terminate", gen_proc_terminate(fproc, MOTIVO_FAULT, ftipo), OS_OK);
        visto[i] = 1;
        hechos++;
    }
}

int main(void)
{
    static const char a[] = "s12na", b[] = "s12nb";
    os_procid_t procs[NATIVOS];
    uint32_t i;

    gen_task_ready();
    procs[0] = crear(a, sizeof a - 1);
    procs[1] = crear(b, sizeof b - 1);
    for (i = 0; i < NATIVOS; i++)
        exigir("task.start_thread", gen_task_start_thread(procs[i], 1), OS_OK);
    concluir(procs);
    kal42_puts("S12N caso 1 dos_procesos OK\n");
    kal42_puts("S12N OK " OS2SEL4_CONFIG "\n");
    kal42_halt();
}
