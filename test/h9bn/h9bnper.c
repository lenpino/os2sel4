/*
 * Test personality of the native image h9bn (Spec H9, «H9b», R3; D-332, 1).
 * It creates the native client h9bnc with its space and its window
 * (vmctl.window_create right after vmctl.space_create, before its thread
 * exists; Spec S11, R4), installs the console as H9BN_HANDLE_CONSOLA, which
 * creates its table in objects, starts it and waits for the fault at
 * H9BN_DIR_FALLO that ends it. «H9BN OK <config>» or «H9BN FALLA <step>» on
 * COM2, after the lines of the client and of the measurements.
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_objects_client.h"
#include "gen_proc_client.h"
#include "gen_task_client.h"
#include "gen_time_client.h"
#include "gen_vmctl_client.h"
#include "h9bn.h"
#include "kal42_boot.h"

#define PRIO_NATIVO 100
#define UN_MS 1000000u
#define MOTIVO_FAULT 1u   /* reason of proc.terminate (Spec S9, D-197) */
#define KIND_NATIVO 2u
#define OBJ_CONSOLA 1u    /* console object (Spec S8, «Consola») */
#define DER_WRITE 0x2u
#define DER_QUERY 0x8u

static void falla(const char *paso, uint64_t valor) __attribute__((noreturn));
static void falla(const char *paso, uint64_t valor)
{
    kal42_puts("H9BN FALLA ");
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

int main(void)
{
    static const char imagen[] = "h9bnc";
    os_procid_t proc = os_procid(0), fproc = os_procid(0);
    os_handle_t h = os_handle(0);
    os_vaddr_t dir = os_vaddr(0);
    uint64_t ip = 0;
    uint32_t creada = 0, ftid = 0, ftipo = 0;

    gen_task_ready();
    exigir("proc.create", gen_proc_create(KIND_NATIVO, imagen, sizeof imagen - 1, os_procid(0), &proc), OS_OK);
    exigir("vmctl.space_create", gen_vmctl_space_create(proc, KIND_NATIVO), OS_OK);
    exigir("vmctl.window_create", gen_vmctl_window_create(proc, 1, &creada), OS_OK);
    if (creada != 1)
        falla("created", creada);
    exigir("objects.install", gen_objects_install(proc, H9BN_HANDLE_CONSOLA, GEN_SERVER_CONSOLE,
                                                  os_objid(OBJ_CONSOLA), DER_WRITE | DER_QUERY, 0, &h),
           OS_OK);
    exigir("task.create_thread", gen_task_create_thread(proc, 1, PRIO_NATIVO), OS_OK);
    exigir("task.start_thread", gen_task_start_thread(proc, 1), OS_OK);
    /* Polls: no seL4_Wait here (A3 of docs/reglas-arquitectura.toml). */
    for (;;) {
        exigir("task.fault_info", gen_task_fault_info(&fproc, &ftid, &ftipo, &ip, &dir), OS_OK);
        if (os_procid_v(fproc) != 0)
            break;
        gen_time_wait_for(os_duration(UN_MS));
    }
    if (os_procid_v(fproc) != os_procid_v(proc) || ftid != 1 || ftipo != seL4_Fault_VMFault ||
        os_vaddr_v(dir) != H9BN_DIR_FALLO)
        falla("fault", (uint64_t)ftipo << 32 | ftid);
    /* proclife.exit of files and objects writes their measurements (D-324). */
    exigir("proc.terminate", gen_proc_terminate(proc, MOTIVO_FAULT, ftipo), OS_OK);
    gen_time_wait_for(os_duration(100u * UN_MS));
    kal42_puts("H9BN OK " OS2SEL4_CONFIG "\n");
    kal42_halt();
}
