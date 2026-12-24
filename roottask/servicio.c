/*
 * task service (Spec S3, R6; amendment S8: neutral statuses and procid, D-128
 * and D-132) and faults (R7) of the root task. The operations are called by
 * the generated demultiplexer (servers/root/gen_task_demux.c); this file does
 * not know the message format.
 */

#include <sel4/sel4.h>

#include "alloc.h"
#include "arch.h"
#include "gen_task_demux.h"
#include "kal42_boot.h"
#include "servicio.h"
#include "tareas.h"
#include "transport_sel4.h"

/* Server whose task.ready is awaited (0: outside boot). */
static uint32_t esperando;
static int listo;

/* Queue of pending faults: at most one per task (D-58), with the owner it is for. */
static struct fallo {
    uint32_t pid, tid, tipo, owner;
    uint64_t ip, dir;
} cola[GEN_MAX_TASKS];
static unsigned cola_ini, cola_n;

/*
 * Notification of every server with bit KAL42_NOTIFY_FAULT, by server id
 * (Spec S9: the fault goes to the owner of the process, D-58 and D-197), and
 * that of proc with KAL42_NOTIFY_BOOT.
 */
static seL4_CPtr aviso_fallo[16];
static seL4_CPtr aviso_arranque;

/* --- Permissions ------------------------------------------------------------------ */

/*
 * Since S9 the generated demultiplexer checks callers (D-201): only the
 * checks that depend on the process remain here.
 */

/* Server: server-kind badge with its id and tid 0 (D-55). */
static int es_servidor(const struct gen_caller *c)
{
    return c->kind == GEN_KIND_SERVER && c->tid == 0 && servidor_por_id(c->pid) != NULL;
}

/*
 * Process with the index and the generation of proc (D-132), whose owner is
 * the caller or which proc manages (Spec S9). OK, NOT_FOUND or ACCESS_DENIED.
 */
static enum os_status proceso(const struct gen_caller *c, os_procid_t proc, struct tarea **t)
{
    uint32_t pid = os_procid_index(proc);

    *t = tarea_de_pid(pid);
    if (*t == NULL || os_procid_gen(proc) != tarea_generacion(pid) || (os_procid_v(proc) >> 24 & 0xFFu) != 0)
        return OS_NOT_FOUND;
    if (c->pid != (*t)->owner && c->pid != GEN_SERVER_PROC)
        return OS_ACCESS_DENIED;
    return OS_OK;
}

/* --- Operations ------------------------------------------------------------------- */

#ifdef GEN_CHECK_STATUS
/*
 * The task demultiplexer calls it if an operation returns a status not
 * declared in idl/core/task.toml (D-128; S8 decision 21). The test scripts
 * treat «S3 FALLA» as a failure.
 */
void gen_status_undeclared(uint32_t label, uint32_t status)
{
    kal42_puts("S3 FALLA task: estado no declarado etiqueta=");
    kal42_put_hex(label);
    kal42_puts(" estado=");
    kal42_put_dec(status);
    kal42_puts("\n");
}
#endif

enum os_status kal42_ipc_task_ready(const struct gen_caller *caller)
{
    if (!es_servidor(caller))
        return OS_ACCESS_DENIED;
    if (esperando == 0 || caller->pid != esperando || listo)
        return OS_INVALID_ARGUMENT;
    listo = 1;
    return OS_OK;
}

/* owner: the server that receives the fault notices of the process (only proc calls create, D-197). */
enum os_status kal42_ipc_task_create(const struct gen_caller *caller, uint32_t kind, const uint8_t *image,
                                     uint32_t image_len, uint32_t owner, os_procid_t *proc)
{
    uint32_t pid = 0;
    enum os_status st;

    if (caller->pid != GEN_SERVER_PROC && owner != caller->pid)
        return OS_ACCESS_DENIED;
    if (servidor_por_id(owner) == NULL || owner >= 16)
        return OS_INVALID_ARGUMENT;
    if (kind != GEN_KIND_OS2 && kind != GEN_KIND_NATIVE)
        return OS_INVALID_ARGUMENT;
    if (kind == GEN_KIND_OS2 && !arch_guest_supported())
        return OS_NOT_SUPPORTED;   /* no guests (configuration A: no VT-x) */
    st = proceso_crear(kind, owner, (const char *)image, image_len, &pid);
    if (st == OS_OK)
        *proc = os_procid_make(pid, tarea_generacion(pid));
    return st;
}

/* The priority of a thread does not exceed that of the calling server. */
enum os_status kal42_ipc_task_create_thread(const struct gen_caller *caller, os_procid_t proc, uint32_t tid,
                                            uint32_t prio)
{
    struct tarea *t;
    enum os_status st = proceso(caller, proc, &t);

    if (st != OS_OK)
        return st;
    if (tid == 0 || prio == 0 || prio > servidor_por_id(caller->pid)->t.srv->priority)
        return OS_INVALID_ARGUMENT;
    return hilo_crear(t, tid, prio);
}

