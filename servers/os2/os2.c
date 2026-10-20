/*
 * OS/2 server of production (Spec S6b, R6; D-147 to D-157). Personality of
 * the OS/2 processes as a facade over the core services of S8: it loads the
 * programs of the startup list of servers.toml and their DLLs from the bootfs
 * with lib/os2exec, serves os2proc, os2mem and os2sys and ends every process
 * with the neutral sequence of D-133.
 *
 * After task.ready it runs the startup list in series (D-147): os2_exec,
 * serving its endpoint until the process ends, then the next entry. A load
 * failure is logged and does not stop the list. When the list ends the
 * server keeps serving its endpoint, idle.
 *
 * COM2 log lines (fixed format, read by the tests):
 *   os2: exec <NAME> pid=<n> hmod=<n>
 *   os2: fin pid=<n> motivo=exit codigo=<c>
 *   os2: fin pid=<n> motivo=excepcion tipo=<k> eip=<x> modulo=<M> offset=<x>
 *   os2: fin pid=<n> motivo=init codigo=295 modulo=<M>
 *   os2: carga <NAME> falla <status> <detail>
 *   os2: arranque terminado
 * With OS2_ESTADISTICAS (S6b test image only), after every end also
 *   os2: estadisticas vmctl=<free>,<used>,<spaces> objetos=<used>,<procs>
 *        consola=<refs> tareas=<free>,<tasks> piso=<x>
 *
 * Startup protocol (D-150): the startup block is untrusted memory; the server
 * never reads it and validates start_fail and start_done with its own copy
 * (lib/os2exec). Any other use ends the process with tipo=6.
 */

#include <sel4/sel4.h>

#include "arranque.h"
#include "gen_boot_table.h"
#include "gen_console_client.h"
#include "gen_cspace.h"
#include "gen_errors.h"
#include "gen_objects_client.h"
#include "gen_os2mem_demux.h"
#include "gen_os2proc_demux.h"
#include "gen_os2sys_demux.h"
#include "gen_task_client.h"
#include "gen_vmctl_client.h"
#include "os2exec.h"
#include "os2mem.h"
#include "os2sel4_boot.h"
#include "servicios.h"
#include "srvloop.h"
#include "transport_sel4.h"

#define PRIO_HILOS 100u            /* OS/2 threads (the monitor), below the servers */
#define IMAGEN "monitor"           /* ELF of the OS/2 tasks in the CPIO (D-11) */
#define ERROR_INIT_ROUTINE_FAILED 295u   /* Control Program API, p. 14 */

/* Kinds of exception logged with motivo=excepcion (os2proc.exception, D-89). */
#define TIPO_INTERNO 5u            /* internal error (D-92), also a fault of the monitor */
#define TIPO_PROTOCOLO 6u          /* startup protocol violated (D-150) */

/* Services of the personality (idl/os2/). */
#define SRV_OS2SYS 2u
#define SRV_OS2PROC 3u
#define SRV_OS2MEM 11u

static struct os2exec x;

/* End of a process decided while serving a request, run after the reply. */
static struct fin {
    struct os2exec_proc *p;
    enum { FIN_EXIT, FIN_EXCEPCION, FIN_INIT } motivo;
    uint32_t codigo;           /* exit code or kind of exception */
    uint32_t eip;
    int mod;                   /* registry index of the module, or -1 */
    uint32_t off;
} fin;

/* --- Logs ----------------------------------------------------------------------------- */

static void puts_n(const char *s, size_t n)
{
    size_t i;

    for (i = 0; i < n; i++)
        seL4_DebugPutChar(s[i]);
}

static void nombre_modulo(int mod)
{
    const char *n;
    size_t l;

    if (mod < 0) {
        os2sel4_puts("-");
        return;
    }
    os2exec_nombre_corto(&x.mod[mod], &n, &l);
    puts_n(n, l);
}

static uint32_t pid_de(const struct os2exec_proc *p)
{
    return os_procid_index(p->proc);
}

/* --- Termination (D-133, D-155) ------------------------------------------------------- */

