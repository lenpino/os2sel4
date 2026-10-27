/*
 * Process server (Spec S9; D-112, D-197 to D-201). Binds the state machine of
 * procesos.c to the generated code: the proc service (servers/proc/
 * gen_proc_demux.c), the task clients of the root task, proclife of the
 * participants and the bank of deferred replies of lib/srvloop.
 *
 * Bound notification (srv_notify): OS2SEL4_NOTIFY_BOOT when every server is
 * ready, to launch the boot_task entries (D-197), and OS2SEL4_NOTIFY_FAULT for
 * the faults of the processes owned by proc (task.fault_info). The notices
 * up to an owner server go through GEN_SLOT_NOTIFY_OWNER(id), which the root
 * task fills when it starts proc.
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_proc_demux.h"
#include "gen_proc_table.h"
#include "gen_proclife_client.h"
#include "gen_task_client.h"
#include "os2sel4_boot.h"
#include "procesos.h"
#include "srvloop.h"

static struct procs procs;
static const struct gen_caller *actual;   /* caller of the request in progress (wait) */

/* --- Services of the state machine -------------------------------------------------- */

/* A cleanup step that answers neither OK nor NOT_FOUND is logged (CLEANUP_PENDING). */
static enum os_status paso(const char *nombre, os_procid_t proc, enum os_status st)
{
    if (st != OS_OK && st != OS_NOT_FOUND) {
        os2sel4_puts("proc: ");
        os2sel4_puts(nombre);
        os2sel4_puts(" pid=");
        os2sel4_put_dec(os_procid_index(proc));
        os2sel4_puts(" falla ");
        os2sel4_puts(os_status_name(st));
        os2sel4_puts("\n");
    }
    return st;
}

static enum os_status op_task_create(void *ctx, uint32_t kind, const uint8_t *image, uint32_t len, uint32_t owner,
                                     os_procid_t *proc)
{
    (void)ctx;
    return gen_task_create(kind, image, len, owner, proc);
}

static enum os_status op_task_create_thread(void *ctx, os_procid_t proc, uint32_t tid, uint32_t prio)
{
    (void)ctx;
    return gen_task_create_thread(proc, tid, prio);
}

static enum os_status op_task_start_thread(void *ctx, os_procid_t proc, uint32_t tid)
{
    (void)ctx;
    return gen_task_start_thread(proc, tid);
}

static enum os_status op_task_quiesce(void *ctx, os_procid_t proc)
{
    (void)ctx;
    return paso("task.quiesce", proc, gen_task_quiesce(proc));
}

static enum os_status op_task_destroy(void *ctx, os_procid_t proc)
{
    (void)ctx;
    return paso("task.destroy", proc, gen_task_destroy(proc));
}

static enum os_status op_proclife_exit(void *ctx, uint32_t server, os_procid_t proc)
{
    (void)ctx;
    return paso(server == GEN_SERVER_MEMORY ? "proclife.exit memory" : "proclife.exit", proc,
                gen_proclife_exit(server, proc));
}

static gen_token_t op_wait_defer(void *ctx)
{
    (void)ctx;
    return gen_proc_wait_defer(actual);
}

static void op_wait_reply(void *ctx, gen_token_t token, enum os_status st, uint32_t reason, uint32_t code)
{
    (void)ctx;
    gen_proc_wait_reply(token, st, reason, code);
}

static void op_notify_owner(void *ctx, uint32_t server)
{
    (void)ctx;
    if (server < 16)
        seL4_Signal(GEN_SLOT_NOTIFY_OWNER(server));
}

static void op_log_end(void *ctx, os_procid_t proc, uint32_t reason, uint32_t code)
{
    (void)ctx;
    os2sel4_puts("proc: fin pid=");
    os2sel4_put_dec(os_procid_index(proc));
    os2sel4_puts(" motivo=");
    os2sel4_put_dec(reason);
    os2sel4_puts(" codigo=");
    os2sel4_put_dec(code);
    os2sel4_puts("\n");
}

static const struct procs_ops ops = {
    0, op_task_create, op_task_create_thread, op_task_start_thread, op_task_quiesce, op_task_destroy,
    op_proclife_exit, op_wait_defer, op_wait_reply, op_notify_owner, op_log_end,
};

