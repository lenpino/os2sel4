/*
 * Process server (Spec S9; D-112, D-197 to D-201). Binds the state machine of
 * procesos.c to the generated code: the proc service (servers/proc/
 * gen_proc_demux.c), the task clients of the root task, proclife of the
 * participants and the bank of deferred replies of lib/srvloop.
 *
 * R4a: proc boots in every image and serves proc, but nobody calls it yet;
 * task.create does not take the owner until R4b, which also moves the boot
 * processes and the fault notices here.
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

static enum os_status op_task_create(void *ctx, uint32_t kind, const uint8_t *image, uint32_t len, uint32_t owner,
                                     os_procid_t *proc)
{
    (void)ctx;
    (void)owner;   /* task.create takes the owner in R4b */
    return gen_task_create(kind, image, len, proc);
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
    return gen_task_quiesce(proc);
}

static enum os_status op_task_destroy(void *ctx, os_procid_t proc)
{
    (void)ctx;
    return gen_task_destroy(proc);
}

static enum os_status op_proclife_exit(void *ctx, uint32_t server, os_procid_t proc)
{
    (void)ctx;
    return gen_proclife_exit(server, proc);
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
    (void)server;   /* the notification caps of the owners arrive in R4b */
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

enum os_status proc_create(const struct gen_caller *caller, uint32_t kind, const uint8_t *image, uint32_t image_len,
                           os_procid_t parent, os_procid_t *proc)
{
    return procs_create(&procs, caller, kind, image, image_len, parent, proc);
}

enum os_status proc_terminate(const struct gen_caller *caller, os_procid_t proc, uint32_t reason, uint32_t code)
{
    return procs_terminate(&procs, caller, proc, reason, code);
}

void proc_exit(const struct gen_caller *caller, uint32_t code)
{
    procs_exit(&procs, caller, code);
}

enum os_status proc_wait(const struct gen_caller *caller, os_procid_t child, uint32_t *reason, uint32_t *code)
{
    enum os_status st;

    actual = caller;
    st = procs_wait(&procs, caller, child, reason, code);
    actual = 0;
    return st;
}

enum os_status proc_query(const struct gen_caller *caller, os_procid_t proc, uint32_t *state, os_procid_t *parent,
                          uint32_t *reason, uint32_t *code)
{
    return procs_query(&procs, caller, proc, state, parent, reason, code);
}

enum os_status proc_cancel(const struct gen_caller *caller, os_procid_t proc, uint32_t tid)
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