#ifdef OS2_ESTADISTICAS
/* Counters of the core services, for the leak checks of test-s6b.sh. */
static void estadisticas(void)
{
    uint64_t libres = 0, usados = 0;
    uint32_t espacios = 0, handles = 0, tablas = 0, refs = 0, tareas = 0;
    os_size_t ut = os_size(0);

    gen_vmctl_stats(&libres, &usados, &espacios);
    gen_objects_stats(&handles, &tablas);
    gen_console_stats(&refs);
    gen_task_stats(&ut, &tareas);
    os2sel4_puts("os2: estadisticas vmctl=");
    os2sel4_put_dec(libres);
    os2sel4_puts(",");
    os2sel4_put_dec(usados);
    os2sel4_puts(",");
    os2sel4_put_dec(espacios);
    os2sel4_puts(" objetos=");
    os2sel4_put_dec(handles);
    os2sel4_puts(",");
    os2sel4_put_dec(tablas);
    os2sel4_puts(" consola=");
    os2sel4_put_dec(refs);
    os2sel4_puts(" tareas=");
    os2sel4_put_dec(os_size_v(ut));
    os2sel4_puts(",");
    os2sel4_put_dec(tareas);
    os2sel4_puts(" piso=");
    os2sel4_put_hex(x.global.piso);
    os2sel4_puts("\n");
}
#endif

/* Logs the reason of fin and ends its process. */
static void terminar(void)
{
    struct os2exec_proc *p = fin.p;
    enum os_status st;

    os2sel4_puts("os2: fin pid=");
    os2sel4_put_dec(pid_de(p));
    switch (fin.motivo) {
    case FIN_EXIT:
        os2sel4_puts(" motivo=exit codigo=");
        os2sel4_put_dec(fin.codigo);
        break;
    case FIN_EXCEPCION:
        os2sel4_puts(" motivo=excepcion tipo=");
        os2sel4_put_dec(fin.codigo);
        os2sel4_puts(" eip=");
        os2sel4_put_hex(fin.eip);
        os2sel4_puts(" modulo=");
        nombre_modulo(fin.mod);
        os2sel4_puts(" offset=");
        os2sel4_put_hex(fin.off);
        break;
    case FIN_INIT:
        os2sel4_puts(" motivo=init codigo=");
        os2sel4_put_dec(ERROR_INIT_ROUTINE_FAILED);
        os2sel4_puts(" modulo=");
        nombre_modulo(fin.mod);
        break;
    }
    os2sel4_puts("\n");
    fin.p = 0;
    if ((st = os2exec_terminar(&x, p)) != OS_OK) {
        os2sel4_puts("os2: terminación incompleta ");
        os2sel4_puts(os_status_name(st));
        os2sel4_puts("\n");
    }
#ifdef OS2_ESTADISTICAS
    estadisticas();
#endif
}

/* Schedules the end of p, unless one is already scheduled. */
static void fin_exit(struct os2exec_proc *p, uint32_t codigo)
{
    if (fin.p != 0)
        return;
    fin = (struct fin){ p, FIN_EXIT, codigo, 0, -1, 0 };
}

static void fin_excepcion(struct os2exec_proc *p, uint32_t tipo, uint32_t eip, int buscar)
{
    uint32_t mod = 0, off = 0;

    if (fin.p != 0)
        return;
    fin = (struct fin){ p, FIN_EXCEPCION, tipo, eip, -1, 0 };
    /* Module and offset from the registry (D-90). */
    if (buscar && os2exec_buscar_dir(&x, p, eip, &mod, &off)) {
        fin.mod = (int)mod;
        fin.off = off;
    }
}

/* --- os2proc (D-155) ---------------------------------------------------------------- */

/* Process of an OS/2 thread, or 0. */
static struct os2exec_proc *proceso(const struct gen_caller *c)
{
    return c->kind == GEN_KIND_OS2 ? os2exec_proc_de(&x, c->pid) : 0;
}

void os2proc_exit(const struct gen_caller *caller, uint32_t action, uint32_t result)
{
    struct os2exec_proc *p = proceso(caller);

    /* EXIT_PROCESS, or EXIT_THREAD of thread 1, the only one: both end the process. */
    (void)action;
    if (p != 0)
        fin_exit(p, result);
}

uint32_t os2proc_thread_start(const struct gen_caller *caller, uint32_t *eip, uint32_t *esp, uint32_t *tib)
{
    struct os2exec_proc *p = proceso(caller);

    if (p == 0)
        return ERROR_INVALID_FUNCTION;
    if (os2exec_thread_start(p, caller->tid, eip, esp, tib) != OS_OK) {
        fin_excepcion(p, TIPO_PROTOCOLO, 0, 0);
        return ERROR_INVALID_FUNCTION;
    }
    return 0;
}