/* --- proc service ----------------------------------------------------------------------- */

enum os_status kal42_ipc_proc_create(const struct gen_caller *caller, uint32_t kind, const uint8_t *image,
                                     uint32_t image_len, os_procid_t parent, os_procid_t *proc)
{
    return procs_create(&procs, caller, kind, image, image_len, parent, proc);
}

enum os_status kal42_ipc_proc_terminate(const struct gen_caller *caller, os_procid_t proc, uint32_t reason,
                                        uint32_t code)
{
    return procs_terminate(&procs, caller, proc, reason, code);
}

void kal42_ipc_proc_exit(const struct gen_caller *caller, uint32_t code)
{
    procs_exit(&procs, caller, code);
}

enum os_status kal42_ipc_proc_wait(const struct gen_caller *caller, os_procid_t child, uint32_t *reason, uint32_t *code)
{
    enum os_status st;

    actual = caller;
    st = procs_wait(&procs, caller, child, reason, code);
    actual = 0;
    return st;
}

enum os_status kal42_ipc_proc_query(const struct gen_caller *caller, os_procid_t proc, uint32_t *state,
                                    os_procid_t *parent, uint32_t *reason, uint32_t *code)
{
    return procs_query(&procs, caller, proc, state, parent, reason, code);
}

enum os_status kal42_ipc_proc_cancel(const struct gen_caller *caller, os_procid_t proc, uint32_t tid)
{
    return procs_cancel(&procs, caller, proc, tid);
}

#ifdef GEN_CHECK_STATUS
/* An undeclared status is a test failure (D-128). */
void gen_status_undeclared(uint32_t label, uint32_t status)
{
    os2sel4_puts("proc: estado no declarado etiqueta=");
    os2sel4_put_hex(label);
    os2sel4_puts(" estado=");
    os2sel4_put_dec(status);
    os2sel4_puts("\n");
}
#endif

/* --- Notifications ---------------------------------------------------------------------- */

static uint32_t largo(const char *s)
{
    uint32_t n = 0;

    while (s[n] != 0)
        n++;
    return n;
}

/* boot_task entries of servers.toml, in order (D-197). */
static void lanzar_arranque(void)
{
    const struct gen_proc_boot_task *bt;

    for (bt = gen_proc_boot_tasks; bt->name != 0; bt++) {
        os_procid_t proc = os_procid(0);
        enum os_status st = procs_boot(&procs, (const uint8_t *)bt->elf, largo(bt->elf), bt->priority, &proc);

        if (st != OS_OK) {
            os2sel4_puts("proc: arranque ");
            os2sel4_puts(bt->name);
            os2sel4_puts(" falla ");
            os2sel4_puts(os_status_name(st));
            os2sel4_puts("\n");
        }
    }
}

/* Pending faults of the processes owned by proc: they end with FAULT. */
static void fallas(void)
{
    for (;;) {
        os_procid_t proc = os_procid(0);
        os_vaddr_t dir = os_vaddr(0);
        uint32_t tid = 0, tipo = 0;
        uint64_t ip = 0;

        if (gen_task_fault_info(&proc, &tid, &tipo, &ip, &dir) != OS_OK || os_procid_v(proc) == 0)
            return;
        procs_fault(&procs, proc, tipo);
    }
}

void srv_notify(uint64_t bits)
{
    if (bits & OS2SEL4_NOTIFY_BOOT)
        lanzar_arranque();
    if (bits & OS2SEL4_NOTIFY_FAULT)
        fallas();
}

static const struct srv_service servicios[] = {
    { 12, gen_proc_demux },
};

int main(void)
{
    const struct procs_config config = {
        GEN_SERVER_PROC, GEN_SERVER_PERSONALITY, GEN_MAX_PROCS, gen_proclife_order, GEN_PROCLIFE_N,
    };

    procs_init(&procs, &ops, &config);
    srv_defer_init(GEN_DEFERRED_SLOTS_PROC);
    gen_task_ready();
    srv_loop(servicios, sizeof servicios / sizeof servicios[0]);
}
