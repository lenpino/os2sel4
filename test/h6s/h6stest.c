/*
 * Test personality of the text session image (Spec H6, R5; D-263, D-271). It
 * creates the native process h6snat with its space and its window, created
 * before its thread can run (as s11ntest), installs handle 1 on the console
 * object (io.write of the handles 0 to 2) and waits for the fault at
 * H6S_DIR_FALLO that ends the process. The cases run in h6snat; this
 * personality writes «H6S OK <config>» or «H6S FALLA <step>» on COM2.
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_objects_client.h"
#include "gen_proc_client.h"
#include "gen_task_client.h"
#include "gen_time_client.h"
#include "gen_vmctl_client.h"
#include "kal42_boot.h"
#include "h6s.h"

#define PRIO_NATIVO 100
#define UN_MS 1000000u
#define MOTIVO_FAULT 1u   /* reason of proc.terminate (Spec S9, D-197) */
#define KIND_NATIVO 2u
#define OBJ_CONSOLA 1u
#define DER_WRITE 0x2u
#define DER_QUERY 0x8u

static void falla(const char *paso, uint64_t valor) __attribute__((noreturn));
static void falla(const char *paso, uint64_t valor)
{
    kal42_puts("H6S FALLA ");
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

/* Waits for the fault at H6S_DIR_FALLO that ends the process and terminates it. */
static void concluir(os_procid_t proc)
{
    os_procid_t fproc = os_procid(0);
    os_vaddr_t dir = os_vaddr(0);
    uint64_t ip = 0;
    uint32_t ftid = 0, ftipo = 0;

    /* Polls: no seL4_Wait here (A3 of docs/reglas-arquitectura.toml). */
    for (;;) {
        exigir("task.fault_info", gen_task_fault_info(&fproc, &ftid, &ftipo, &ip, &dir), OS_OK);
        if (os_procid_v(fproc) != 0)
            break;
        gen_time_wait_for(os_duration(UN_MS));
    }
    if (os_procid_v(fproc) != os_procid_v(proc) || ftid != 1 || ftipo != seL4_Fault_VMFault ||
        os_vaddr_v(dir) != H6S_DIR_FALLO)
        falla("h6snat", (uint64_t)ftipo << 32 | ftid);
    exigir("proc.terminate", gen_proc_terminate(proc, MOTIVO_FAULT, ftipo), OS_OK);
}

int main(void)
{
    static const char imagen[] = "h6snat";
    os_procid_t proc = os_procid(0);
    os_handle_t h = os_handle(0);
    uint32_t creada = 0;

    gen_task_ready();
    exigir("proc.create", gen_proc_create(KIND_NATIVO, imagen, sizeof imagen - 1, os_procid(0), &proc), OS_OK);
    exigir("vmctl.space_create", gen_vmctl_space_create(proc, KIND_NATIVO), OS_OK);
    exigir("vmctl.window_create", gen_vmctl_window_create(proc, 1, &creada), OS_OK);
    if (creada != 1)
        falla("created", creada);
    exigir("objects.install", gen_objects_install(proc, H6S_HANDLE_CONSOLA, GEN_SERVER_CONSOLE, os_objid(OBJ_CONSOLA),
                                                  DER_WRITE | DER_QUERY, 0, &h),
           OS_OK);
    exigir("task.create_thread", gen_task_create_thread(proc, 1, PRIO_NATIVO), OS_OK);
    exigir("task.start_thread", gen_task_start_thread(proc, 1), OS_OK);
    concluir(proc);
    kal42_puts("H6S OK " OS2SEL4_CONFIG "\n");
    kal42_halt();
}