enum os_status kal42_ipc_task_start_thread(const struct gen_caller *caller, os_procid_t proc, uint32_t tid)
{
    struct tarea *t;
    enum os_status st = proceso(caller, proc, &t);

    if (st != OS_OK)
        return st;
    if (tid == 0 || tid >= GEN_MAX_THREADS || !t->hilos[tid].creado || t->hilos[tid].detenido || t->quieta)
        return OS_INVALID_ARGUMENT;
    return hilo_arrancar(t, tid);
}

/* Spec S10, R9 (D-208): the personality stops a thread of one of its processes for good. */
enum os_status kal42_ipc_task_stop_thread(const struct gen_caller *caller, os_procid_t proc, uint32_t tid)
{
    struct tarea *t;
    enum os_status st = proceso(caller, proc, &t);

    if (st != OS_OK)
        return st;
    return hilo_detener(t, tid);
}

/* Spec H10, H10d (D-348, 4): task.notify, the notification of a thread of one of its processes. */
enum os_status kal42_ipc_task_notify(const struct gen_caller *caller, os_procid_t proc, uint32_t tid)
{
    struct tarea *t;
    enum os_status st = proceso(caller, proc, &t);

    if (st != OS_OK)
        return st;
    return hilo_avisar(t, tid);
}

enum os_status kal42_ipc_task_quiesce(const struct gen_caller *caller, os_procid_t proc)
{
    struct tarea *t;
    enum os_status st = proceso(caller, proc, &t);

    if (st != OS_OK)
        return st;
    tarea_quiesce(t);
    return OS_OK;
}

/* Removes from the queue the pending fault of pid, if any. */
static void cola_quitar(uint32_t pid)
{
    unsigned i, j;

    for (i = 0; i < cola_n; i++) {
        if (cola[(cola_ini + i) % GEN_MAX_TASKS].pid != pid)
            continue;
        for (j = i; j + 1 < cola_n; j++)
            cola[(cola_ini + j) % GEN_MAX_TASKS] = cola[(cola_ini + j + 1) % GEN_MAX_TASKS];
        cola_n--;
        return;
    }
}

enum os_status kal42_ipc_task_destroy(const struct gen_caller *caller, os_procid_t proc)
{
    struct tarea *t;
    enum os_status st = proceso(caller, proc, &t);

    if (st != OS_OK)
        return st;
    if (!t->quieta)
        return OS_INVALID_ARGUMENT;
    cola_quitar(t->pid);
    tarea_destruir(t);
    return OS_OK;
}

/* The oldest pending fault of a process owned by the caller (Spec S9). */
enum os_status kal42_ipc_task_fault_info(const struct gen_caller *caller, os_procid_t *proc, uint32_t *tid,
                                         uint32_t *type, uint64_t *ip, os_vaddr_t *addr)
{
    struct fallo f;
    unsigned i;

    for (i = 0; i < cola_n; i++) {
        if (cola[(cola_ini + i) % GEN_MAX_TASKS].owner == caller->pid)
            break;
    }
    if (i == cola_n) {
        *proc = os_procid(0);
        return OS_OK;
    }
    f = cola[(cola_ini + i) % GEN_MAX_TASKS];
    cola_quitar(f.pid);
    *proc = os_procid_make(f.pid, tarea_generacion(f.pid));
    *tid = f.tid;
    *type = f.tipo;
    *ip = f.ip;
    *addr = os_vaddr(f.dir);
    return OS_OK;
}

enum os_status kal42_ipc_task_stats(const struct gen_caller *caller, os_size_t *free, uint32_t *tasks)
{
    (void)caller;
    *free = os_size(ut_free_bytes());
    *tasks = tareas_vivas();
    return OS_OK;
}

/* --- Faults (R7) -------------------------------------------------------------------- */

static void detener(void) __attribute__((noreturn));
static void detener(void)
{
#ifdef CONFIG_DEBUG_BUILD
    seL4_DebugHalt();
#endif
    for (;;)
        seL4_TCB_Suspend(seL4_CapInitThreadTCB);
}

static void imprimir_fallo(uint32_t pid, uint32_t tid, uint32_t tipo, uint64_t ip, uint64_t dir)
{
    kal42_puts("S3 fallo pid=");
    kal42_put_dec(pid);
    kal42_puts(" tid=");
    kal42_put_dec(tid);
    kal42_puts(" tipo=");
    kal42_put_dec(tipo);
    kal42_puts(" ip=");
    kal42_put_hex(ip);
    kal42_puts(" dir=");
    kal42_put_hex(dir);
    kal42_puts("\n");
}