uint32_t os2proc_exception(const struct gen_caller *caller, uint32_t kind, uint32_t vector, uint32_t error,
                           uint32_t eip, uint32_t addr, uint32_t eax, uint32_t ebx, uint32_t esp)
{
    struct os2exec_proc *p = proceso(caller);

    (void)vector;
    (void)error;
    (void)addr;
    (void)eax;
    (void)ebx;
    (void)esp;
    if (p != 0)
        fin_excepcion(p, kind, eip, 1);
    return 0;
}

/* DosResetBuffer(0xFFFF): the console keeps no buffer. */
uint32_t os2proc_flush_all(const struct gen_caller *caller)
{
    (void)caller;
    return 0;
}

void os2proc_start_fail(const struct gen_caller *caller, uint32_t hmod, uint32_t eax)
{
    struct os2exec_proc *p = proceso(caller);
    uint32_t mod = 0;

    (void)eax;
    if (p == 0)
        return;
    if (os2exec_start_fail(&x, p, hmod, &mod) != OS_OK) {
        fin_excepcion(p, TIPO_PROTOCOLO, 0, 0);
        return;
    }
    if (fin.p == 0)
        fin = (struct fin){ p, FIN_INIT, ERROR_INIT_ROUTINE_FAILED, 0, (int)mod, 0 };
}

uint32_t os2proc_start_done(const struct gen_caller *caller)
{
    struct os2exec_proc *p = proceso(caller);
    enum os_status st;

    if (p == 0)
        return 0;
    if ((st = os2exec_start_done(&x, p)) != OS_OK)
        fin_excepcion(p, st == OS_INVALID_ARGUMENT ? TIPO_PROTOCOLO : TIPO_INTERNO, 0, 0);
    return 0;
}

/* --- os2mem, over lib/os2mem with the global limit (D-157) ----------------------------- */

uint32_t os2mem_alloc(const struct gen_caller *caller, uint32_t size, uint32_t flags, uint32_t *addr)
{
    struct os2exec_proc *p = proceso(caller);

    if (p == 0)
        return ERROR_INVALID_PARAMETER;
    return os2mem_dos_alloc(&p->arena, &p->vm, size, flags, addr);
}

uint32_t os2mem_free(const struct gen_caller *caller, uint32_t addr)
{
    struct os2exec_proc *p = proceso(caller);

    if (p == 0)
        return ERROR_INVALID_ADDRESS;
    return os2mem_dos_free(&p->arena, &p->vm, addr);
}

/* --- os2sys (D-153) ------------------------------------------------------------------- */

static void poner32(uint8_t *d, uint32_t v)
{
    d[0] = (uint8_t)v;
    d[1] = (uint8_t)(v >> 8);
    d[2] = (uint8_t)(v >> 16);
    d[3] = (uint8_t)(v >> 24);
}

/* [437, 437, 850]: code page of the process, first and second prepared. Only
 * whole ULONG entries are written; pcCP receives the bytes written (D-167). */
uint32_t os2sys_query_cp(const struct gen_caller *caller, uint8_t *cps, uint32_t cps_cap, uint32_t *cps_len,
                         uint32_t *len)
{
    static const uint32_t lista[3] = { 437, 437, 850 };
    uint8_t b[sizeof lista];
    uint32_t i, n = (cps_cap < sizeof b ? cps_cap : (uint32_t)sizeof b) & ~3u;

    (void)caller;
    for (i = 0; i < 3; i++)
        poner32(b + 4 * i, lista[i]);
    for (i = 0; i < n; i++)
        cps[i] = b[i];
    *cps_len = n;
    *len = n;
    /* A short buffer receives the whole entries that fit (D-167). */
    return n < sizeof b ? ERROR_CPLIST_TOO_SMALL : 0;
}

static uint32_t a32(uint64_t v)
{
    return v > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)v;
}

/* Value of index i (Control Program API, pp. 110-112; table of Spec S6b; observed
 * values and os2sel4-specific deviations, D-170 and docs/fuentes.md). */
