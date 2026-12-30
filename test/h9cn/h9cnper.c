/*
 * Test personality of the native image h9cn (Spec H9, «H9c», R3; D-101,
 * D-333), as test/h9bn/h9bnper.c. It creates the native client h9cnc
 * with its space and its window (vmctl.window_create right after
 * vmctl.space_create, before its thread exists; Spec S11, R4), installs the console as H9CN_HANDLE_CONSOLA, which
 * creates its table in objects, starts it and waits for the fault at
 * H9CN_DIR_FALLO that ends it. «H9CN OK <config>» or «H9CN FALLA <step>» on
 * COM2, after the lines of the client. The image h10bn builds the same file
 * with NATIVE_CLIENT "h10bnc" and NATIVE_PREFIX "H10BN" (test/h10bn/), and
 * the image h10cn with NATIVE_CLIENT "h10cnc", NATIVE_PREFIX "H10CN" and
 * NATIVE_RIGHTS with the READ right, for its reader (Spec H10, H10c;
 * test/h10cn/). The image sgn adds NATIVE_HOLD and NATIVE_SEARCH, two
 * directories that the personality holds for the client, as os2 does for an
 * OS/2 process (Spec SG, R4; test/sgn/): the first one protected, so that the
 * client cannot remove it, and the second one for a search, which finds nothing
 * after the client removed it and made another one with its name.
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#ifdef NATIVE_HOLD
#include "gen_files_client.h"
#include "gen_files_const.h"
#endif
#include "gen_objects_client.h"
#include "gen_proc_client.h"
#include "gen_task_client.h"
#include "gen_time_client.h"
#include "gen_vmctl_client.h"
#include "h9cn.h"
#include "kal42_boot.h"

#ifndef NATIVE_CLIENT
#define NATIVE_CLIENT "h9cnc"
#define NATIVE_PREFIX "H9CN"
#endif

#define PRIO_NATIVO 100
#define UN_MS 1000000u
#define MOTIVO_FAULT 1u   /* reason of proc.terminate (Spec S9, D-197) */
#define KIND_NATIVO 2u
#define OBJ_CONSOLA 1u    /* console object (Spec S8, «Consola») */
#define DER_WRITE 0x2u
#define DER_QUERY 0x8u
#ifndef NATIVE_RIGHTS
#define NATIVE_RIGHTS (DER_WRITE | DER_QUERY)
#endif

static void falla(const char *paso, uint64_t valor) __attribute__((noreturn));
static void falla(const char *paso, uint64_t valor)
{
    kal42_puts(NATIVE_PREFIX " FALLA ");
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

#ifdef NATIVE_HOLD
static uint32_t held, search;

static uint32_t hold(os_procid_t proc, const char *dir, uint32_t len, uint32_t mode)
{
    uint32_t h = 0;
    uint64_t file = 0, size = 0;

    exigir("files.hold", gen_files_hold(GEN_SERVER_FILES, proc, mode, dir, len, &h, &file, &size), OS_OK);
    return h;
}

/* After the client: the search does not move to the new directory, and what no hold protects can be removed. */
static void check_holds(os_procid_t proc)
{
    char name[16];
    uint32_t next = 0, end = 0, attr = 0, valid = 0, len = 0;
    uint64_t size = 0, allocated = 0, written = 0;

    exigir("files.list", gen_files_list(GEN_SERVER_FILES, proc, search, 0, 0, 0, &next, &end, &attr, &size, &allocated,
                                        &valid, &written, name, sizeof name, &len), OS_OK);
    exigir("search end", end, 1);
    exigir("files.release", gen_files_release(GEN_SERVER_FILES, proc, search), OS_OK);
    exigir("files.release again", gen_files_release(GEN_SERVER_FILES, proc, search), OS_NOT_FOUND);
    exigir("files.release", gen_files_release(GEN_SERVER_FILES, proc, held), OS_OK);
    exigir("files.remove_dir", gen_files_remove_dir(GEN_SERVER_FILES, NATIVE_HOLD, sizeof NATIVE_HOLD - 1), OS_OK);
}
#endif

int main(void)
{
    static const char imagen[] = NATIVE_CLIENT;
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
    exigir("objects.install", gen_objects_install(proc, H9CN_HANDLE_CONSOLA, GEN_SERVER_CONSOLE,
                                                  os_objid(OBJ_CONSOLA), NATIVE_RIGHTS, 0, &h),
           OS_OK);
    exigir("task.create_thread", gen_task_create_thread(proc, 1, PRIO_NATIVO), OS_OK);
#ifdef NATIVE_HOLD
    held = hold(proc, NATIVE_HOLD, sizeof NATIVE_HOLD - 1, GEN_FILES_HOLD_DIRECTORY);
    search = hold(proc, NATIVE_SEARCH, sizeof NATIVE_SEARCH - 1, GEN_FILES_HOLD_SEARCH);
#endif
    exigir("task.start_thread", gen_task_start_thread(proc, 1), OS_OK);
    /* Polls: no seL4_Wait here (A3 of docs/reglas-arquitectura.toml). */
    for (;;) {
        exigir("task.fault_info", gen_task_fault_info(&fproc, &ftid, &ftipo, &ip, &dir), OS_OK);
        if (os_procid_v(fproc) != 0)
            break;
        gen_time_wait_for(os_duration(UN_MS));
    }
    if (os_procid_v(fproc) != os_procid_v(proc) || ftid != 1 || ftipo != seL4_Fault_VMFault ||
        os_vaddr_v(dir) != H9CN_DIR_FALLO)
        falla("fault", (uint64_t)ftipo << 32 | ftid);
#ifdef NATIVE_HOLD
    check_holds(proc);
#endif
    exigir("proc.terminate", gen_proc_terminate(proc, MOTIVO_FAULT, ftipo), OS_OK);
    gen_time_wait_for(os_duration(100u * UN_MS));
    kal42_puts(NATIVE_PREFIX " OK " OS2SEL4_CONFIG "\n");
    kal42_halt();
}
