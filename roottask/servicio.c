/*
 * Servicio task (Spec S3, R6) y fallos (R7) de la root task. Las operaciones
 * las llama el demultiplexor generado (servers/root/gen_task_demux.c); este
 * archivo no conoce el formato de los mensajes.
 */

#include <sel4/sel4.h>

#include "alloc.h"
#include "gen_errors.h"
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

/* Proceso de la personalidad (no uno de arranque). */
static struct tarea *proceso(uint32_t pid)
{
    struct tarea *t = tarea_de_pid(pid);

    return t != NULL && !t->duena_root ? t : NULL;
}

/* --- Operaciones ------------------------------------------------------------------ */

uint32_t task_ready(const struct gen_caller *caller)
{
    if (!es_servidor(caller))
        return ERROR_ACCESS_DENIED;
    if (esperando == 0 || caller->pid != esperando || listo)
        return ERROR_INVALID_PARAMETER;
    listo = 1;
    return 0;
}

uint32_t task_create(const struct gen_caller *caller, uint32_t kind, const uint8_t *image, uint32_t image_len,
                     uint32_t *pid)
{
    if (!es_personalidad(caller))
        return ERROR_ACCESS_DENIED;
    if (kind != GEN_KIND_OS2 && kind != GEN_KIND_NATIVE)
        return ERROR_INVALID_PARAMETER;
#ifndef CONFIG_VTX
    if (kind == GEN_KIND_OS2)
        return ERROR_INVALID_PARAMETER;   /* configuración A: sin VT-x */
#endif
    return proceso_crear(kind, 0, (const char *)image, image_len, pid);
}

uint32_t task_create_thread(const struct gen_caller *caller, uint32_t pid, uint32_t tid, uint32_t prio)
{
    struct tarea *t;

    if (!es_personalidad(caller))
        return ERROR_ACCESS_DENIED;
    t = proceso(pid);
    if (t == NULL || tid == 0 || tid >= GEN_MAX_THREADS || t->hilos[tid].creado)
        return ERROR_INVALID_PARAMETER;
    if (prio == 0 || prio > personalidad()->priority)
        return ERROR_INVALID_PARAMETER;
    return hilo_crear(t, tid, prio);
}

uint32_t task_start_thread(const struct gen_caller *caller, uint32_t pid, uint32_t tid)
{
    struct tarea *t;

    if (!es_personalidad(caller))
        return ERROR_ACCESS_DENIED;
    t = proceso(pid);
    if (t == NULL || tid == 0 || tid >= GEN_MAX_THREADS || !t->hilos[tid].creado || t->quieta)
        return ERROR_INVALID_PARAMETER;
    return hilo_arrancar(t, tid);
}

uint32_t task_quiesce(const struct gen_caller *caller, uint32_t pid)
{
    struct tarea *t;

    if (!es_personalidad(caller))
        return ERROR_ACCESS_DENIED;
    t = proceso(pid);
    if (t == NULL)
        return ERROR_INVALID_PARAMETER;
    tarea_quiesce(t);
    return 0;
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

uint32_t task_destroy(const struct gen_caller *caller, uint32_t pid)
{
    struct tarea *t;

    if (!es_personalidad(caller))
        return ERROR_ACCESS_DENIED;
    t = proceso(pid);
    if (t == NULL || !t->quieta)
        return ERROR_INVALID_PARAMETER;
    cola_quitar(pid);
    tarea_destruir(t);
    return 0;
}

uint32_t task_fault_info(const struct gen_caller *caller, uint32_t *pid, uint32_t *tid, uint32_t *type,
                         uint32_t *ip_lo, uint32_t *ip_hi, uint32_t *addr_lo, uint32_t *addr_hi)
{
    struct fallo *f;

    if (!es_personalidad(caller))
        return ERROR_ACCESS_DENIED;
    if (cola_n == 0) {
        *pid = 0;
        return 0;
    }
    f = &cola[cola_ini];
    cola_ini = (cola_ini + 1) % GEN_MAX_TASKS;
    cola_n--;
    *pid = f->pid;
    *tid = f->tid;
    *type = f->tipo;
    *ip_lo = (uint32_t)f->ip;
    *ip_hi = (uint32_t)(f->ip >> 32);
    *addr_lo = (uint32_t)f->dir;
    *addr_hi = (uint32_t)(f->dir >> 32);
    return 0;
}

uint32_t task_stats(const struct gen_caller *caller, uint32_t *free_lo, uint32_t *free_hi, uint32_t *tasks)
{
    uint64_t libres;

    if (!es_servidor(caller))
        return ERROR_ACCESS_DENIED;
    libres = ut_free_bytes();
    *free_lo = (uint32_t)libres;
    *free_hi = (uint32_t)(libres >> 32);
    *tasks = tareas_vivas();
    return 0;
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