static uint32_t sysinfo(uint32_t i, struct os2exec_proc *p, uint64_t libres, uint64_t usados)
{
    uint32_t techo = ARENA_BASE, k;

    switch (i) {
    case 1: return 260;    /* MAX_PATH_LENGTH (observed) */
    case 2: return 16;     /* MAX_TEXT_SESSIONS (observed) */
    case 3: return 0;      /* MAX_PM_SESSIONS (os2sel4-specific: no PM) */
    case 4: return 0;      /* MAX_VDM_SESSIONS (os2sel4-specific: no VDM) */
    case 5: return 3;      /* BOOT_DRIVE: C: (observed) */
    case 6: return 1;      /* DYN_PRI_VARIATION (observed) */
    case 7: return 1;      /* MAX_WAIT (observed) */
    case 8: return 32;     /* MIN_SLICE (observed) */
    case 9: return 32;     /* MAX_SLICE (observed) */
    case 10: return 4096;  /* PAGE_SIZE */
    case 11: return 20;    /* VERSION_MAJOR (observed; D-178) */
    case 12: return 45;    /* VERSION_MINOR: 20.45, level 4.5 (observed; D-178) */
    case 13: return 0;     /* undocumented (S0) */
    case 14: return 0;     /* MS_COUNT: no time service yet (S0) */
    case 15: return 0;     /* TIME_LOW: no civil clock (S0) */
    case 16: return 0;     /* TIME_HIGH (S0) */
    case 17: return a32((libres + usados) * 4096u);   /* TOTPHYSMEM: memory pool */
    case 18: return 0;     /* TOTRESMEM */
    case 19: return a32(libres * 4096u);              /* TOTAVAILMEM: free in the pool */
    case 20: return p != 0 ? arena_mayor_hueco(&p->arena) : 0;   /* MAXPRMEM */
    case 21:               /* MAXSHMEM: room of the shared arena down to the live processes */
        for (k = 0; k < OS2EXEC_MAX_PROCS; k++) {
            if (x.procs[k].vivo && arena_techo(&x.procs[k].arena) > techo)
                techo = arena_techo(&x.procs[k].arena);
        }
        return x.global.piso > techo ? x.global.piso - techo : 0;
    case 22: return 310;   /* TIMER_INTERVAL (observed) */
    case 23: return 255;   /* MAX_COMP_LENGTH (observed) */
    case 24: return 1;     /* FOREGROUND_FS_SESSION (os2sel4-specific) */
    case 25: return p != 0 ? pid_de(p) : 0;           /* FOREGROUND_PROCESS: the caller */
    case 26: return 1;     /* NUMPROCESSORS */
    /* Level 4.5 (S6b amendment E12; D-179): os2sel4-specific values. */
    case 27: return 0;     /* MAXHPRMEM: no high memory yet (D-16) */
    case 28: return 0;     /* MAXHSHMEM */
    case 29: return OS2EXEC_MAX_PROCS;   /* MAXPROCESSES: OS/2 processes at once */
    case 30: return 512;   /* VIRTUALADDRESSLIMIT (MB): the tiled region */
    case 31: return 0;     /* INT10ENABLED: no VDM */
    default: return 0;
    }
}

uint32_t os2sys_query_sysinfo(const struct gen_caller *caller, uint32_t first, uint32_t last, uint8_t *buf,
                              uint32_t buf_cap, uint32_t *buf_len)
{
    struct os2exec_proc *p = proceso(caller);
    uint64_t libres = 0, usados = 0;
    uint32_t espacios, i;

    *buf_len = 0;
    if (first < 1 || last > 31 || first > last)   /* QSV_MAX = 31 (level 4.5, D-179) */
        return ERROR_INVALID_PARAMETER;
    if ((last - first + 1) * 4 > buf_cap)
        return ERROR_BUFFER_OVERFLOW;
    if (gen_vmctl_stats(&libres, &usados, &espacios) != OS_OK)
        libres = usados = 0;
    for (i = first; i <= last; i++)
        poner32(buf + 4 * (i - first), sysinfo(i, p, libres, usados));
    *buf_len = (last - first + 1) * 4;
    return 0;
}

#ifdef GEN_CHECK_STATUS
void gen_status_undeclared(uint32_t label, uint32_t status)
{
    os2sel4_puts("os2: estado no declarado etiqueta=");
    os2sel4_put_hex(label);
    os2sel4_puts(" estado=");
    os2sel4_put_dec(status);
    os2sel4_puts("\n");
}
#endif

/* --- Endpoint ------------------------------------------------------------------------- */

