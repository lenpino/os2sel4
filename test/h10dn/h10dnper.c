/*
 * Test personality of the native image h10dn (Spec H10, H10d, d2, part 1c;
 * D-348, 4; test/h10dn/README.md). It exercises, by the generated clients,
 * the calls of H10d that d1 did not run: text.break_subscribe,
 * text.break_take with the notification of the key (KAL42_NOTIFY_BREAK),
 * and interrupt.raise and interrupt.clear of console, pipes and time. The
 * target of raise and clear is thread 1 of the native client h10dnc. There
 * is no guest and no signal: the personality only drives the neutral
 * protocol, one fixed step per break key.
 *
 * It creates the client as h9cnper does (test/h9cn/h9cnper.c), installs the
 * console as its handle 1, subscribes to the break key and serves with
 * srv_loop, so that the key and the final fault of the client arrive as the
 * bits of its notification (srv_notify). Each break key is one step:
 *
 *   1  raise in console              (p1: the console read is interrupted)
 *   2  clear in console, raise in pipes  (p2: the pipe read is interrupted)
 *   3  clear in pipes, raise in time     (p3: time.wait_for is interrupted)
 *   4  clear in time                 (p4: a read and a wait finish normally)
 *   5  break_subscribe(0), then thread 2 of the client, which writes one
 *      byte to the pipe (p5: the pipe read waits and gets the byte; p6:
 *      Ctrl+C is the key 0x03 again)
 *
 * A step sets the mark of the next server before it clears the one of the
 * previous step, so the client gets INTERRUPTED whether its call was waiting
 * or arrives after the raise. Each call writes «H10DN per.<step> <call>
 * st=<status>» on COM2; «H10DN OK <config>» or «H10DN FALLA <step>» ends.
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_interrupt_client.h"
#include "gen_objects_client.h"
#include "gen_proc_client.h"
#include "gen_task_client.h"
#include "gen_text_client.h"
#include "gen_vmctl_client.h"
#include "h10dn.h"
#include "kal42_boot.h"
#include "srvloop.h"

#define PRIO_NATIVE 100
#define REASON_FAULT 1u   /* reason of proc.terminate (Spec S9, D-197) */
#define KIND_NATIVE 2u
#define OBJ_CONSOLE 1u    /* console object (Spec S8, «Consola») */
#define RIGHTS 0xBu       /* READ (0x1), WRITE (0x2) and QUERY (0x8) of objref */

static os_procid_t client;
static uint32_t steps;    /* break keys attended */
static uint32_t keys;     /* sum of the counts of text.break_take */

static void fail(const char *step, uint64_t value) __attribute__((noreturn));
static void fail(const char *step, uint64_t value)
{
    kal42_puts("H10DN FALLA ");
    kal42_puts(step);
    kal42_puts(" ");
    kal42_put_hex(value);
    kal42_puts("\n");
    kal42_halt();
}

static void require(const char *step, enum os_status st)
{
    if (st != OS_OK)
        fail(step, st);
}

/* One line «H10DN per.<step> <what> st=<status>». */
static void report(const char *what, enum os_status st)
{
    kal42_puts("H10DN per.");
    kal42_put_dec(steps);
    kal42_puts(" ");
    kal42_puts(what);
    kal42_puts(" st=");
    kal42_puts(os_status_name(st));
    kal42_puts("\n");
}

static void raise_in(const char *what, uint32_t server)
{
    report(what, gen_interrupt_raise(server, client, 1));
}

static void clear_in(const char *what, uint32_t server)
{
    report(what, gen_interrupt_clear(server, client, 1));
}

static void step(void)
{
    steps++;
    switch (steps) {
    case 1:
        raise_in("raise.console", GEN_SERVER_CONSOLE);
        break;
    case 2:
        raise_in("raise.pipes", GEN_SERVER_PIPES);
        clear_in("clear.console", GEN_SERVER_CONSOLE);
        break;
    case 3:
        raise_in("raise.time", GEN_SERVER_TIME);
        clear_in("clear.pipes", GEN_SERVER_PIPES);
        break;
    case 4:
        clear_in("clear.time", GEN_SERVER_TIME);
        break;
    case 5:
        /* Unsubscribed before the writer exists: the next Ctrl+C of the
         * client (p6) can only come after the byte of p5. */
        report("break_subscribe.0", gen_text_break_subscribe(0));
        require("task.create_thread", gen_task_create_thread(client, H10DN_WRITER_TID, PRIO_NATIVE));
        require("task.start_thread", gen_task_start_thread(client, H10DN_WRITER_TID));
        report("writer", OS_OK);
        break;
    default:
        fail("step", steps);
    }
}

/* The notification of the key: takes the events and runs one step per key. */
static void on_break(void)
{
    uint32_t count = 0, session = 0xFFFFFFFFu, i;
    enum os_status st = gen_text_break_take(&count, &session);

    kal42_puts("H10DN per.take st=");
    kal42_puts(os_status_name(st));
    kal42_puts(" count=");
    kal42_put_dec(count);
    kal42_puts(" session=");
    kal42_put_dec(session);
    kal42_puts("\n");
    if (st != OS_OK)
        fail("break_take", st);
    keys += count;
    for (i = 0; i < count; i++)
        step();
}

/* The end of the client: the fault of thread 1 at H9CN_DIR_FALLO. */
static void on_fault(void)
{
    os_procid_t fproc = os_procid(0);
    os_vaddr_t addr = os_vaddr(0);
    uint64_t ip = 0;
    uint32_t ftid = 0, ftype = 0;

    require("task.fault_info", gen_task_fault_info(&fproc, &ftid, &ftype, &ip, &addr));
    if (os_procid_v(fproc) == 0)
        return;
    if (os_procid_v(fproc) != os_procid_v(client) || ftid != 1 || ftype != seL4_Fault_VMFault ||
        os_vaddr_v(addr) != H9CN_DIR_FALLO)
        fail("fault", (uint64_t)ftype << 32 | ftid);
    require("proc.terminate", gen_proc_terminate(client, REASON_FAULT, ftype));
    if (steps != H10DN_STEPS || keys != H10DN_STEPS)
        fail("steps", (uint64_t)keys << 32 | steps);
    kal42_puts("H10DN OK " OS2SEL4_CONFIG "\n");
}

void srv_notify(uint64_t bits)
{
    if (bits & KAL42_NOTIFY_BREAK)
        on_break();
    if (bits & KAL42_NOTIFY_FAULT)
        on_fault();
}

int main(void)
{
    static const char image[] = "h10dnc";
    os_handle_t h = os_handle(0);
    uint32_t created = 0;

    gen_task_ready();
    require("proc.create", gen_proc_create(KIND_NATIVE, image, sizeof image - 1, os_procid(0), &client));
    require("vmctl.space_create", gen_vmctl_space_create(client, KIND_NATIVE));
    require("vmctl.window_create", gen_vmctl_window_create(client, 1, &created));
    if (created != 1)
        fail("created", created);
    require("objects.install", gen_objects_install(client, H10DN_HANDLE_CONSOLE, GEN_SERVER_CONSOLE,
                                                   os_objid(OBJ_CONSOLE), RIGHTS, 0, &h));
    report("break_subscribe.1", gen_text_break_subscribe(1));
    require("task.create_thread", gen_task_create_thread(client, 1, PRIO_NATIVE));
    require("task.start_thread", gen_task_start_thread(client, 1));
    srv_loop(0, 0);
}
