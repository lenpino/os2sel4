/*
 * Test personality of the native S11 image (Spec S11, R4; D-101, D-222, the
 * decisions of R4 of 9 November 2026). It creates two native processes:
 *   1 con_ventana  s11nnat, with its space and its window created by this
 *                  personality before its thread can run; it writes 64 KB and
 *                  1 MB to sink through its window and sink checks the sum
 *   2 sin_espacio  s11nsin, created with no space nor window; a write larger
 *                  than GEN_MAX_BYTES gives INVALID_ARGUMENT
 * Each process faults at S11N_DIR_FALLO when it is done, as s10nlibera.
 * «S11N caso <n> <name> OK», «S11N OK <config>» or «S11N FALLA <step>» on COM2.
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_objects_client.h"
#include "gen_proc_client.h"
#include "gen_task_client.h"
#include "gen_time_client.h"
#include "gen_vmctl_client.h"
#include "kal42_boot.h"
#include "s11n.h"

#define PRIO_NATIVO 100
#define UN_MS 1000000u
#define MOTIVO_FAULT 1u   /* reason of proc.terminate (Spec S9, D-197) */
#define KIND_NATIVO 2u
#define DER_WRITE 0x2u
#define DER_QUERY 0x8u

static void falla(const char *paso, uint64_t valor) __attribute__((noreturn));
static void falla(const char *paso, uint64_t valor)
{
    kal42_puts("S11N FALLA ");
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
    kal42_puts("S11N caso ");
    kal42_put_dec(n);
    kal42_puts(" ");
    kal42_puts(nombre);
    kal42_puts(" OK\n");
}

static void instalar_sink(os_procid_t proc)
{
    os_handle_t h = os_handle(0);

    exigir("objects.install", gen_objects_install(proc, S11N_HANDLE_SINK, GEN_SERVER_SINK, os_objid(1),
                                                  DER_WRITE | DER_QUERY, 0, &h),
           OS_OK);
}

static void arrancar(os_procid_t proc)
{
    exigir("task.create_thread", gen_task_create_thread(proc, 1, PRIO_NATIVO), OS_OK);
    exigir("task.start_thread", gen_task_start_thread(proc, 1), OS_OK);
}

/* Waits for the fault at S11N_DIR_FALLO that ends the process and terminates it. */
static void concluir(const char *nombre, os_procid_t proc)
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
    if (os_procid_v(fproc) != os_procid_v(proc) || ftid != 1 || ftipo != seL4_Fault_VMFault || os_vaddr_v(dir) != S11N_DIR_FALLO)
        falla(nombre, (uint64_t)ftipo << 32 | ftid);
    exigir("proc.terminate", gen_proc_terminate(proc, MOTIVO_FAULT, ftipo), OS_OK);
}

static void con_ventana(void)
{
    static const char imagen[] = "s11nnat";
    os_procid_t proc = os_procid(0);
    uint32_t creada = 0;

    /*
     * Whoever creates the space asks for the window right after it, while no
     * thread of the process exists (Spec S11, R4; decisions of 9 November
     * 2026). A failure of any step ends the process with proc.terminate, which
     * reaches proclife.exit of memory: space and windows are gone with it.
     */
    exigir("proc.create", gen_proc_create(KIND_NATIVO, imagen, sizeof imagen - 1, os_procid(0), &proc), OS_OK);
    exigir("vmctl.space_create", gen_vmctl_space_create(proc, KIND_NATIVO), OS_OK);
    exigir("vmctl.window_create", gen_vmctl_window_create(proc, 1, &creada), OS_OK);
    if (creada != 1)
        falla("created", creada);
    instalar_sink(proc);
    arrancar(proc);
    concluir(imagen, proc);
    caso(1, "con_ventana");
}

static void sin_espacio(void)
{
    static const char imagen[] = "s11nsin";
    os_procid_t proc = os_procid(0);

    exigir("proc.create", gen_proc_create(KIND_NATIVO, imagen, sizeof imagen - 1, os_procid(0), &proc), OS_OK);
    instalar_sink(proc);
    arrancar(proc);
    concluir(imagen, proc);
    caso(2, "sin_espacio");
}

int main(void)
{
    gen_task_ready();
    con_ventana();
    sin_espacio();
    kal42_puts("S11N OK " OS2SEL4_CONFIG "\n");
    kal42_halt();
}
