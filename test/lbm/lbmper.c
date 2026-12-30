/*
 * Test personality of the image lbm (Spec SB, section 3; test/lbm/README.md).
 * It creates the load and the probe, both of priority 100, as
 * test/h9cn/h9cnper.c does with its client; the counter is a boot task. It
 * looks once per second for the mark that ends the load, and then ends the
 * others in order, so that their lines never mix: the probe stops, the counter
 * writes, the load writes, the probe writes, and files writes its stamps when
 * the last mark is removed. «LB OK <config>» is the last line.
 */

#include <sel4/sel4.h>

#include "gen_proc_client.h"
#include "gen_task_client.h"
#include "gen_vmctl_client.h"
#include "lb.h"

#define PRIO_CLIENT 100u
#define REASON_FAULT 1u    /* reason of proc.terminate (Spec S9, D-197) */
#define OBJ_CONSOLE 1u     /* console object (Spec S8, «Consola») */
#define RIGHT_QUERY 0x8u
#define RIGHT_WRITE 0x2u

static void fail(const char *step, uint64_t v) __attribute__((noreturn));
static void fail(const char *step, uint64_t v)
{
    kal42_puts("LB FALLA personalidad ");
    kal42_puts(step);
    kal42_puts(" ");
    kal42_put_hex(v);
    kal42_puts("\n");
    kal42_halt();
}

static void require(const char *step, enum os_status st)
{
    if (st != OS_OK)
        fail(step, st);
}

static void signal(os_procid_t proc, uint32_t index)
{
    os_handle_t h = os_handle(0);

    require("objects.install", gen_objects_install(proc, index, GEN_SERVER_CONSOLE, os_objid(OBJ_CONSOLE),
                                                   RIGHT_WRITE | RIGHT_QUERY, 0, &h));
}

static os_procid_t start(const char *image, uint32_t len)
{
    os_procid_t proc = os_procid(0);
    uint32_t created = 0;

    require("proc.create", gen_proc_create(GEN_KIND_NATIVE, image, len, os_procid(0), &proc));
    require("vmctl.space_create", gen_vmctl_space_create(proc, GEN_KIND_NATIVE));
    require("vmctl.window_create", gen_vmctl_window_create(proc, 1, &created));
    if (created != 1)
        fail("created", created);
    signal(proc, LB_HANDLE_CONSOLE);
    require("task.create_thread", gen_task_create_thread(proc, 1, PRIO_CLIENT));
    require("task.start_thread", gen_task_start_thread(proc, 1));
    return proc;
}

/* The fault pending of some client, or 0. */
static os_procid_t fault(void)
{
    os_procid_t proc = os_procid(0);
    os_vaddr_t dir = os_vaddr(0);
    uint64_t ip = 0;
    uint32_t tid = 0, type = 0;

    require("task.fault_info", gen_task_fault_info(&proc, &tid, &type, &ip, &dir));
    if (os_procid_v(proc) != 0 && (type != seL4_Fault_VMFault || os_vaddr_v(dir) != LB_FAULT))
        fail("fault", ip);
    return proc;
}

/* No client may end before its turn: lb_fail ends one with the same fault. */
static void wait_file(const char *path, uint32_t len)
{
    while (!lb_exists(path, len)) {
        if (os_procid_v(fault()) != 0)
            fail("early end", 0);
        gen_time_wait_for(os_duration(1000u * LB_MS));
    }
}

static void wait_end(os_procid_t client)
{
    os_procid_t p;

    while (os_procid_v(p = fault()) == 0)
        gen_time_wait_for(os_duration(20u * LB_MS));
    if (os_procid_v(p) != os_procid_v(client))
        fail("order", os_procid_v(p));
    require("proc.terminate", gen_proc_terminate(p, REASON_FAULT, seL4_Fault_VMFault));
}

int main(void)
{
    static const char load_image[] = "lbcarga", probe_image[] = "lbsonda";
    os_procid_t load, probe;

    gen_task_ready();
    kal42_puts("LB inicio\n");
    probe = start(probe_image, sizeof probe_image - 1);
    load = start(load_image, sizeof load_image - 1);
    wait_file(LB_LOAD_DONE, sizeof LB_LOAD_DONE - 1);
    signal(probe, LB_HANDLE_STOP);
    wait_file(LB_COUNTER_DONE, sizeof LB_COUNTER_DONE - 1);
    signal(load, LB_HANDLE_PRINT);
    wait_end(load);
    signal(probe, LB_HANDLE_PRINT);
    wait_end(probe);
    require("files.remove", gen_files_remove(GEN_SERVER_FILES, LB_COUNTER_DONE, sizeof LB_COUNTER_DONE - 1));
    kal42_puts("LB OK " OS2SEL4_CONFIG "\n");
    kal42_halt();
}