/* Logs the fault of message info with a fault-kind badge. Never replies. */
static void fallo(seL4_MessageInfo_t info, seL4_Word badge)
{
    seL4_Fault_t f = seL4_getFault(info);
    uint32_t pid = KAL42_BADGE_PID(badge), tid = KAL42_BADGE_TID(badge);
    uint32_t tipo = (uint32_t)seL4_Fault_get_seL4_FaultType(f);
    uint64_t ip = 0, dir = 0;
    struct tarea *t;

    switch (tipo) {
    case seL4_Fault_VMFault:
        ip = seL4_Fault_VMFault_get_IP(f);
        dir = seL4_Fault_VMFault_get_Addr(f);
        break;
    case seL4_Fault_CapFault:
        ip = seL4_Fault_CapFault_get_IP(f);
        dir = seL4_Fault_CapFault_get_Addr(f);
        break;
    case seL4_Fault_UnknownSyscall:
        ip = seL4_Fault_UnknownSyscall_get_FaultIP(f);
        break;
    case seL4_Fault_UserException:
        ip = seL4_Fault_UserException_get_FaultIP(f);
        break;
    default:
        break;
    }
    imprimir_fallo(pid, tid, tipo, ip, dir);

    if (tid == 0) {
        /* Only servers have tid 0 (D-55): the system halts. */
        unsigned i;

        kal42_puts("S3 FALLO SERVIDOR ");
        for (i = 0; i < GEN_BOOT_NSERVERS; i++) {
            if (gen_boot_servers[i].id == pid)
                kal42_puts(gen_boot_servers[i].name);
        }
        kal42_puts("\n");
        detener();
    }
    t = tarea_de_pid(pid);
    if (t == NULL || t->con_fallo)
        return;   /* only logged */
    t->con_fallo = 1;
    tarea_suspender(t);
    cola[(cola_ini + cola_n) % GEN_MAX_TASKS] = (struct fallo){ pid, tid, tipo, t->owner, ip, dir };
    cola_n++;
    if (t->owner < 16 && aviso_fallo[t->owner] != 0)
        seL4_Signal(aviso_fallo[t->owner]);
}

/* --- Loop --------------------------------------------------------------------------- */

/* Copy of the notification of srv with badge bits, write only, in a new slot (0: error). */
static seL4_CPtr aviso(const struct servidor *srv, seL4_Word bits)
{
    seL4_CPtr s = slot_alloc();

    if (s == 0)
        return 0;
    if (seL4_CNode_Mint(seL4_CapInitThreadCNode, s, ROOT_DEPTH, seL4_CapInitThreadCNode, srv->ntfn, ROOT_DEPTH,
                        seL4_CapRights_new(0, 0, 0, 1), bits) != seL4_NoError) {
        slot_free(s);
        return 0;
    }
    return s;
}

int servicio_init(void)
{
    unsigned i;

    for (i = 0; i < GEN_BOOT_NSERVERS; i++) {
        uint32_t id = gen_boot_servers[i].id;

        if ((aviso_fallo[id] = aviso(&servidores[i], KAL42_NOTIFY_FAULT)) == 0)
            return -1;
        if (id == GEN_SERVER_PROC && (aviso_arranque = aviso(&servidores[i], KAL42_NOTIFY_BOOT)) == 0)
            return -1;
    }
    return 0;
}

void servicio_arranque_terminado(void)
{
    if (aviso_arranque != 0)
        seL4_Signal(aviso_arranque);
}

void servir(uint32_t esperar)
{
    seL4_MessageInfo_t info;
    seL4_Word badge;
    int responder = 0;
    struct gen_msg rep;

    esperando = esperar;
    listo = 0;
    for (;;) {
        struct gen_caller caller;
        struct gen_msg req;
        uint32_t kind;

        if (responder)
            info = seL4_ReplyRecv(root_ep, transport_encode(&rep), &badge);
        else
            info = seL4_Recv(root_ep, &badge);
        responder = 0;
        kind = KAL42_BADGE_KIND(badge);
        if (kind == GEN_KIND_FAULT) {
            fallo(info, badge);
        } else if (kind == 0) {
            kal42_puts("S3 root: mensaje sin badge ignorado\n");
        } else {
            caller.kind = kind;
            caller.pid = KAL42_BADGE_PID(badge);
            caller.tid = KAL42_BADGE_TID(badge);
            transport_decode(info, &req);
            responder = gen_task_demux(&caller, &req, &rep) == GEN_DEMUX_REPLY;
        }
        if (esperar != 0 && listo) {
            if (responder)
                seL4_Reply(transport_encode(&rep));
            esperando = 0;
            return;
        }
    }
}