static const struct srv_service servicios[] = {
    { SRV_OS2SYS, gen_os2sys_demux },
    { SRV_OS2PROC, gen_os2proc_demux },
    { SRV_OS2MEM, gen_os2mem_demux },
};
#define NSERVICIOS (sizeof servicios / sizeof servicios[0])

/*
 * Fault of a task notified by the root task (bound notification, D-25): a
 * fault of the monitor in the host. Its process ends with tipo=5.
 */
static void fallo_notificado(void)
{
    os_procid_t proc = os_procid(0);
    os_vaddr_t dir = os_vaddr(0);
    uint32_t tid = 0, tipo = 0, k;
    uint64_t ip = 0;

    if (gen_task_fault_info(&proc, &tid, &tipo, &ip, &dir) != OS_OK)
        return;
    for (k = 0; k < OS2EXEC_MAX_PROCS; k++) {
        if (x.procs[k].vivo && os_procid_v(x.procs[k].proc) == os_procid_v(proc))
            fin_excepcion(&x.procs[k], TIPO_INTERNO, (uint32_t)ip, 0);
    }
}

/* Serves the endpoint until p ends. */
static void atender(struct os2exec_proc *p)
{
    while (p->vivo) {
        seL4_Word badge;
        seL4_MessageInfo_t info = seL4_Recv(GEN_SLOT_ENDPOINT, &badge);
        uint32_t kind = OS2SEL4_BADGE_KIND(badge);
        struct gen_caller caller;
        struct gen_msg req, rep;
        unsigned i;
        int r = GEN_DEMUX_REPLY;

        if (kind == 0) {
            if (badge & OS2SEL4_NOTIFY_FAULT)
                fallo_notificado();
        } else if (kind != GEN_KIND_FAULT) {
            caller.kind = kind;
            caller.pid = OS2SEL4_BADGE_PID(badge);
            caller.tid = OS2SEL4_BADGE_TID(badge);
            transport_decode(info, &req);
            rep.label = req.label;
            rep.nwords = 0;
            rep.nsegs = 0;
            for (i = 0; i < NSERVICIOS; i++) {
                if (servicios[i].id == req.label >> 8)
                    r = servicios[i].demux(&caller, &req, &rep);
            }
            if (r == GEN_DEMUX_REPLY)
                seL4_Reply(transport_encode(&rep));
        }
        /* The end runs after the reply (D-133). */
        if (fin.p != 0)
            terminar();
    }
}

/* os2_exec(ruta, args, entorno) of D-147: without arguments in the milestone 4. */
static void os2_exec(const char *ruta)
{
    static const struct os2exec_config config = { IMAGEN, sizeof IMAGEN - 1, PRIO_HILOS, gen_startup_env };
    struct os2exec_error e;
    struct os2exec_proc *p = 0;
    size_t len = 0;
    enum os_status st;

    while (ruta[len] != 0)
        len++;
    st = os2exec_crear(&x, &config, ruta, len, &p, &e);
    if (st != OS_OK) {
        os2sel4_puts("os2: carga ");
        os2sel4_puts(ruta);
        os2sel4_puts(" falla ");
        os2sel4_puts(os_status_name(st));
        if (e.detalle != 0) {
            os2sel4_puts(" ");
            os2sel4_puts(e.detalle);
        }
        if (e.modulo[0] != 0) {
            os2sel4_puts(" ");
            os2sel4_puts(e.modulo);
        }
        os2sel4_puts(" ");
        os2sel4_put_dec(e.valor);
        os2sel4_puts("\n");
#ifdef OS2_ESTADISTICAS
        estadisticas();
#endif
        return;
    }
    os2sel4_puts("os2: exec ");
    os2sel4_puts(ruta);
    os2sel4_puts(" pid=");
    os2sel4_put_dec(pid_de(p));
    os2sel4_puts(" hmod=");
    os2sel4_put_dec(os2exec_hmod(p->inst[0].mod));
    os2sel4_puts("\n");
    atender(p);
}

int main(void)
{
    unsigned i;

    os2exec_init(&x, &os2exec_ops_sel4);
    gen_task_ready();
    for (i = 0; i < GEN_STARTUP_N; i++)
        os2_exec(gen_startup[i]);
    os2sel4_puts("os2: arranque terminado\n");
    srv_loop(servicios, NSERVICIOS);
}
