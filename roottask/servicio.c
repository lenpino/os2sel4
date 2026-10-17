/*
 * Servicio task (Spec S3, R6; enmienda S8: estados neutros y procid, D-128 y
 * D-132) y fallos (R7) de la root task. Las operaciones las llama el
 * demultiplexor generado (servers/root/gen_task_demux.c); este archivo no
 * conoce el formato de los mensajes.
 */

#include <sel4/sel4.h>

#include "alloc.h"
#include "gen_task_demux.h"
#include "os2sel4_boot.h"
#include "servicio.h"
#include "tareas.h"
#include "transport_sel4.h"

/* Servidor cuyo task.ready se espera (0: fuera del arranque). */
static uint32_t esperando;
static int listo;

/* Cola de fallos pendientes: a lo sumo uno por tarea (D-58). */
static struct fallo {
    uint32_t pid, tid, tipo;
    uint64_t ip, dir;
} cola[GEN_MAX_TASKS];
static unsigned cola_ini, cola_n;

/* Notificación de la personalidad con el bit OS2SEL4_NOTIFY_FAULT. */
static seL4_CPtr aviso_fallo;

/* --- Permisos ------------------------------------------------------------------- */

/* Servidor: badge de tipo servidor con su id y tid 0 (D-55). */
static int es_servidor(const struct gen_caller *c)
{
    return c->kind == GEN_KIND_SERVER && c->tid == 0 && servidor_por_id(c->pid) != NULL;
}

/* Configuración del servidor con personality (existe aunque aún no arranque). */
static const struct gen_boot_server *personalidad(void)
{
    unsigned i;

    for (i = 0; i < GEN_BOOT_NSERVERS; i++) {
        if (gen_boot_servers[i].personality)
            return &gen_boot_servers[i];
    }
    return NULL;
}

static int es_personalidad(const struct gen_caller *c)
{
    const struct gen_boot_server *p = personalidad();

    return es_servidor(c) && p != NULL && p->id == c->pid;
}

/*
 * Proceso de la personalidad (no uno de arranque) con el índice y la
 * generación de proc (D-132), o NULL: NOT_FOUND.
 */
static struct tarea *proceso(os_procid_t proc)
{
    uint32_t pid = os_procid_index(proc);
    struct tarea *t = tarea_de_pid(pid);

    if (t == NULL || t->duena_root || os_procid_gen(proc) != tarea_generacion(pid) ||
        (os_procid_v(proc) >> 24 & 0xFFu) != 0)
        return NULL;
    return t;
}

/* --- Operaciones ------------------------------------------------------------------ */

#ifdef GEN_CHECK_STATUS
/*
 * El demultiplexor de task la llama si una operación devuelve un estado que
 * no declara en idl/core/task.toml (D-128; decisión 21 de S8). Los scripts
 * de prueba tratan «S3 FALLA» como fallo.
 */
void gen_status_undeclared(uint32_t label, uint32_t status)
{
    os2sel4_puts("S3 FALLA task: estado no declarado etiqueta=");
    os2sel4_put_hex(label);
    os2sel4_puts(" estado=");
    os2sel4_put_dec(status);
    os2sel4_puts("\n");
}
#endif

enum os_status task_ready(const struct gen_caller *caller)
{
    if (!es_servidor(caller))
        return OS_ACCESS_DENIED;
    if (esperando == 0 || caller->pid != esperando || listo)
        return OS_INVALID_ARGUMENT;
    listo = 1;
    return OS_OK;
}

enum os_status task_create(const struct gen_caller *caller, uint32_t kind, const uint8_t *image, uint32_t image_len,
                           os_procid_t *proc)
{
    uint32_t pid = 0;
    enum os_status st;

    if (!es_personalidad(caller))
        return OS_ACCESS_DENIED;
    if (kind != GEN_KIND_OS2 && kind != GEN_KIND_NATIVE)
        return OS_INVALID_ARGUMENT;
#ifndef CONFIG_VTX
    if (kind == GEN_KIND_OS2)
        return OS_NOT_SUPPORTED;   /* configuración A: sin VT-x */
#endif
    st = proceso_crear(kind, 0, (const char *)image, image_len, &pid);
    if (st == OS_OK)
        *proc = os_procid_make(pid, tarea_generacion(pid));
    return st;
}

enum os_status task_create_thread(const struct gen_caller *caller, os_procid_t proc, uint32_t tid, uint32_t prio)
{
    struct tarea *t;

    if (!es_personalidad(caller))
        return OS_ACCESS_DENIED;
    t = proceso(proc);
    if (t == NULL)
        return OS_NOT_FOUND;
    if (tid == 0 || prio == 0 || prio > personalidad()->priority)
        return OS_INVALID_ARGUMENT;
    return hilo_crear(t, tid, prio);
}

enum os_status task_start_thread(const struct gen_caller *caller, os_procid_t proc, uint32_t tid)
{
    struct tarea *t;

    if (!es_personalidad(caller))
        return OS_ACCESS_DENIED;
    t = proceso(proc);
    if (t == NULL)
        return OS_NOT_FOUND;
    if (tid == 0 || tid >= GEN_MAX_THREADS || !t->hilos[tid].creado || t->quieta)
        return OS_INVALID_ARGUMENT;
    return hilo_arrancar(t, tid);
}

enum os_status task_quiesce(const struct gen_caller *caller, os_procid_t proc)
{
    struct tarea *t;

    if (!es_personalidad(caller))
        return OS_ACCESS_DENIED;
    t = proceso(proc);
    if (t == NULL)
        return OS_NOT_FOUND;
    tarea_quiesce(t);
    return OS_OK;
}

/* Quita de la cola el fallo pendiente de pid, si lo hay. */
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

enum os_status task_destroy(const struct gen_caller *caller, os_procid_t proc)
{
    struct tarea *t;

    if (!es_personalidad(caller))
        return OS_ACCESS_DENIED;
    t = proceso(proc);
    if (t == NULL)
        return OS_NOT_FOUND;
    if (!t->quieta)
        return OS_INVALID_ARGUMENT;
    cola_quitar(t->pid);
    tarea_destruir(t);
    return OS_OK;
}

enum os_status task_fault_info(const struct gen_caller *caller, os_procid_t *proc, uint32_t *tid, uint32_t *type,
                               uint64_t *ip, os_vaddr_t *addr)
{
    struct fallo *f;

    if (!es_personalidad(caller))
        return OS_ACCESS_DENIED;
    if (cola_n == 0) {
        *proc = os_procid(0);
        return OS_OK;
    }
    f = &cola[cola_ini];
    cola_ini = (cola_ini + 1) % GEN_MAX_TASKS;
    cola_n--;
    *proc = os_procid_make(f->pid, tarea_generacion(f->pid));
    *tid = f->tid;
    *type = f->tipo;
    *ip = f->ip;
    *addr = os_vaddr(f->dir);
    return OS_OK;
}

enum os_status task_stats(const struct gen_caller *caller, os_size_t *free, uint32_t *tasks)
{
    if (!es_servidor(caller))
        return OS_ACCESS_DENIED;
    *free = os_size(ut_free_bytes());
    *tasks = tareas_vivas();
    return OS_OK;
}

/* --- Fallos (R7) -------------------------------------------------------------------- */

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
    os2sel4_puts("S3 fallo pid=");
    os2sel4_put_dec(pid);
    os2sel4_puts(" tid=");
    os2sel4_put_dec(tid);
    os2sel4_puts(" tipo=");
    os2sel4_put_dec(tipo);
    os2sel4_puts(" ip=");
    os2sel4_put_hex(ip);
    os2sel4_puts(" dir=");
    os2sel4_put_hex(dir);
    os2sel4_puts("\n");
}

/* Registra el fallo del mensaje info con badge de tipo fallo. Nunca responde. */
static void fallo(seL4_MessageInfo_t info, seL4_Word badge)
{
    seL4_Fault_t f = seL4_getFault(info);
    uint32_t pid = OS2SEL4_BADGE_PID(badge), tid = OS2SEL4_BADGE_TID(badge);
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
        /* Solo los servidores tienen tid 0 (D-55): el sistema se detiene. */
        unsigned i;

        os2sel4_puts("S3 FALLO SERVIDOR ");
        for (i = 0; i < GEN_BOOT_NSERVERS; i++) {
            if (gen_boot_servers[i].id == pid)
                os2sel4_puts(gen_boot_servers[i].name);
        }
        os2sel4_puts("\n");
        detener();
    }
    t = tarea_de_pid(pid);
    if (t == NULL || t->con_fallo)
        return;   /* solo se registra */
    t->con_fallo = 1;
    tarea_suspender(t);
    if (t->duena_root) {
        tarea_quiesce(t);
        tarea_destruir(t);
        return;
    }
    cola[(cola_ini + cola_n) % GEN_MAX_TASKS] = (struct fallo){ pid, tid, tipo, ip, dir };
    cola_n++;
    if (aviso_fallo != 0)
        seL4_Signal(aviso_fallo);
}

/* --- Bucle ------------------------------------------------------------------------- */

int servicio_init(void)
{
    struct servidor *p = servidor_personalidad();

    if (p == NULL)
        return 0;
    aviso_fallo = slot_alloc();
    if (aviso_fallo == 0)
        return -1;
    return seL4_CNode_Mint(seL4_CapInitThreadCNode, aviso_fallo, ROOT_DEPTH, seL4_CapInitThreadCNode, p->ntfn,
                           ROOT_DEPTH, seL4_CapRights_new(0, 0, 0, 1), OS2SEL4_NOTIFY_FAULT) == seL4_NoError ? 0 : -1;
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
        kind = OS2SEL4_BADGE_KIND(badge);
        if (kind == GEN_KIND_FAULT) {
            fallo(info, badge);
        } else if (kind == 0) {
            os2sel4_puts("S3 root: mensaje sin badge ignorado\n");
        } else {
            caller.kind = kind;
            caller.pid = OS2SEL4_BADGE_PID(badge);
            caller.tid = OS2SEL4_BADGE_TID(badge);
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
