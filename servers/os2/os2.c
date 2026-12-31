/*
 * OS/2 server of production (Spec S6b, R6; D-147 to D-157). Personality of
 * the OS/2 processes as a facade over the core services of S8: it loads the
 * programs of the startup list of servers.toml and their DLLs through files
 * (Spec H10, H10a; since H10b os2 has no bootfs) with lib/os2exec, serves
 * os2proc, os2mem and os2sys, and creates and ends
 * its processes through proc (Spec S9; D-197, D-201).
 *
 * A single loop (srv_loop) serves every process (D-201). The startup list
 * runs in series by default (D-147): when a process ends, the next entry is
 * launched from the loop; with startup_mode = "parallel" every entry is
 * launched at boot, up to os2_max_procs. A load failure is logged and does
 * not stop the list. The end of a process runs after the reply to the
 * request that decided it (D-133, srv_after_reply): proc.terminate, and when
 * it answers, the state of the process is freed and «os2: fin» is logged.
 * Reasons for proc: exit → EXIT with its code; exception → FAULT with its
 * kind; start_fail → EXIT with 295; a load failure after proc.create →
 * START_FAILED (lib/os2exec).
 *
 * COM2 log lines (fixed format, read by the tests):
 *   os2: exec <NAME> pid=<n> hmod=<n>
 *   os2: fin pid=<n> motivo=exit codigo=<c>
 *   os2: fin pid=<n> motivo=excepcion tipo=<k> numero=<x> eip=<x> modulo=<M> offset=<x>
 *        (numero since Spec H7b, R2: the translated XCPT_* number, 0 without one)
 *   os2: fin pid=<n> motivo=init codigo=295 modulo=<M>
 *   os2: fin pid=<n> motivo=kill   (Spec H7, R2: DosKillProcess)
 *   os2: fin pid=<n> motivo=xcpt causa=<c> numero=<x> eip=<x> modulo=<M> offset=<x>
 *        (Spec H7b, R1: os2proc.xcpt_end with causes 1, 2 and 4)
 *   os2: execpgm <NAME> pid=<n> padre=<n> modo=<m>   (Spec H7, R2: a child of DosExecPgm)
 *   os2: execpgm falla apiret=<a> <detail>   (Spec H7, R2: DosExecPgm gives an APIRET)
 *   os2: carga <NAME> falla <status> <detail>
 *   os2: hilo falla <status> <detail> <value>   (internal failure of
 *        DosCreateThread, DosResumeThread or DosWaitThread; the process ends
 *        with tipo=5)
 *   os2: esperas liberadas pid=<n> fichas=<k> banco=<in use>   (Spec S10, R8:
 *        after «os2: fin», only if the end dropped k > 0 pending
 *        DosWaitThread; banco is the bank of deferred replies in use after it)
 *   os2: banco de esperas lleno pid=<n>   (D-209: an implementation error;
 *        DosWaitThread gives 8)
 *   os2: arranque terminado
 *   os2: terminacion pid=<n> modulo=<M> hmod=<h>[ interrumpida]   (Spec S13,
 *        D-228: one per exit routine run, interrumpida if an exception or a
 *        DosExit ended it)
 *   os2: terminacion pid=<n> rutinas=<k>   (before «os2: fin», if the process
 *        had exit routines to run)
 * With OS2_SEM_ESTADISTICAS (SM image), after every end and before the
 * statistics of the memory:
 *   os2: sem esperas=<n> alarma=<instant> banco=<b>   (waits queued in all the
 *        mutexes, instant armed in time (0 if none) and deferred replies in
 *        use: all three must be 0 at rest, D-218, Spec SM R5)
 * With OS2_ESTADISTICAS (S6b and S10 test images), after every end also
 *   os2: estadisticas vmctl=<free>,<used>,<spaces> tablas=<t>,<t>,<t>,<t>,<t>
 *        objetos=<used>,<procs> consola=<refs> tareas=<free>,<tasks> piso=<x>
 * where every <t> is <active>/<retained>/<created> of one table type of
 * memory (guest levels 3, 2 and 1, host levels 2 and 1; vmctl.stats, Spec
 * S10, R1).
 * With OS2_MEDIDAS (s9p and h7m images; latency of the load in the loop, D-201,
 * Spec ST, R6), with lib/clock:
 *   os2: medida exec <NAME> us=<n>       (duration of os2_exec)
 *   os2: medida query_sysinfo pid=<n> recepcion_ns=<t> espera_max_us=<n>
 *        atencion_us=<n>
 *   os2: medida execpgm …, os2: medida impresion_ns=<n> and
 *   os2: medida arranque pid=<n> ns=<t> desde_inicio_us=<n> (Spec H7, R2;
 *        see medida_execpgm; arranque is the first thread_start of a child)
 * espera_max_us = reception − end of the os2_exec of that process: an upper
 * bound of how long the request was blocked by the later loads (it includes
 * the start of the process); atencion_us = end of the handler − reception
 * (the reply follows the handler). The monitor logs the instant of the send
 * (monitor.c): the exact wait in the queue is reception − send.
 *
 * Startup protocol (D-150): the startup block is untrusted memory; the server
 * never reads it and validates start_fail and start_done with its own copy
 * (lib/os2exec). Any other use ends the process with tipo=6.
 *
 * Termination (Spec S13; D-150 precision, D-250, D-251): three phases with
 * their state in lib/os2term, one struct os2term per process. Phase 1, in a
 * single handler after the reply: if the list of exit routines is empty (no
 * DLL with an entry routine was called, or the cause is not one that runs
 * them, or DOSCALLS has no DOS_TERM_ENTRY yet) it goes straight to phase 3,
 * the same path as before S13. Otherwise every thread stops (thread 1 last),
 * the waits are dropped unanswered, the mutexes of the other threads pass to
 * thread 1 and thread 1 restarts at DOS_TERM_ENTRY (D-251, 5). Phase 2: the
 * trampoline asks for the routines with term_next and ends with term_done; an
 * exception or a DosExit of thread 1 inside a routine counts it as run and
 * restarts thread 1 for the next one (D-250, 6). Phase 3: proc.terminate and
 * the release of the state of the personality, as before. A failure of the
 * services or of the protocol logs
 *   os2: terminacion falla pid=<n> <detail> <value>
 * and goes to phase 3 with no more routines (D-251, 7; D-92).
 */

#include <sel4/sel4.h>

#include "arch.h"
#include "arranque.h"
#include "clock.h"
#include "gen_boot_table.h"
#include "gen_console_client.h"
#include "gen_cspace.h"
#include "gen_errors.h"
#include "gen_files_client.h"
#include "gen_files_const.h"
#include "gen_interrupt_client.h"
#include "gen_objects_client.h"
#include "gen_objref_const.h"
#include "gen_os2mem_demux.h"
#include "gen_os2proc_demux.h"
#include "gen_os2proc_const.h"
#include "gen_os2sem_demux.h"
#include "gen_os2sys_demux.h"
#include "gen_task_client.h"
#include "gen_text_client.h"
#include "gen_time_client.h"
#include "gen_vmctl_client.h"
#include "os2bloque.h"
#include "os2exec.h"
#include "os2find.h"
#include "os2hijos.h"
#include "os2mem.h"
#include "os2path.h"
#include "os2sem.h"
#include "os2signal.h"
#include "os2term.h"
#include "kal42_boot.h"
#include "os2tick.h"
#include "servicios.h"
#include "srvloop.h"
#include "transport_sel4.h"

#define PRIO_HILOS 100u            /* OS/2 threads (the monitor), below the servers */
#define IMAGEN "monitor"           /* ELF of the OS/2 tasks in the CPIO (D-11) */
#define ERROR_INIT_ROUTINE_FAILED 295u   /* Control Program API, p. 14 */

/* Kinds of exception logged with motivo=excepcion (os2proc.exception, D-89). */
#define TIPO_INTERNO 5u            /* internal error (D-92), also a fault of the monitor */
#define TIPO_PROTOCOLO 6u          /* startup protocol violated (D-150) */

/* Causes of the end of an exception decided by DOSCALLS (os2proc.xcpt_end, Spec H7b, R1) and, 5, by the monitor (R2). */
#define XCPT_FIN_SIN_RESOLVER 1u
#define XCPT_FIN_REGISTRO 2u
#define XCPT_FIN_ORDEN 3u
#define XCPT_FIN_CONTEXTO 4u
#define XCPT_FIN_PILA 5u   /* Spec H7b, R2: kind 7 of os2proc.exception, an invalid frame [PROV, D-299] */

/* Services of the personality (idl/os2/). */
#define SRV_OS2SYS 2u
#define SRV_OS2PROC 3u
#define SRV_OS2MEM 11u
#define SRV_OS2SEM 15u

static struct os2exec x;
static struct os2sem sems;   /* tables of mutex semaphores, by process slot (Spec SM; D-217) */

/* End of a process decided while serving a request, run after the reply (one per process). */
static struct fin {
    int pendiente;
    enum { FIN_EXIT, FIN_EXCEPCION, FIN_INIT, FIN_KILL, FIN_XCPT } motivo;
    uint32_t codigo;           /* exit code, kind of exception or, in FIN_XCPT, the cause of xcpt_end */
    uint32_t eip;
    int mod;                   /* registry index of the module, or -1 */
    uint32_t off;
    uint32_t vector;           /* in FIN_EXCEPCION and FIN_XCPT, the XCPT_* number (Spec H7b, R2), or 0 */
} fines[OS2EXEC_MAX_PROCS];

/* Child processes (Spec H7, R2; D-286): the tree, the results and the deferred replies. */
static struct os2hijos hijos;

/* codeTerminate of RESULTCODES (bsedos.h; docs/fuentes.md, «Procesos, handles, pipes y excepciones»). */
#define TC_EXIT 0u
#define TC_HARDERROR 1u
#define TC_KILLPROCESS 3u
#define TC_EXCEPTION 4u
#define SIG_SETFOCUS 1u                /* fuentes.md, «H10 R1: Ctrl+C, signal focus…»: bsedos.h */
#define XCPT_SIGNAL_NUM 0xC0010003u   /* XCPT_SIGNAL: fuentes.md, «H10 R1: Ctrl+C, signal focus…» (cp2.inf toc:861) */
#define RESULT_HARDERROR 14u   /* observed codeResult of TC_HARDERROR (D-203), no meaning attributed */

/*
 * codeResult of TC_EXCEPTION (Spec H7, decision of implementation of R2;
 * D-303, 1): the 16 low bits of the number of the exception, an INFERRED rule
 * that matches 5, 155 and 4660 of R0. Since Spec H7b (R2) the number is the
 * translation by cause of the report (arch_traducir), kept in the end; a
 * cause without number, 0.
 */
static uint32_t resultado_excepcion(const struct fin *f)
{
    return f->vector & 0xFFFFu;
}

/* RESULTCODES of the end f of a process (HIJOS; D-203 for 295). */
static void codigos_fin(const struct fin *f, uint32_t *terminate, uint32_t *result)
{
    switch (f->motivo) {
    case FIN_EXIT:
        *terminate = TC_EXIT;
        *result = f->codigo;
        return;
    case FIN_INIT:
        *terminate = TC_EXIT;
        *result = ERROR_INIT_ROUTINE_FAILED;
        return;
    case FIN_KILL:
        *terminate = TC_KILLPROCESS;
        *result = 0;
        return;
    case FIN_EXCEPCION:
        *terminate = TC_EXCEPTION;
        *result = resultado_excepcion(f);
        return;
    case FIN_XCPT:
        /* Spec H10, H10d, rule 7: a signal that no handler resolved ends with
         * TC_KILLPROCESS and 0 [OBS n1 to n3]. */
        if (f->vector == XCPT_SIGNAL_NUM && f->codigo == XCPT_FIN_SIN_RESOLVER) {
            *terminate = TC_KILLPROCESS;
            *result = 0;
            return;
        }
        /* Spec H7b, R1 (D-303, 1): the 16 low bits of the number that the
         * dispatcher of DOSCALLS gives, the same inferred rule. */
        *terminate = TC_EXCEPTION;
        *result = f->vector & 0xFFFFu;
        return;
    }
}

/* Spec H10, H10d: the hooks of the signals (section «Signals», below). */
enum espera1_kind { ESPERA1_NINGUNA, ESPERA1_HIJO, ESPERA1_MUTEX, ESPERA1_HILO, ESPERA1_EXEC };
static void espera1_respondida(uint64_t ficha);

/* Sends the replies that the end of a child made due (EXEC_SYNC and DosWaitChild). */
static void responder_hijos(const struct os2hijos_respuesta *r, uint32_t n)
{
    uint32_t i;

    for (i = 0; i < n; i++) {
        if (r[i].sync)
            gen_os2proc_exec_pgm_reply(r[i].ficha, 0, 0, r[i].terminate, r[i].result);
        else
            gen_os2proc_wait_child_reply(r[i].ficha, r[i].apiret, r[i].terminate, r[i].result, r[i].pid);
        espera1_respondida(r[i].ficha);
    }
}

/* Drops the tokens of the child waits of the process (its threads are stopped, D-209). */
static uint32_t soltar_esperas_de_hijos(uint64_t procid)
{
    uint64_t f[OS2HIJOS_ESPERAS + 1];
    uint32_t n = os2hijos_fichas_de(&hijos, procid, f), i;

    for (i = 0; i < n; i++)
        gen_defer_drop(f[i]);
    return n;
}

/*
 * Termination of each process (Spec S13): its phases, the cause of its first
 * start (for phase 3 and «os2: fin») and an event of phase 2 that waits for
 * the end of the reply that brought it.
 */
static struct os2term terms[OS2EXEC_MAX_PROCS];
/*
 * Spec H10, H10b (D-344, 1, 2 and 4): the drives and the search handles of
 * each process slot. The single loop serializes every change and every
 * resolution, so the threads of a process see a whole state.
 */
static struct os2path_cwd cwds[OS2EXEC_MAX_PROCS];
static struct os2find_table finds[OS2EXEC_MAX_PROCS];
/*
 * The hold of files of each current directory (Spec SG, R4; D-352, 3), by process
 * slot and row of struct os2path_cwd; 0 for a root, which is never removed, and
 * for a slot without a process.
 */
static uint32_t cwd_holds[OS2EXEC_MAX_PROCS][OS2PATH_MAPPED_MAX];
static const struct os2path_map mapa = { gen_drive_volume };
static struct fin causas[OS2EXEC_MAX_PROCS];
static enum { EV_NINGUNO, EV_INTERRUMPIDA, EV_LIBERAR, EV_FALLO } eventos[OS2EXEC_MAX_PROCS];

/*
 * Signals (Spec H10, H10d; D-348): the core of lib/os2signal decides who gets
 * a signal and when; os2 runs its effects in their order. The slot of the
 * core is the slot of the process. The wait of thread 1 inside os2, with its
 * token, so that a CANCEL_WAIT answers it 95 and a reply of its module ends it
 * for the core (os2signal_wait_end).
 */
#define SESSION_DEFAULT 0u   /* the one session of os2sel4 (D-301, 3): the value text.break_take gives */
static struct os2signal senales;
static struct os2signal_proc senales_procs[OS2EXEC_MAX_PROCS];
static struct {
    uint8_t kind;              /* enum espera1_kind */
    uint32_t arg;              /* DosWaitThread: the TID it waits for, which the reply of 95 gives back */
    uint64_t ficha;
} espera1[OS2EXEC_MAX_PROCS];
static uint64_t ultima_ficha;   /* the token of the last deferral (guardar_espera, guardar_espera_hijo, guardar_pedido) */
static void senal_esperando(struct os2exec_proc *p, uint32_t tcb, enum espera1_kind kind, uint32_t arg,
                            uint64_t ficha);
static void espera1_respondida(uint64_t ficha);
static void senal_terminando(struct os2exec_proc *p);
static void senal_limpiar(struct os2exec_proc *p);
static struct os2sem_ops ops_sem(void *ctx);

static uint32_t ejecutadas[OS2EXEC_MAX_PROCS];   /* routines logged (D-228) */

/* Startup list (D-147): next entry and whether «os2: arranque terminado» was logged. */
static unsigned siguiente;
static int arranque_terminado;

/* --- Logs ----------------------------------------------------------------------------- */

/* Short name of a module of the registry, copied (the process may unload it), or «-». */
static void copiar_modulo(int mod, char *dst, size_t cap)
{
    const char *n;
    size_t l, i;

    if (mod < 0) {
        dst[0] = '-';
        dst[1] = 0;
        return;
    }
    os2exec_nombre_corto(&x.mod[mod], &n, &l);
    for (i = 0; i < l && i + 1 < cap; i++)
        dst[i] = n[i];
    dst[i] = 0;
}

static uint32_t pid_de(const struct os2exec_proc *p)
{
    return os_procid_index(p->proc);
}

#ifdef OS2_MEDIDAS
static uint64_t fin_exec[GEN_MAX_TASKS];   /* instant each process finished loading, by pid */

static uint64_t ahora(void)
{
    os_instant_t t = os_instant(0);

    clock_now(&t);
    return os_instant_v(t);
}

/*
 * Parts of a load of DosExecPgm (Spec H7, R2; D-201, D-286, D-289, 5): the
 * services of lib/os2exec, timed by group in ns. The rest of the load is the
 * work of the server itself (LX, fixups, copies to the load window).
 */
enum { PARTE_PROC, PARTE_VMCTL, PARTE_VENTANA, PARTE_TASK, PARTE_HOLD, PARTE_EXISTE, PARTE_OBJETOS, PARTE_LECTURA,
       PARTES };
static const char *const nombre_parte[PARTES] = { "proc", "vmctl", "ventana", "task", "hold", "existe", "objetos",
                                                  "lectura" };
static uint64_t parte_ns[PARTES];
static uint32_t parte_n[PARTES];
static struct os2exec_ops ops_medidas;
static uint64_t inicio_hijo[GEN_MAX_TASKS];   /* reception of the DosExecPgm that created each child, by pid */

#define MEDIR(parte, llamada)                     \
    do {                                          \
        uint64_t t0_ = ahora();                   \
        st = (llamada);                           \
        parte_ns[parte] += ahora() - t0_;         \
        parte_n[parte]++;                         \
    } while (0)

static enum os_status m_proc_create(void *ctx, uint32_t kind, const char *image, size_t len, os_procid_t *proc)
{
    enum os_status st;

    MEDIR(PARTE_PROC, os2exec_ops_sel4.proc_create(ctx, kind, image, len, proc));
    return st;
}

static enum os_status m_space_create(void *ctx, os_procid_t proc, uint32_t kind)
{
    enum os_status st;

    MEDIR(PARTE_VMCTL, os2exec_ops_sel4.space_create(ctx, proc, kind));
    return st;
}

static enum os_status m_reserve(void *ctx, os_procid_t proc, uint64_t addr, uint64_t size, uint64_t align,
                                uint32_t prot, uint32_t flags)
{
    enum os_status st;

    MEDIR(PARTE_VMCTL, os2exec_ops_sel4.reserve(ctx, proc, addr, size, align, prot, flags));
    return st;
}

static enum os_status m_commit(void *ctx, os_procid_t proc, uint64_t addr, uint64_t size, uint32_t prot,
                               uint32_t flags)
{
    enum os_status st;

    MEDIR(PARTE_VMCTL, os2exec_ops_sel4.commit(ctx, proc, addr, size, prot, flags));
    return st;
}

static enum os_status m_load_map(void *ctx, os_procid_t proc, uint64_t addr, uint64_t size, uint8_t **win)
{
    enum os_status st;

    MEDIR(PARTE_VENTANA, os2exec_ops_sel4.load_map(ctx, proc, addr, size, win));
    return st;
}

static enum os_status m_load_unmap(void *ctx, os_procid_t proc)
{
    enum os_status st;

    MEDIR(PARTE_VENTANA, os2exec_ops_sel4.load_unmap(ctx, proc));
    return st;
}

static enum os_status m_window_create(void *ctx, os_procid_t proc, uint32_t k, uint32_t *creada)
{
    enum os_status st;

    MEDIR(PARTE_VMCTL, os2exec_ops_sel4.window_create(ctx, proc, k, creada));
    return st;
}

static enum os_status m_task_create_thread(void *ctx, os_procid_t proc, uint32_t tid, uint32_t prio)
{
    enum os_status st;

    MEDIR(PARTE_TASK, os2exec_ops_sel4.task_create_thread(ctx, proc, tid, prio));
    return st;
}

static enum os_status m_task_start_thread(void *ctx, os_procid_t proc, uint32_t tid)
{
    enum os_status st;

    MEDIR(PARTE_TASK, os2exec_ops_sel4.task_start_thread(ctx, proc, tid));
    return st;
}

static enum os_status m_files_hold(void *ctx, os_procid_t proc, uint32_t mode, const char *ruta, uint32_t len,
                                   uint32_t *hold, uint64_t *archivo, uint64_t *tam)
{
    enum os_status st;

    MEDIR(PARTE_HOLD, os2exec_ops_sel4.files_hold(ctx, proc, mode, ruta, len, hold, archivo, tam));
    return st;
}

/* Spec H10, H10a: every chunk of files.read of a load. */
static enum os_status m_files_read(void *ctx, os_procid_t proc, uint32_t hold, uint64_t desde, uint8_t *buf,
                                   uint32_t cap, uint32_t *n)
{
    enum os_status st;

    MEDIR(PARTE_LECTURA, os2exec_ops_sel4.files_read(ctx, proc, hold, desde, buf, cap, n));
    return st;
}

static enum os_status m_files_existe(void *ctx, const char *ruta, uint32_t len, uint32_t *dir)
{
    enum os_status st;

    MEDIR(PARTE_EXISTE, os2exec_ops_sel4.files_existe(ctx, ruta, len, dir));
    return st;
}

static enum os_status m_objects_install(void *ctx, os_procid_t proc, uint32_t index)
{
    enum os_status st;

    MEDIR(PARTE_OBJETOS, os2exec_ops_sel4.objects_install(ctx, proc, index));
    return st;
}

static enum os_status m_objects_inherit(void *ctx, os_procid_t parent, os_procid_t child)
{
    enum os_status st;

    MEDIR(PARTE_OBJETOS, os2exec_ops_sel4.objects_inherit(ctx, parent, child));
    return st;
}

/* The operations of os2exec_ops_sel4, with the ones of a load timed. */
static const struct os2exec_ops *ops_con_medidas(void)
{
    ops_medidas = os2exec_ops_sel4;
    ops_medidas.proc_create = m_proc_create;
    ops_medidas.space_create = m_space_create;
    ops_medidas.reserve = m_reserve;
    ops_medidas.commit = m_commit;
    ops_medidas.load_map = m_load_map;
    ops_medidas.load_unmap = m_load_unmap;
    ops_medidas.window_create = m_window_create;
    ops_medidas.task_create_thread = m_task_create_thread;
    ops_medidas.task_start_thread = m_task_start_thread;
    ops_medidas.files_hold = m_files_hold;
    ops_medidas.files_read = m_files_read;
    ops_medidas.files_existe = m_files_existe;
    ops_medidas.objects_install = m_objects_install;
    ops_medidas.objects_inherit = m_objects_inherit;
    return &ops_medidas;
}

#ifdef OS2_MEDIDAS_DIFERIDAS
/*
 * h7m image (Spec H7, R2): writing a line on COM2 takes the server about
 * 2.5 ms, more than a load, so the measures are kept in memory and written
 * when the startup ends (medidas_escribir). Every DosQuerySysInfo and every
 * DosExecPgm carries the sequence number of its caller (seq, from 1), as the
 * monitor writes it: a line lost on COM2 loses one sample, not the pairing.
 */
#define MEDIDAS_CARGAS 64u
#define MEDIDAS_CONSULTAS 4096u

struct medida_carga {
    char nombre[OS2EXEC_MAX_NOMBRE];
    uint32_t nombre_len, pid, padre, seq, retenciones;
    uint64_t inicio, fin, tras_log, arranque;
    uint64_t ns[PARTES];
    uint32_t n[PARTES];
    /* Spec H10, H10a (D-343, precision of 17 December 2026): the reserve of
     * modules and the counters of files.read after the load. */
    uint32_t reserva_uso, reserva_pico, nmod;
    uint64_t lecturas, bytes_leidos;
};

struct medida_consulta {
    uint32_t pid, seq;
    uint64_t recepcion, atencion;
};

static struct medida_carga m_cargas[MEDIDAS_CARGAS];
static struct medida_consulta m_consultas[MEDIDAS_CONSULTAS];
static uint32_t m_ncargas, m_nconsultas, m_perdidas;
static uint32_t seq_exec[GEN_MAX_TASKS], seq_query[GEN_MAX_TASKS];

/* The first thread_start of the child pid: the end of its last load. */
static void medida_arranque(uint32_t pid, uint64_t llegada)
{
    uint32_t i;

    for (i = m_ncargas; i > 0; i--) {
        if (m_cargas[i - 1].pid == pid && m_cargas[i - 1].arranque == 0) {
            m_cargas[i - 1].arranque = llegada;
            return;
        }
    }
}
#endif
#endif

/* --- Termination (D-133, D-155) ------------------------------------------------------- */

#ifdef OS2_ESTADISTICAS
/* Counters of the core services, for the leak checks of test-s6b.sh. */
static void estadisticas(void)
{
    uint64_t libres = 0, usados = 0;
    uint32_t espacios = 0, handles = 0, tablas = 0, refs = 0, tareas = 0, n = 0, i;
    uint8_t mem[60];
    os_size_t ut = os_size(0);

    gen_vmctl_stats(&libres, &usados, &espacios, mem, sizeof mem, &n);
    gen_objects_stats(&handles, &tablas);
    gen_console_stats(&refs);
    gen_task_stats(&ut, &tareas);
    kal42_puts("os2: estadisticas vmctl=");
    kal42_put_dec(libres);
    kal42_puts(",");
    kal42_put_dec(usados);
    kal42_puts(",");
    kal42_put_dec(espacios);
    kal42_puts(" tablas=");
    for (i = 0; i + 4 <= n; i += 4) {
        const uint8_t *p = mem + i;

        kal42_put_dec((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24);
        if (i + 4 < n)
            kal42_puts(i % 12 == 8 ? "," : "/");
    }
    kal42_puts(" objetos=");
    kal42_put_dec(handles);
    kal42_puts(",");
    kal42_put_dec(tablas);
    kal42_puts(" consola=");
    kal42_put_dec(refs);
    kal42_puts(" tareas=");
    kal42_put_dec(os_size_v(ut));
    kal42_puts(",");
    kal42_put_dec(tareas);
    kal42_puts(" piso=");
    kal42_put_hex(x.global.piso);
    kal42_puts("\n");
}
#endif

static void tecla_atender(uint32_t count, uint32_t session);

#ifdef OS2_PRUEBA_SENAL
static uint32_t matar(struct os2exec_proc *p, uint32_t action, uint32_t pid);

/*
 * Stop points of the test image h10de (Spec H10, H10d, section 5, level 2;
 * test/h10de/README.md), only in its build. The guest arms a point with
 * DosAcknowledgeSignalException(PRUEBA_MAGIA | point); os2 takes that value
 * before the check of the number. At the point, os2 attends one key of the
 * session in the same turn (tecla_atender), as if text.break_take had given
 * it, so the thread or the event stops there until os2 has processed the
 * signal: nothing is synchronized by time. The monitor of the image arms and
 * runs P1, P3 and P5 itself and asks for the key with PRUEBA_TECLA.
 */
#define PRUEBA_MAGIA 0x5E5E0000u
#define PRUEBA_MASCARA 0xFFFF0000u
enum prueba_punto {
    PR_P2 = 0x02,            /* with the wait of thread 1 deferred inside os2 */
    PR_P7_ANTES = 0x07,      /* DosWaitChild: os2 ends the child at the deferral; the key before the reply */
    PR_P8_ANTES = 0x08,      /* DosExit(EXIT_PROCESS): the key before the end is scheduled */
    PR_P9_ANTES = 0x09,      /* DosKillProcess: the key before the kill */
    PR_TECLA = 0x10,         /* one key now */
    PR_P7_DESPUES = 0x17,    /* as 0x07, the key after the reply */
    PR_P8_DESPUES = 0x18,    /* as 0x08, the key after the end is scheduled */
    PR_P9_DESPUES = 0x19,    /* as 0x09, the key after the kill */
    PR_INFORME = 0x20,       /* the state of the core for the process, on COM2 */
    PR_P7X_ANTES = 0x27,     /* DosExecPgm (EXEC_SYNC): the end of the child; the key before the reply */
    PR_P7X_DESPUES = 0x37,   /* as 0x27, the key after the reply */
};
static uint8_t armado[OS2EXEC_MAX_PROCS];

static void prueba_tecla(const char *punto, const struct os2exec_proc *p)
{
    kal42_puts("os2: prueba punto=");
    kal42_puts(punto);
    kal42_puts(" pid=");
    kal42_put_dec(pid_de(p));
    kal42_puts("\n");
    tecla_atender(1, SESSION_DEFAULT);
}

/* The armed point of slot k, if it is one of a or b: cleared and returned; else 0. */
static uint32_t prueba_tomar(uint32_t k, uint32_t a, uint32_t b)
{
    uint32_t v = armado[k];

    if (v == 0 || (v != a && v != b))
        return 0;
    armado[k] = 0;
    return v;
}

/* A slot armed with a or b, or OS2EXEC_MAX_PROCS. */
static uint32_t prueba_buscar(uint32_t a, uint32_t b)
{
    uint32_t k;

    for (k = 0; k < OS2EXEC_MAX_PROCS; k++) {
        if (armado[k] != 0 && (armado[k] == a || armado[k] == b))
            return k;
    }
    return OS2EXEC_MAX_PROCS;
}

/* DosAcknowledgeSignalException of the test: 1 if v was a value of the test. */
static int prueba_ack(struct os2exec_proc *p, uint32_t v)
{
    uint32_t k = (uint32_t)(p - x.procs);

    if ((v & PRUEBA_MASCARA) != PRUEBA_MAGIA)
        return 0;
    v &= 0xFFu;
    if (v == PR_TECLA) {
        prueba_tecla("tecla", p);
    } else if (v == PR_INFORME) {
        kal42_puts("os2: prueba informe pid=");
        kal42_put_dec(pid_de(p));
        kal42_puts(" pendiente=");
        kal42_put_dec((uint64_t)os2signal_pending(&senales, k));
        kal42_puts(" retenida=");
        kal42_put_dec((uint64_t)os2signal_held(&senales, k));
        kal42_puts(" entregas=");
        kal42_put_dec(os2signal_deliveries(&senales, k));
        kal42_puts(" espera=");
        kal42_put_dec(espera1[k].kind);
        kal42_puts("\n");
    } else {
        armado[k] = (uint8_t)v;
    }
    return 1;
}
#endif

static void lanzar(void);
static void sem_hilo_fin(const struct os2exec_proc *p, struct os2sem_quien q);
static void sem_proceso_fin(uint32_t slot, uint64_t proc);

/*
 * Ends p through proc with the reason of its fin and, when proc answers,
 * frees its state (lib/os2exec) and logs «os2: fin» (Spec S9).
 */
static void terminar(struct os2exec_proc *p, const struct fin *f)
{
    uint32_t pid = pid_de(p), motivo = OS2EXEC_EXIT, codigo = f->codigo, nfichas, nhijos, i, slot;
    uint64_t procid;
    uint64_t fichas[OS2EXEC_MAX_HILOS];
    char modulo[OS2EXEC_MAX_NOMBRE];
    enum os_status st;

    copiar_modulo(f->mod, modulo, sizeof modulo);
    /* A later termination: one pass over the processes in pending release (BUG-001). */
    os2exec_liberar_pendientes(&x);
    /* Phase 3 only (Spec S13): no resource of the process before the end of phase 2. */
    if (!os2term_liberable(&terms[p - x.procs])) {
        kal42_puts("os2: terminacion falla pid=");
        kal42_put_dec(pid);
        kal42_puts(" liberacion antes de la fase 3 0\n");
    }
    if (f->motivo == FIN_EXCEPCION || f->motivo == FIN_XCPT)
        motivo = OS2EXEC_FAULT;
    else if (f->motivo == FIN_KILL)
        motivo = OS2EXEC_KILLED;
    else if (f->motivo == FIN_INIT)
        codigo = ERROR_INIT_ROUTINE_FAILED;   /* observed: TC_EXIT and 295 (D-202) */
    /*
     * The pending DosWaitThread of the process (D-198, D-209): their tokens
     * are taken before and dropped without a reply once proc.terminate
     * answers, with the threads already stopped.
     */
    nfichas = os2exec_fichas_proceso(p, fichas);
    slot = (uint32_t)(p - x.procs);
    procid = os_procid_v(p->proc);
    nhijos = soltar_esperas_de_hijos(procid);   /* Spec H7, R2: its DosWaitChild and EXEC_SYNC */
    st = os2exec_terminar(&x, p, motivo, codigo);
    if (terms[slot].n > 0) {
        kal42_puts("os2: terminacion pid=");
        kal42_put_dec(pid);
        kal42_puts(" rutinas=");
        kal42_put_dec(ejecutadas[slot]);
        kal42_puts("\n");
    }
    os2term_init(&terms[slot]);
    /* Spec H10, H10b (D-344, 4) and Spec SG, R4: files freed the holds of the process at its end. */
    os2find_init(&finds[slot]);
    for (i = 0; i < OS2PATH_MAPPED_MAX; i++)
        cwd_holds[slot][i] = 0;
    os2signal_end(&senales, slot);   /* Spec H10, H10d: no signal and no place in the focus is left */
    espera1[slot].kind = ESPERA1_NINGUNA;
    eventos[slot] = EV_NINGUNO;
    ejecutadas[slot] = 0;
    for (i = 0; i < nfichas; i++)
        gen_defer_drop(fichas[i]);
    /* The mutex waits of the stopped threads are dropped the same way, and the alarm is recalculated (Spec SM, R5). */
    sem_proceso_fin(slot, procid);
    {
        /* Spec H7, R2 (D-286): the end answers the EXEC_SYNC and the DosWaitChild of the parent. */
        struct os2hijos_respuesta r[OS2HIJOS_ESPERAS + 1];
        uint32_t terminate = 0, result = 0;

        codigos_fin(f, &terminate, &result);
#ifdef OS2_PRUEBA_SENAL
        {
            uint32_t k = prueba_buscar(PR_P7_ANTES, PR_P7X_ANTES), d = prueba_buscar(PR_P7_DESPUES, PR_P7X_DESPUES);

            if (k < OS2EXEC_MAX_PROCS) {
                armado[k] = 0;
                prueba_tecla("P7.antes", &x.procs[k]);
            }
            responder_hijos(r, os2hijos_fin(&hijos, procid, terminate, result, r));
            if (d < OS2EXEC_MAX_PROCS) {
                armado[d] = 0;
                prueba_tecla("P7.despues", &x.procs[d]);
            }
        }
#else
        responder_hijos(r, os2hijos_fin(&hijos, procid, terminate, result, r));
#endif
    }
    kal42_puts("os2: fin pid=");
    kal42_put_dec(pid);
    switch (f->motivo) {
    case FIN_EXIT:
        kal42_puts(" motivo=exit codigo=");
        kal42_put_dec(f->codigo);
        break;
    case FIN_EXCEPCION:
        kal42_puts(" motivo=excepcion tipo=");
        kal42_put_dec(f->codigo);
        kal42_puts(" numero=");   /* Spec H7b, R2 (decision 6): the translated number */
        kal42_put_hex(f->vector);
        kal42_puts(" eip=");
        kal42_put_hex(f->eip);
        kal42_puts(" modulo=");
        kal42_puts(modulo);
        kal42_puts(" offset=");
        kal42_put_hex(f->off);
        break;
    case FIN_INIT:
        kal42_puts(" motivo=init codigo=");
        kal42_put_dec(ERROR_INIT_ROUTINE_FAILED);
        kal42_puts(" modulo=");
        kal42_puts(modulo);
        break;
    case FIN_KILL:
        kal42_puts(" motivo=kill");   /* Spec H7, R2: DosKillProcess */
        break;
    case FIN_XCPT:
        kal42_puts(" motivo=xcpt causa=");   /* Spec H7b, R1: os2proc.xcpt_end */
        kal42_put_dec(f->codigo);
        kal42_puts(" numero=");
        kal42_put_hex(f->vector);
        kal42_puts(" eip=");
        kal42_put_hex(f->eip);
        kal42_puts(" modulo=");
        kal42_puts(modulo);
        kal42_puts(" offset=");
        kal42_put_hex(f->off);
        break;
    }
    kal42_puts("\n");
#ifdef OS2_PRUEBA_SENAL
    armado[slot] = 0;
    srv_defer_report("os2", 0);
#endif
    if (nfichas + nhijos > 0) {
        kal42_puts("os2: esperas liberadas pid=");
        kal42_put_dec(pid);
        kal42_puts(" fichas=");
        kal42_put_dec(nfichas + nhijos);
        kal42_puts(" banco=");
        kal42_put_dec(kal42_defer_in_use());
        kal42_puts("\n");
    }
    if (st != OS_OK) {
        kal42_puts("os2: terminación incompleta ");
        kal42_puts(os_status_name(st));
        kal42_puts("\n");
    }
#ifdef OS2_SEM_ESTADISTICAS
    kal42_puts("os2: sem esperas=");
    kal42_put_dec(os2sem_esperas(&sems));
    kal42_puts(" alarma=");
    kal42_put_dec(sems.alarma);
    kal42_puts(" banco=");
    kal42_put_dec(kal42_defer_in_use());
    kal42_puts("\n");
#endif
#ifdef OS2_ESTADISTICAS
    estadisticas();
#endif
}

/* D-228: the line of an exit routine that ran, with its module and hmod. */
static void rutina_ejecutada(struct os2exec_proc *p, uint32_t hmod, int interrumpida)
{
    char modulo[OS2EXEC_MAX_NOMBRE];

    copiar_modulo(os2exec_mod_de_hmod(&x, hmod), modulo, sizeof modulo);
    ejecutadas[p - x.procs]++;
    kal42_puts("os2: terminacion pid=");
    kal42_put_dec(pid_de(p));
    kal42_puts(" modulo=");
    kal42_puts(modulo);
    kal42_puts(" hmod=");
    kal42_put_dec(hmod);
    if (interrumpida)
        kal42_puts(" interrumpida");
    kal42_puts("\n");
}

/* D-251 (7) and D-92: logs the failure and goes to phase 3 with no more routines. */
static void fallo_terminacion(struct os2exec_proc *p, const char *detalle, uint32_t valor)
{
    uint32_t k = (uint32_t)(p - x.procs);

    kal42_puts("os2: terminacion falla pid=");
    kal42_put_dec(pid_de(p));
    kal42_puts(" ");
    kal42_puts(detalle);
    kal42_puts(" ");
    kal42_put_dec(valor);
    kal42_puts("\n");
    os2term_fallo(&terms[k]);
    terminar(p, &causas[k]);
}

static void fallo_os2exec(struct os2exec_proc *p, const struct os2exec_error *e)
{
    fallo_terminacion(p, e->detalle != 0 ? e->detalle : os_status_name(e->estado), e->valor);
}

/*
 * The cause runs the exit routines: an exit, a failed initialization, an
 * exception of the program (D-250, 6) or, since Spec H7 (R2), DosKillProcess
 * (inferred: OS/2 runs the exit routines of a killed process).
 */
static int con_rutinas(const struct fin *f)
{
    /* os2proc.exception kinds 1 and 2; FIN_XCPT (Spec H7b, R1) is an exception of the program too. */
    return f->motivo != FIN_EXCEPCION || f->codigo == 1u || f->codigo == 2u;
}

/* The identity under which the routines run: PID, TID 1 and the generation of its record (D-251, 4). */
static struct os2sem_quien hilo_uno(const struct os2exec_proc *p)
{
    struct os2sem_quien q = { pid_de(p), p->hilos[0].tid, p->hilos[0].generacion };

    return q;
}

static void sem_terminando(const struct os2exec_proc *p);

/*
 * Stops every thread that is not stopped yet, drops their pending waits and
 * restarts thread 1 at DOS_TERM_ENTRY. Returns 1, or 0 after a failure (then
 * phase 3 already ran).
 */
static int reiniciar_uno(struct os2exec_proc *p)
{
    uint64_t fichas[OS2EXEC_MAX_HILOS];
    struct os2exec_error e;
    uint32_t nf = 0, i;

    if (os2exec_detener(&x, p, fichas, &nf, &e) != OS_OK) {
        for (i = 0; i < nf; i++)
            gen_defer_drop(fichas[i]);
        soltar_esperas_de_hijos(os_procid_v(p->proc));
        fallo_os2exec(p, &e);
        return 0;
    }
    for (i = 0; i < nf; i++)
        gen_defer_drop(fichas[i]);
    soltar_esperas_de_hijos(os_procid_v(p->proc));   /* Spec H7, R2: its stopped threads wait no more */
    senal_limpiar(p);   /* Spec H10, H10d, section 3: thread 1 restarts with the same PID and TID */
    sem_terminando(p);
    if (os2exec_reiniciar_uno(&x, p, &e) != OS_OK) {
        fallo_os2exec(p, &e);
        return 0;
    }
    return 1;
}

/*
 * Phase 1 (D-251, 5): the list first, which has no side effect; an empty one
 * goes straight to phase 3, the path of every process before S13. Otherwise
 * the threads stop (thread 1 last), the waits are dropped unanswered, the
 * mutexes pass to thread 1 and thread 1 restarts for phase 2.
 */
static void iniciar_terminacion(struct os2exec_proc *p, const struct fin *f)
{
    uint32_t k = (uint32_t)(p - x.procs), llamadas = 0;

    if (!os2term_iniciar(&terms[k]))
        return;
    senal_terminando(p);
    causas[k] = *f;
    /* Without DOS_TERM_ENTRY in its DOSCALLS no routine can run: the list is empty (Spec S13, R1). */
    if (con_rutinas(f) && p->eip_term != 0)
        llamadas = p->llamadas;
    os2term_preparar(&terms[k], p->orden, p->n_init, llamadas);
    if (terms[k].n == 0) {
        os2term_empezar(&terms[k]);
        terminar(p, f);
        return;
    }
    os2term_empezar(&terms[k]);
    reiniciar_uno(p);
}

/* An event of phase 2, after the reply that brought it. */
static void evento_terminacion(struct os2exec_proc *p, int ev)
{
    uint32_t k = (uint32_t)(p - x.procs);

    switch (ev) {
    case EV_INTERRUMPIDA:
        /* An exception or a DosExit of thread 1 inside a routine: it counts as run (D-250, 6). */
        if (os2term_interrumpida(&terms[k]) != OS2TERM_OK) {
            fallo_terminacion(p, "rutina interrumpida sin rutina en curso", 0);
            return;
        }
        rutina_ejecutada(p, terms[k].id[terms[k].sig - 1], 1);
        reiniciar_uno(p);
        return;
    case EV_LIBERAR:
        terminar(p, &causas[k]);
        return;
    default:
        fallo_terminacion(p, "evento en la fase 2", (uint32_t)ev);
        return;
    }
}

/* After the reply: ends the processes with a pending fin and goes on with the startup list. */
static void terminar_pendientes(void)
{
    unsigned k;

    for (k = 0; k < OS2EXEC_MAX_PROCS; k++) {
        struct fin f = fines[k];
        int ev = eventos[k];

        if (f.pendiente) {
            fines[k].pendiente = 0;
            if (x.procs[k].vivo && !x.procs[k].liberando)
                iniciar_terminacion(&x.procs[k], &f);
        }
        if (ev != EV_NINGUNO) {
            eventos[k] = EV_NINGUNO;
            if (x.procs[k].vivo && !x.procs[k].liberando)
                evento_terminacion(&x.procs[k], ev);
        }
    }
    lanzar();
}

/* An event of phase 2 for p, handled after the reply; a failure wins over the rest. */
static void programar_evento(struct os2exec_proc *p, int ev)
{
    uint32_t k = (uint32_t)(p - x.procs);

    if (eventos[k] != EV_FALLO)
        eventos[k] = ev;
    srv_after_reply(terminar_pendientes);
}

/*
 * Schedules the end of p, unless one is already scheduled. While p terminates
 * (Spec S13), it is an event of phase 2 instead: an exit or an exception of
 * the program inside a routine interrupts it; anything else is a failure.
 */
static void programar(struct os2exec_proc *p, const struct fin *f)
{
    struct fin *g = &fines[p - x.procs];

    if (os2term_activa(&terms[p - x.procs])) {
        programar_evento(p, con_rutinas(f) && f->motivo != FIN_INIT ? EV_INTERRUMPIDA : EV_FALLO);
        return;
    }
    if (g->pendiente)
        return;
    *g = *f;
    g->pendiente = 1;
    senal_terminando(p);   /* Spec H10, H10d, rule 2: from now on it is not a candidate */
    srv_after_reply(terminar_pendientes);
}

static void fin_exit(struct os2exec_proc *p, uint32_t codigo)
{
    const struct fin f = { 1, FIN_EXIT, codigo, 0, -1, 0, 0 };

    programar(p, &f);
}

static void fin_excepcion_v(struct os2exec_proc *p, uint32_t tipo, uint32_t numero, uint32_t eip, int buscar)
{
    struct fin f = { 1, FIN_EXCEPCION, tipo, eip, -1, 0, numero };
    uint32_t mod = 0, off = 0;

    /* Module and offset from the registry (D-90). */
    if (buscar && os2exec_buscar_dir(&x, p, eip, &mod, &off)) {
        f.mod = (int)mod;
        f.off = off;
    }
    programar(p, &f);
}

static void fin_excepcion(struct os2exec_proc *p, uint32_t tipo, uint32_t eip, int buscar)
{
    fin_excepcion_v(p, tipo, 0, eip, buscar);
}

/* Spec H7b, R1: the end of an exception that the chain did not resolve (os2proc.xcpt_end). */
static void fin_xcpt(struct os2exec_proc *p, uint32_t causa, uint32_t numero, uint32_t eip)
{
    struct fin f = { 1, FIN_XCPT, causa, eip, -1, 0, numero };
    uint32_t mod = 0, off = 0;

    if (os2exec_buscar_dir(&x, p, eip, &mod, &off)) {
        f.mod = (int)mod;
        f.off = off;
    }
    programar(p, &f);
}

/* --- os2proc (D-155) ---------------------------------------------------------------- */

/* Live process of an OS/2 thread, or 0; one in pending release does not run (BUG-001). */
static struct os2exec_proc *proceso(const struct gen_caller *c)
{
    struct os2exec_proc *p = c->kind == GEN_KIND_OS2 ? os2exec_proc_de(&x, c->pid) : 0;

    return p != 0 && !p->liberando ? p : 0;
}

#define EXIT_THREAD 0u   /* fuentes.md, «DosExit»: action = 0 ends the thread */

static void fallo_hilo(struct os2exec_proc *p, const struct os2exec_error *e);

/*
 * DosExit (D-210, modified on 29 October 2026). EXIT_THREAD of a thread that
 * is not thread 1 ends only that thread (Spec S10, R9): the sequence of
 * os2exec_hilo_salir, then the replies to the waits for it and the drop of
 * its own pending token. EXIT_PROCESS, and EXIT_THREAD of thread 1, end the
 * process with result. The monitor of the thread does not return to the
 * guest after sending it.
 */
void os2proc_exit(const struct gen_caller *caller, uint32_t action, uint32_t result)
{
    struct os2exec_proc *p = proceso(caller);
    struct os2exec_respuesta r[OS2EXEC_MAX_HILOS];
    struct os2exec_hilo *h;
    struct os2exec_error e;
    struct os2sem_quien qs;
    uint64_t drop = 0;
    uint32_t n, i;

    if (p == 0)
        return;
    h = os2exec_hilo_de_tcb(p, caller->tid);
    if (action != EXIT_THREAD || h == 0 || h == &p->hilos[0]) {
#ifdef OS2_PRUEBA_SENAL
        uint32_t punto = prueba_tomar((uint32_t)(p - x.procs), PR_P8_ANTES, PR_P8_DESPUES);

        if (punto == PR_P8_ANTES)
            prueba_tecla("P8.antes", p);
        fin_exit(p, result);
        if (punto == PR_P8_DESPUES)
            prueba_tecla("P8.despues", p);
        return;
#else
        fin_exit(p, result);
        return;
#endif
    }
    qs.pid = pid_de(p);
    qs.tid = h->tid;
    qs.gen = h->generacion;   /* before os2exec_hilo_salir grows it */
    n = os2exec_hilo_salir(&x, p, caller->tid, r, &drop, &e);
    if (n == OS2EXEC_HILO_INTERNO) {
        fallo_hilo(p, &e);
        return;
    }
    for (i = 0; i < n; i++) {
        gen_os2proc_wait_thread_reply(r[i].ficha, 0, r[i].tid);
        espera1_respondida(r[i].ficha);
    }
    if (drop != 0)
        gen_defer_drop(drop);
    sem_hilo_fin(p, qs);   /* owner died for its mutexes (D-246, 1) */
}

uint32_t os2proc_thread_start(const struct gen_caller *caller, uint32_t *eip, uint32_t *esp, uint32_t *tib,
                              uint32_t *pgdir, uint32_t *tlm, uint32_t *env)
{
    struct os2exec_proc *p = proceso(caller);

    if (p == 0)
        return ERROR_INVALID_FUNCTION;
#ifdef OS2_MEDIDAS
    uint64_t llegada = ahora();
#endif
    if (os2exec_thread_start(p, caller->tid, eip, esp, tib, pgdir, tlm, env) != OS_OK) {
        fin_excepcion(p, TIPO_PROTOCOLO, 0, 0);
        return ERROR_INVALID_FUNCTION;
    }
#ifdef OS2_MEDIDAS
    /* The first thread_start of a child of DosExecPgm (Spec H7, R2): the end of its load. */
    if (pid_de(p) < GEN_MAX_TASKS && inicio_hijo[pid_de(p)] != 0) {
#ifdef OS2_MEDIDAS_DIFERIDAS
        medida_arranque(pid_de(p), llegada);
        inicio_hijo[pid_de(p)] = 0;
        return 0;
#endif
        kal42_puts("os2: medida arranque pid=");
        kal42_put_dec(pid_de(p));
        kal42_puts(" ns=");
        kal42_put_dec(llegada);
        kal42_puts(" desde_inicio_us=");
        kal42_put_dec((llegada - inicio_hijo[pid_de(p)]) / 1000);
        kal42_puts("\n");
        inicio_hijo[pid_de(p)] = 0;
    }
#endif
    return 0;
}

/*
 * Exception or unexpected exit reported by the monitor (D-89, D-90; Spec
 * H7b, R2: D-297 modifies D-90). The OS/2 server translates the cause
 * (arch_traducir, D-302) and decides, without any outgoing IPC (D-297, 3):
 * ACTION_DELIVER, with the number, the parameters and DOS_XCPT_ENTRY of the
 * DOSCALLS of the process, when the cause has a number, the chain of the
 * thread is not empty (pexchain), DOSCALLS has that entry and the process is
 * not ending (D-297, section 7 of the spec: an end in course answers
 * ACTION_TERMINATE); else ACTION_TERMINATE and the end of every exception,
 * with the translated number for the RESULTCODES. An empty chain has no
 * handler to tell, so the end is the same as without H7b [PROPIA]. kind 7
 * (KIND_INVALID_FRAME): the monitor could not write the frame of a delivery;
 * the end keeps the number of the original exception [PROV, D-299].
 */
#define END_OF_CHAIN 0xFFFFFFFFu   /* bsexcpt.h */

_Static_assert(ARCH_ACCESO_LECTURA == GEN_OS2PROC_ACCESS_READ && ARCH_ACCESO_ESCRITURA == GEN_OS2PROC_ACCESS_WRITE &&
                   ARCH_ACCESO_ESPACIO == GEN_OS2PROC_ACCESS_SPACE && ARCH_ACCESO_LIMITE == GEN_OS2PROC_ACCESS_LIMIT,
               "the values of acceso of arch.h are those of the IDL");

/* A little-endian u32 of datos at off, or 0 if datos is shorter. */
static uint32_t dato(const uint8_t *datos, uint32_t len, uint32_t off)
{
    if (datos == 0 || len < off + 4u)
        return 0;
    return (uint32_t)datos[off] | (uint32_t)datos[off + 1] << 8 | (uint32_t)datos[off + 2] << 16 |
           (uint32_t)datos[off + 3] << 24;
}

/* «os2: excepcion pid= kind= vector= error= addr= eip=», the start of the line of a
 * delivery or of an invalid frame (Spec H7b, R2); the caller ends it. */
static void log_excepcion(struct os2exec_proc *p, uint32_t kind, uint32_t vector, uint32_t error, uint32_t addr,
                          uint32_t eip)
{
    kal42_puts("os2: excepcion pid=");
    kal42_put_dec(pid_de(p));
    kal42_puts(" kind=");
    kal42_put_dec(kind);
    kal42_puts(" vector=");
    kal42_put_dec(vector);
    kal42_puts(" error=");
    kal42_put_hex(error);
    kal42_puts(" addr=");
    kal42_put_hex(addr);
    kal42_puts(" eip=");
    kal42_put_hex(eip);
}

uint32_t os2proc_exception(const struct gen_caller *caller, uint32_t kind, uint32_t vector, uint32_t error,
                           uint32_t eip, uint32_t addr, uint32_t eax, uint32_t ebx, uint32_t esp, const uint8_t *datos,
                           uint32_t datos_len, uint32_t *action, uint32_t *number, uint32_t *nparam, uint32_t *info0,
                           uint32_t *info1, uint32_t *entry)
{
    struct os2exec_proc *p = proceso(caller);
    const struct arch_falla f = { kind, vector, error, addr, dato(datos, datos_len, GEN_OS2PROC_DATOS_INSN_OFF),
                                  dato(datos, datos_len, GEN_OS2PROC_DATOS_ACCESO_OFF) };
    uint32_t pexchain = datos_len >= GEN_OS2PROC_DATOS_LEN ? dato(datos, datos_len, GEN_OS2PROC_DATOS_PEXCHAIN_OFF) : 0;
    struct arch_xcpt xc = { 0, 0, { 0, 0 } };
    uint32_t slot;
    int traducida;

    (void)eax;
    (void)ebx;
    (void)esp;

    *action = GEN_OS2PROC_ACTION_TERMINATE;
    *number = *nparam = *info0 = *info1 = *entry = 0;
    if (p == 0)
        return 0;
    slot = (uint32_t)(p - x.procs);
    if (kind == GEN_OS2PROC_KIND_INVALID_FRAME) {
        log_excepcion(p, kind, vector, error, addr, eip);
        kal42_puts(" -> marco invalido\n");
        fin_xcpt(p, XCPT_FIN_PILA, vector, eip);
        return 0;
    }
    traducida = arch_traducir(&f, &xc);
    if (traducida && pexchain != END_OF_CHAIN && p->eip_xcpt != 0 && !os2term_activa(&terms[slot]) &&
        !fines[slot].pendiente) {
        *action = GEN_OS2PROC_ACTION_DELIVER;
        *number = xc.numero;
        *nparam = xc.nparam;
        *info0 = xc.info[0];
        *info1 = xc.info[1];
        *entry = p->eip_xcpt;
        log_excepcion(p, kind, vector, error, addr, eip);
        kal42_puts(" -> entregar numero=");
        kal42_put_hex(xc.numero);
        kal42_puts(" info0=");
        kal42_put_hex(xc.info[0]);
        kal42_puts(" info1=");
        kal42_put_hex(xc.info[1]);
        kal42_puts("\n");
        return 0;
    }
    /* No line of its own (decision 6 of R2): the existing path logs «os2: fin …
     * motivo=excepcion» with the translated number in that same line. */
    fin_excepcion_v(p, kind, traducida ? xc.numero : 0, eip, 1);
    return 0;
}

/* Internal failure of a thread operation (lib/os2exec): «os2: hilo falla ...» and the end with tipo=5. */
static void fallo_hilo(struct os2exec_proc *p, const struct os2exec_error *e)
{
    kal42_puts("os2: hilo falla ");
    kal42_puts(os_status_name(e->estado));
    if (e->detalle != 0) {
        kal42_puts(" ");
        kal42_puts(e->detalle);
    }
    kal42_puts(" ");
    kal42_put_dec(e->valor);
    kal42_puts("\n");
    fin_excepcion(p, TIPO_INTERNO, 0, 0);
}

/* DosCreateThread (Spec S10, R7; D-208): the creator is the calling TCB. */
uint32_t os2proc_create_thread(const struct gen_caller *caller, uint32_t pfn, uint32_t param, uint32_t flag,
                               uint32_t stack, uint32_t *tid)
{
    struct os2exec_proc *p = proceso(caller);
    struct os2exec_error e;
    uint32_t r;

    *tid = 0;
    if (p == 0)
        return ERROR_NOT_ENOUGH_MEMORY;
    if (os2term_activa(&terms[p - x.procs]))
        return ERROR_INVALID_FUNCTION;   /* no new threads while terminating (D-250, 4; DLLTERM, case 10) */
    r = os2exec_crear_hilo(&x, p, caller->tid, pfn, param, flag, stack, tid, &e);
    if (r != OS2EXEC_HILO_INTERNO)
        return r;
    fallo_hilo(p, &e);
    return ERROR_NOT_ENOUGH_MEMORY;
}

/* DosResumeThread, limited (Spec S10, R7; D-208). */
uint32_t os2proc_resume_thread(const struct gen_caller *caller, uint32_t tid)
{
    struct os2exec_proc *p = proceso(caller);
    struct os2exec_error e;
    uint32_t r;

    if (p == 0)
        return ERROR_INVALID_THREADID;
    r = os2exec_reanudar_hilo(&x, p, tid, &e);
    if (r != OS2EXEC_HILO_INTERNO)
        return r;
    fallo_hilo(p, &e);
    return ERROR_INVALID_THREADID;
}

/* Deferral of the request in progress (D-200): ctx is its caller. */
static uint64_t guardar_espera(void *ctx)
{
    return ultima_ficha = gen_os2proc_wait_thread_defer((const struct gen_caller *)ctx);
}

/*
 * DosWaitThread (Spec S10, R8; D-209): deferred until the thread ends (R9).
 * With an error *ended is the input tid, so the guest keeps its *ptid.
 */
uint32_t os2proc_wait_thread(const struct gen_caller *caller, uint32_t tid, uint32_t option, uint32_t *ended)
{
    struct os2exec_proc *p = proceso(caller);
    const struct os2exec_diferir d = { guardar_espera, (void *)caller };
    struct os2exec_error e;
    uint32_t r;

    *ended = tid;
    if (p == 0)
        return ERROR_INVALID_THREADID;
    r = os2exec_esperar_hilo(&x, p, caller->tid, tid, option, &d, &e);
    if (r == OS2EXEC_ESPERA_DIFERIDA)
        senal_esperando(p, caller->tid, ESPERA1_HILO, tid, ultima_ficha);
    if (r != OS2EXEC_HILO_INTERNO)
        return r;   /* OS2EXEC_ESPERA_DIFERIDA is ignored: the generated demux does not answer */
    fallo_hilo(p, &e);
    return ERROR_INVALID_THREADID;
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
    {
        const struct fin f = { 1, FIN_INIT, ERROR_INIT_ROUTINE_FAILED, 0, (int)mod, 0, 0 };

        programar(p, &f);
    }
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

/*
 * term_next (Spec S13, R1): the next exit routine for thread 1, which reports
 * the one it just ran. Anything that does not match the server's copy is a
 * protocol failure (D-92): no more routines, phase 3.
 */
uint32_t os2proc_term_next(const struct gen_caller *caller, uint32_t hecha, uint32_t *kind, uint32_t *hmod,
                           uint32_t *entry)
{
    struct os2exec_proc *p = proceso(caller);
    uint32_t clase = OS2TERM_NINGUNA, id = 0;
    enum os2term_resultado r;

    *kind = OS2TERM_NINGUNA;
    *hmod = 0;
    *entry = 0;
    if (p == 0)
        return 0;
    if (os2exec_hilo_de_tcb(p, caller->tid) != &p->hilos[0])
        r = OS2TERM_PROTOCOLO;
    else
        r = os2term_siguiente(&terms[p - x.procs], hecha, &clase, &id);
    if (r != OS2TERM_PROTOCOLO && hecha != 0)
        rutina_ejecutada(p, hecha, 0);   /* the report matched the routine in progress */
    if (r == OS2TERM_OK && (*entry = os2exec_entrada_de_hmod(&x, id)) == 0)
        r = OS2TERM_PROTOCOLO;
    if (r == OS2TERM_PROTOCOLO) {
        *entry = 0;
        if (os2term_activa(&terms[p - x.procs]))
            programar_evento(p, EV_FALLO);
        return 0;
    }
    *kind = clase;
    *hmod = id;
    return 0;
}

/* term_done (Spec S13, R1): every routine ran; phase 3 after the reply. */
void os2proc_term_done(const struct gen_caller *caller)
{
    struct os2exec_proc *p = proceso(caller);

    if (p == 0 || !os2term_activa(&terms[p - x.procs]))
        return;
    if (os2exec_hilo_de_tcb(p, caller->tid) == &p->hilos[0] && os2term_terminar(&terms[p - x.procs]) == OS2TERM_OK)
        programar_evento(p, EV_LIBERAR);
    else
        programar_evento(p, EV_FALLO);
}

/* os2proc.ldt_objects (Spec H6b, R3): the list of the LDT of the process, from desde. */
uint32_t os2proc_ldt_objects(const struct gen_caller *caller, uint32_t desde, uint32_t *hay, uint32_t *indice,
                             uint32_t *addr, uint32_t *size, uint32_t *clase, uint32_t *dueno)
{
    struct os2exec_proc *p = proceso(caller);
    struct os2exec_ldt_obj o = { 0 };

    *indice = 0;
    *hay = p != 0 && os2exec_ldt_objeto(p, desde, indice, &o);
    *addr = o.dir;
    *size = o.tam;
    *clase = o.clase;
    *dueno = o.dueno;
    return 0;
}

/* os2proc.query_module_name (DosQueryModuleName; Spec H7, R1; D-288): «D:\<NAME>» and its zero. */
uint32_t os2proc_query_module_name(const struct gen_caller *caller, uint32_t hmod, uint8_t *name, uint32_t name_cap,
                                   uint32_t *name_len)
{
    struct os2exec_proc *p = proceso(caller);
    uint32_t st;

    *name_len = 0;
    if (p == 0)
        return ERROR_INVALID_HANDLE;
    st = os2exec_nombre_modulo(&x, p, hmod, (char *)name, name_cap, name_len);
    if (st == 0)
        *name_len += 1;   /* the zero goes to the guest too */
    return st;
}

/*
 * End of an exception that the chain of the calling thread did not resolve
 * (Spec H7b, R1; D-303, D-305), decided by the dispatcher of DOSCALLS
 * through its private operation. Causes: XCPT_FIN_SIN_RESOLVER after the
 * notice and the unwind [OBS BUSCAR, NOCONT_HIJO]; XCPT_FIN_REGISTRO, an
 * invalid registration record [PROV, D-305 (2)]; XCPT_FIN_ORDEN, the chain
 * out of order, a silent end with TC_EXIT and 0 [OBS DESORDEN, D-305 (1)];
 * XCPT_FIN_CONTEXTO, a context rejected by monitor.context [PROV, D-299].
 * Another cause breaks the private protocol: an internal end (D-92). It has
 * no reply: the monitor does not return to the guest. The process ends
 * through the path of every end (programar), so its exit routines run
 * (D-250) and a second end while one is scheduled changes nothing.
 */

void os2proc_xcpt_end(const struct gen_caller *caller, uint32_t cause, uint32_t number, uint32_t eip)
{
    struct os2exec_proc *p = proceso(caller);

    if (p == 0)
        return;
    switch (cause) {
    case XCPT_FIN_ORDEN:
        fin_exit(p, 0);
        return;
    case XCPT_FIN_SIN_RESOLVER:
    case XCPT_FIN_REGISTRO:
    case XCPT_FIN_CONTEXTO:
        fin_xcpt(p, cause, number, eip);
        return;
    default:
        kal42_puts("os2: xcpt_end causa invalida ");
        kal42_put_dec(cause);
        kal42_puts("\n");
        fin_excepcion(p, TIPO_INTERNO, eip, 0);
        return;
    }
}

/*
 * os2proc.max_fh (DosSetRelMaxFH; Spec H7, R3; decision of 29 November 2026):
 * the table of a process does not grow, so every delta gives its size.
 */
uint32_t os2proc_max_fh(const struct gen_caller *caller, uint32_t delta, uint32_t *total)
{
    (void)caller;
    (void)delta;
    *total = GEN_MAX_HANDLES;
    return 0;
}

/* DosSetSignalExceptionFocus (Spec H7b, R4; D-304), from the private stub of guest/doscalls/senales.c. */
uint32_t os2proc_signal_focus(const struct gen_caller *caller, uint32_t flag, uint32_t *times)
{
    struct os2exec_proc *p = proceso(caller);

    uint32_t r;

    *times = 0;
    if (p == 0)
        return ERROR_INVALID_FUNCTION;
    r = os2exec_foco_senales(p, flag, times);
    /* Spec H10, H10d, rule 2: the counter, and the place in the order with SIG_SETFOCUS. */
    if (r == 0)
        os2signal_focus(&senales, (uint32_t)(p - x.procs), *times, flag == SIG_SETFOCUS);
    return r;
}

static void senal_soltar(struct os2exec_proc *p, uint32_t signal, int ret);

/* DosAcknowledgeSignalException (Spec H7b, R4; D-304): since H10d (rule 4) it releases its type if held. */
uint32_t os2proc_ack_signal(const struct gen_caller *caller, uint32_t signal)
{
    struct os2exec_proc *p = proceso(caller);
    uint32_t r;

#ifdef OS2_PRUEBA_SENAL
    if (p != 0 && prueba_ack(p, signal))
        return 0;
#endif
    r = os2exec_confirmar_senal(signal);
    if (r == 0 && p != 0)
        senal_soltar(p, signal, 0);
    return r;
}

/* --- Signals (Spec H10, H10d, sections 1 to 3; D-348) ------------------------------------ */

static void tecla_atender(uint32_t count, uint32_t session);




static void senal_falla(const char *op, const struct os2exec_proc *p, enum os_status st)
{
    kal42_puts("os2: senal falla ");
    kal42_puts(op);
    kal42_puts(" pid=");
    kal42_put_dec(pid_de(p));
    kal42_puts(" ");
    kal42_puts(os_status_name(st));
    kal42_puts("\n");
}

/*
 * The mark of thread 1 of p in every server of the image that implements
 * interrupt (Spec H10, H10d, section 3: console, pipes and time; an image
 * without pipes has two), by ascending id: raise (on) or clear.
 */
static void marcas(const struct os2exec_proc *p, int on)
{
    uint32_t s;
    enum os_status st;

    for (s = 0; s < 32u; s++) {
        if ((GEN_IMPLEMENTS_INTERRUPT & (1u << s)) == 0)
            continue;
        st = on ? gen_interrupt_raise(s, p->proc, p->hilos[0].tcb) : gen_interrupt_clear(s, p->proc, p->hilos[0].tcb);
        if (st != OS_OK)
            senal_falla(on ? "interrupt.raise" : "interrupt.clear", p, st);
    }
}

/*
 * CANCEL_WAIT (rule 6): the wait of thread 1 of p inside os2 leaves its module,
 * unanswered, and os2 answers it 95. A synchronous DosExecPgm is never
 * cancelled (D-346, 3): the core does not ask for it.
 */
static void cancelar_espera(struct os2exec_proc *p)
{
    uint32_t k = (uint32_t)(p - x.procs);
    uint64_t f = 0;
    int ok = 0;

    switch (espera1[k].kind) {
    case ESPERA1_HIJO:
        f = espera1[k].ficha;
        if ((ok = os2hijos_interrupt(&hijos, f)) != 0)
            gen_os2proc_wait_child_reply(f, ERROR_INTERRUPT, 0, 0, 0);
        break;
    case ESPERA1_MUTEX: {
        const struct os2sem_ops o = ops_sem(0);

        if ((ok = os2sem_interrupt(&sems, k, os_procid_v(p->proc), hilo_uno(p), &o, &f)) != 0)
            gen_os2sem_request_mutex_reply(f, ERROR_INTERRUPT);
        break;
    }
    case ESPERA1_HILO:
        if ((ok = os2exec_interrupt_wait_thread(p, p->hilos[0].tcb, &f)) != 0)
            gen_os2proc_wait_thread_reply(f, ERROR_INTERRUPT, espera1[k].arg);
        break;
    default:
        break;
    }
    if (!ok || f != espera1[k].ficha) {
        kal42_puts("os2: senal falla cancelar pid=");
        kal42_put_dec(pid_de(p));
        kal42_puts(" espera=");
        kal42_put_dec(espera1[k].kind);
        kal42_puts("\n");
    }
    espera1[k].kind = ESPERA1_NINGUNA;
}

/*
 * Runs the effects of the core in their order (section 3): NOTIFY is
 * task.notify of thread 1, RAISE and CLEAR go to the three servers, CANCEL_WAIT
 * answers the wait inside os2, and REPLY is the answer of the request in
 * course (signal_take): *deliver 1 with the type in *signal (1 or 3), or 0.
 */
static void senal_efectos(const struct os2signal_effect *e, uint32_t n, uint32_t *deliver, uint32_t *signal)
{
    uint32_t i;

    for (i = 0; i < n; i++) {
        struct os2exec_proc *q = &x.procs[e[i].slot];
        enum os_status st;

        switch (e[i].kind) {
        case OS2SIGNAL_NOTIFY:
            if ((st = gen_task_notify(q->proc, q->hilos[0].tcb)) != OS_OK)
                senal_falla("task.notify", q, st);
            break;
        case OS2SIGNAL_RAISE:
            marcas(q, 1);
            break;
        case OS2SIGNAL_CLEAR:
            marcas(q, 0);
            break;
        case OS2SIGNAL_CANCEL_WAIT:
            cancelar_espera(q);
            break;
        case OS2SIGNAL_REPLY:
            if (deliver != 0 && e[i].reply == OS2SIGNAL_DELIVER) {
                *deliver = 1;
                *signal = e[i].sig == OS2SIGNAL_KILLPROC ? OS2SIGNAL_XCPT_KILLPROC : OS2SIGNAL_XCPT_INTR;
            }
            break;
        }
    }
}

/* Thread 1 (TCB tcb) of p waits now inside os2 with token ficha: the core may cancel it at once. */
static void senal_esperando(struct os2exec_proc *p, uint32_t tcb, enum espera1_kind kind, uint32_t arg,
                            uint64_t ficha)
{
    struct os2signal_effect e[OS2SIGNAL_MAX_EFFECTS(OS2EXEC_MAX_PROCS)];
    uint32_t k = (uint32_t)(p - x.procs), n;

    if (tcb != p->hilos[0].tcb || ficha == 0)
        return;
    espera1[k].kind = (uint8_t)kind;
    espera1[k].arg = arg;
    espera1[k].ficha = ficha;
    n = os2signal_wait(&senales, k, kind == ESPERA1_EXEC ? OS2SIGNAL_WAIT_EXEC : OS2SIGNAL_WAIT_INTERRUPTIBLE, e);
    senal_efectos(e, n, 0, 0);
#ifdef OS2_PRUEBA_SENAL
    if (kind != ESPERA1_EXEC && prueba_tomar(k, PR_P2, PR_P2) != 0)
        prueba_tecla("P2", p);
    /* P7 with DosWaitChild: os2 ends the child it waits for now, so that its
     * end comes after this deferral; the key comes in the turn of that end. */
    if (kind == ESPERA1_HIJO && (armado[k] == PR_P7_ANTES || armado[k] == PR_P7_DESPUES))
        matar(p, 0, arg);
#endif
}

/* A reply of a module answered ficha: if it was the wait of a thread 1, it is over for the core. */
static void espera1_respondida(uint64_t ficha)
{
    uint32_t k;

    for (k = 0; k < OS2EXEC_MAX_PROCS; k++) {
        if (espera1[k].kind != ESPERA1_NINGUNA && espera1[k].ficha == ficha) {
            espera1[k].kind = ESPERA1_NINGUNA;
            os2signal_wait_end(&senales, k);
        }
    }
}

/* The termination of p starts (rule 2): its signals are dropped and it is not a candidate. */
static void senal_terminando(struct os2exec_proc *p)
{
    uint32_t k = (uint32_t)(p - x.procs);

    os2signal_ending(&senales, k);
    espera1[k].kind = ESPERA1_NINGUNA;
}

/* Death of the mark by the end (section 3): with thread 1 stopped, before it restarts. */
static void senal_limpiar(struct os2exec_proc *p)
{
    marcas(p, 0);
}

/* The acknowledgement (ret 0) or the return of a handler (ret 1) of signal: only 1 and 3 have a type. */
static void senal_soltar(struct os2exec_proc *p, uint32_t signal, int ret)
{
    struct os2signal_effect e[OS2SIGNAL_MAX_EFFECTS(OS2EXEC_MAX_PROCS)];
    uint32_t n;

    if (signal != OS2SIGNAL_XCPT_INTR && signal != OS2SIGNAL_XCPT_KILLPROC)
        return;
    n = os2signal_release(&senales, (uint32_t)(p - x.procs),
                          signal == OS2SIGNAL_XCPT_INTR ? OS2SIGNAL_INTR : OS2SIGNAL_KILLPROC, ret, e);
    senal_efectos(e, n, 0, 0);
}

static void tecla_atender(uint32_t count, uint32_t session);

/* The notification of the break key (rule 1): text.break_take, then the core. */
static void teclas(void)
{
    uint32_t count = 0, session = 0;
    enum os_status st = gen_text_break_take(&count, &session);

    if (st != OS_OK) {
        kal42_puts("os2: senal falla text.break_take ");
        kal42_puts(os_status_name(st));
        kal42_puts("\n");
        return;
    }
    tecla_atender(count, session);
}

/* count keys of session through the core (rule 1), and their effects. */
static void tecla_atender(uint32_t count, uint32_t session)
{
    struct os2signal_effect e[OS2SIGNAL_MAX_EFFECTS(OS2EXEC_MAX_PROCS)];
    uint32_t n;

    if (count == 0)
        return;
    n = os2signal_key(&senales, count, session, e);
    kal42_puts("os2: senal tecla cuenta=");
    kal42_put_dec(count);
    kal42_puts(" sesion=");
    kal42_put_dec(session);
    kal42_puts(" efectos=");
    kal42_put_dec(n);
    kal42_puts("\n");
    senal_efectos(e, n, 0, 0);
}

/*
 * os2proc.signal_take (section 3): from the monitor of thread 1 after the
 * interrupt window. The core clears the marks before the reply. A process
 * whose DOSCALLS has no DOS_SIGNAL_ENTRY has no handler that can run: it
 * ends as rule 7 says, with codeTerminate 3 and codeResult 0.
 */
uint32_t os2proc_signal_take(const struct gen_caller *caller, uint32_t *deliver, uint32_t *signal, uint32_t *entry)
{
    struct os2signal_effect e[OS2SIGNAL_MAX_EFFECTS(OS2EXEC_MAX_PROCS)];
    struct os2exec_proc *p = proceso(caller);
    uint32_t n, d = 0, s = 0;

    *deliver = *signal = *entry = 0;
    if (p == 0 || caller->tid != p->hilos[0].tcb)
        return 0;
    n = os2signal_take(&senales, (uint32_t)(p - x.procs), e);
    senal_efectos(e, n, &d, &s);
    if (d == 0)
        return 0;
    kal42_puts("os2: senal entregar pid=");
    kal42_put_dec(pid_de(p));
    kal42_puts(" tipo=");
    kal42_put_dec(s);
    kal42_puts("\n");
    if (p->eip_signal == 0) {
        fin_xcpt(p, XCPT_FIN_SIN_RESOLVER, XCPT_SIGNAL_NUM, 0);
        return 0;
    }
    *deliver = 1;
    *signal = s;
    *entry = p->eip_signal;
    return 0;
}

/* os2proc.signal_return (rule 5): the monitor already loaded the context; the type is checked. */
uint32_t os2proc_signal_return(const struct gen_caller *caller, uint32_t signal)
{
    struct os2exec_proc *p = proceso(caller);

    if (p != 0 && caller->tid == p->hilos[0].tcb)
        senal_soltar(p, signal, 1);
    return 0;
}

/* --- Directories and paths (Spec H10, H10b; D-344) ------------------------------------- */

/*
 * The form of the path of an EXE for the log lines «os2: execpgm» and
 * «os2: medida execpgm», as before H10b: the name alone at the root of the
 * bootfs (D-149), the neutral path elsewhere (H10a). Its length in v.
 */
static uint32_t vista_de(const char *full, uint32_t len, char *v)
{
    uint32_t i, n;
    const char *vol = len >= 3 && full[0] >= 'A' && full[0] <= 'Z' ? mapa.volume[full[0] - 'A'] : 0;
    static const char bootfs[] = "bootfs";

    for (i = 3; i < len && full[i] != '\\'; i++)
        ;
    for (n = 0; vol != 0 && n < sizeof bootfs && vol[n] == bootfs[n]; n++)
        ;
    if (n == sizeof bootfs && i == len) {
        for (n = 0; n + 3 < len; n++)
            v[n] = full[n + 3];
        return n;
    }
    n = os2path_to_neutral(&mapa, full, len, v);
    if (n == 0) {
        for (n = 0; n < len; n++)
            v[n] = full[n];
    }
    return n;
}

/* A reason of the resolver as the APIRET of a directory or a pattern (fuentes.md, «H10b: the resolver of os2»). */
static uint32_t apiret_de_motivo(enum os2name_motivo m)
{
    switch (m) {
    case OS2NAME_UNIDAD:
        return ERROR_INVALID_DRIVE;
    case OS2NAME_CARACTER:
        return ERROR_INVALID_NAME;
    case OS2NAME_LARGO:
        return ERROR_FILENAME_EXCED_RANGE;
    case OS2NAME_VACIO:
    case OS2NAME_COMODIN:
        return ERROR_FILE_NOT_FOUND;
    case OS2NAME_DIRECTORIO:
        return ERROR_ACCESS_DENIED;
    default:
        return ERROR_PATH_NOT_FOUND;
    }
}

/*
 * A status of files as an APIRET of a directory: 3 for a path that does not
 * exist (D-344, 1); the others keep their own status, with the APIRET of the
 * status_map of DosOpen (api/doscalls.toml); 26 for any other, provisional.
 */
static uint32_t apiret_de_files(enum os_status st)
{
    switch (st) {
    case OS_OK:
        return 0;
    case OS_NOT_FOUND:
    case OS_PATH_NOT_FOUND:
    case OS_INVALID_ARGUMENT:
        return ERROR_PATH_NOT_FOUND;
    case OS_NO_VOLUME:
        return ERROR_INVALID_DRIVE;
    case OS_NAME_RANGE:
        return ERROR_FILENAME_EXCED_RANGE;
    case OS_INVALID_NAME:
        return ERROR_INVALID_NAME;
    case OS_ACCESS_DENIED:
        return ERROR_ACCESS_DENIED;
    case OS_BUSY:
        return ERROR_SHARING_VIOLATION;
    default:
        return ERROR_NOT_DOS_DISK;
    }
}

/* The first implementer of files (an image has at most one), or 32. */
static uint32_t servidor_files(void)
{
    static const uint32_t implementan = GEN_IMPLEMENTS_FILES;   /* a variable: -Wtype-limits with 0 */
    uint32_t s;

    for (s = 0; s < 32 && !(implementan & (1u << s)); s++)
        ;
    return s;
}

/*
 * A hold of the directory of the neutral path dir for p (Spec SG, R4): kind is
 * GEN_FILES_HOLD_DIRECTORY or GEN_FILES_HOLD_SEARCH. The APIRET, 3 for a path that
 * is not a directory.
 */
static uint32_t hold_dir(const struct os2exec_proc *p, uint32_t kind, const char *dir, uint32_t dlen, uint32_t *hold)
{
    uint32_t s = servidor_files();
    uint64_t file = 0, size = 0;

    *hold = 0;
    return s == 32 ? ERROR_PATH_NOT_FOUND   /* an image without files has no volumes */
                   : apiret_de_files(gen_files_hold(s, p->proc, kind, dir, dlen, hold, &file, &size));
}

static void release_hold(const struct os2exec_proc *p, uint32_t hold)
{
    uint32_t s = servidor_files();

    if (hold != 0 && s != 32)
        (void)gen_files_release(s, p->proc, hold);
}

/* The neutral path of the current directory of row k of cwd, in out; 0 for a root or a row without a letter. */
static uint32_t current_dir(const struct os2path_cwd *cwd, uint32_t k, char *out)
{
    char full[OS2PATH_FULL_MAX];
    uint32_t d, i;

    for (d = 0; d < OS2PATH_DRIVES && cwd->slot[d] != k; d++)
        ;
    if (d == OS2PATH_DRIVES || cwd->len[k] == 0)
        return 0;
    full[0] = (char)('A' + d);
    full[1] = ':';
    full[2] = '\\';
    for (i = 0; i < cwd->len[k]; i++)
        full[3 + i] = cwd->dir[k][i];
    return os2path_to_neutral(&mapa, full, 3 + i, out);
}

/*
 * The drives and the searches of a new process q (D-344, 2): a copy of the
 * drives of its parent p at the call of DosExecPgm, or C:\ without one; no
 * search open. q takes its own holds of the directories that it inherits (Spec
 * SG, 4.4), while p still has the ones that keep them. If one fails, because of
 * the device, q has the directory without that protection, and COM2 says it.
 */
static void estado_inicial(const struct os2exec_proc *q, const struct os2exec_proc *p)
{
    uint32_t k = (uint32_t)(q - x.procs), i, n;
    char neutral[OS2PATH_NEUTRAL_MAX];

    if (p != 0)
        cwds[k] = cwds[p - x.procs];
    else if (os2path_cwd_init(&cwds[k], &mapa) != 0)
        kal42_puts("os2: mapa de unidades sin C:\n");   /* not reached: stubgen refuses it */
    os2find_init(&finds[k]);
    for (i = 0; i < OS2PATH_MAPPED_MAX; i++) {
        cwd_holds[k][i] = 0;
        if ((n = current_dir(&cwds[k], i, neutral)) != 0 &&
            hold_dir(q, GEN_FILES_HOLD_DIRECTORY, neutral, n, &cwd_holds[k][i]) != 0) {
            kal42_puts("os2: directorio actual sin retener pid=");
            kal42_put_dec(pid_de(q));
            kal42_puts("\n");
        }
    }
}

/*
 * 1 if a process has its current directory, in any drive, at the neutral path
 * top or, if below is not 0, below it (Spec SG, 4.4). It only chooses the APIRET
 * of a change that files refused.
 */
static int is_current_dir(const char *top, uint32_t tlen, int below)
{
    char neutral[OS2PATH_NEUTRAL_MAX];
    uint32_t k, i, n;

    for (k = 0; k < OS2EXEC_MAX_PROCS; k++) {
        for (i = 0; i < OS2PATH_MAPPED_MAX; i++) {
            if (cwd_holds[k][i] != 0 && (n = current_dir(&cwds[k], i, neutral)) != 0 &&
                os2path_below(neutral, n, top, tlen) && (below || os2path_below(top, tlen, neutral, n)))
                return 1;
        }
    }
    return 0;
}

/* The operations of files for lib/os2name/os2find; ctx is the process. */
static uint32_t hold_search(void *ctx, const char *dir, uint32_t dlen, uint32_t *hold)
{
    return hold_dir(ctx, GEN_FILES_HOLD_SEARCH, dir, dlen, hold);
}

static void release_search(void *ctx, uint32_t hold)
{
    release_hold(ctx, hold);
}

static uint32_t listar(void *ctx, uint32_t hold, uint32_t *cursor, struct os2find_entry *e, uint32_t *end)
{
    const struct os2exec_proc *p = ctx;
    uint32_t s = servidor_files(), next = *cursor;
    uint8_t nombre[OS2FIND_NAME_MAX];
    enum os_status st;

    *end = 1;
    if (s == 32)
        return ERROR_PATH_NOT_FOUND;   /* an image without files has no volumes */
    st = gen_files_list(s, p->proc, hold, *cursor, "", 0, &next, end, &e->attr, &e->size, &e->allocated, &e->valid,
                        &e->written, nombre, sizeof nombre, &e->name_len);
    if (st != OS_OK)
        return apiret_de_files(st);
    for (uint32_t i = 0; i < e->name_len && i < OS2FIND_NAME_MAX; i++)
        e->name[i] = (char)nombre[i];
    *cursor = next;
    return 0;
}

static struct os2find_ops find_ops(struct os2exec_proc *p)
{
    struct os2find_ops o = { p, hold_search, listar, release_search };

    return o;
}

/* os2proc.resolve (D-344, 1): the name of DosOpen, from the monitor. */
uint32_t os2proc_resolve(const struct gen_caller *caller, uint32_t use, const uint8_t *name, uint32_t name_len,
                         uint32_t *reason, uint8_t *path, uint32_t path_cap, uint32_t *path_len)
{
    struct os2exec_proc *p = proceso(caller);
    char full[OS2PATH_FULL_MAX], neutra[OS2PATH_NEUTRAL_MAX];
    uint32_t flen = 0, n, i;
    enum os2name_motivo m;

    *reason = OS2NAME_FALLA;
    *path_len = 0;
    if (p == 0 || use > OS2PATH_PATTERN)
        return ERROR_INVALID_FUNCTION;   /* not an OS/2 thread: the monitor reports an internal error */
    m = os2path_resolve(&mapa, &cwds[p - x.procs], (const char *)name, name_len, (enum os2path_use)use, full, &flen);
    if (m != OS2NAME_OK) {
        *reason = (uint32_t)m;
        return 0;
    }
    n = os2path_to_neutral(&mapa, full, flen, neutra);
    if (n == 0 || n > path_cap) {
        *reason = OS2NAME_LARGO;   /* not reached: OS2PATH_NEUTRAL_MAX is 264 */
        return 0;
    }
    for (i = 0; i < n; i++)
        path[i] = (uint8_t)neutra[i];
    *path_len = n;
    *reason = OS2NAME_OK;
    return 0;
}

/*
 * DosSetCurrentDir (D-344, 1): resolve, hold the new directory in files, which
 * checks it, change, and release the old one (Spec SG, 4.4). The root is only
 * checked.
 */
uint32_t os2proc_set_current_dir(const struct gen_caller *caller, const uint8_t *name, uint32_t name_len)
{
    struct os2exec_proc *p = proceso(caller);
    char full[OS2PATH_FULL_MAX], neutra[OS2PATH_NEUTRAL_MAX];
    uint32_t flen = 0, n, dir = 0, hold = 0, old, k, slot, r;
    enum os2name_motivo m;

    if (p == 0)
        return ERROR_PATH_NOT_FOUND;
    k = (uint32_t)(p - x.procs);
    m = os2path_resolve(&mapa, &cwds[p - x.procs], (const char *)name, name_len, OS2PATH_DIRECTORY, full, &flen);
    if (m != OS2NAME_OK)
        return apiret_de_motivo(m);
    if ((n = os2path_to_neutral(&mapa, full, flen, neutra)) == 0)
        return ERROR_PATH_NOT_FOUND;
    r = flen <= 3 ? apiret_de_files(x.ops->files_existe(x.ops->ctx, neutra, n, &dir))
                  : hold_dir(p, GEN_FILES_HOLD_DIRECTORY, neutra, n, &hold);   /* 3 for a file (observed) */
    if (r != 0)
        return r;
    os2path_set_dir(&cwds[k], full, flen);
    slot = cwds[k].slot[full[0] - 'A'];   /* a mapped letter, in upper case: the resolver gave it */
    old = cwd_holds[k][slot];
    cwd_holds[k][slot] = hold;
    release_hold(p, old);
    return 0;
}

/* DosQueryCurrentDir: DOSCALLS applies the rules of the buffer (guest/doscalls/dirs.c). */
uint32_t os2proc_query_current_dir(const struct gen_caller *caller, uint32_t disk, uint8_t *dir, uint32_t dir_cap,
                                   uint32_t *dir_len)
{
    struct os2exec_proc *p = proceso(caller);
    const char *d = 0;
    uint32_t n = 0, r, i;

    *dir_len = 0;
    if (p == 0)
        return ERROR_INVALID_DRIVE;
    if ((r = os2path_query_dir(&cwds[p - x.procs], disk, &d, &n)) != 0)
        return r;
    if (n + 1u > dir_cap)
        return ERROR_INVALID_DRIVE;   /* not reached: the IDL gives 257 bytes */
    for (i = 0; i < n; i++)
        dir[i] = (uint8_t)d[i];
    dir[n] = 0;   /* the NUL: DOSCALLS takes its length from it */
    *dir_len = n + 1u;
    return 0;
}

uint32_t os2proc_query_current_disk(const struct gen_caller *caller, uint32_t *disk, uint32_t *logical)
{
    struct os2exec_proc *p = proceso(caller);
    uint32_t i;

    *logical = 0;
    for (i = 0; i < OS2PATH_DRIVES; i++)
        *logical |= mapa.volume[i] != 0 ? 1u << i : 0;
    *disk = p != 0 ? os2path_query_disk(&cwds[p - x.procs]) : 3u;
    return 0;
}

uint32_t os2proc_set_default_disk(const struct gen_caller *caller, uint32_t disk)
{
    struct os2exec_proc *p = proceso(caller);

    return p == 0 ? ERROR_INVALID_DRIVE : os2path_set_disk(&cwds[p - x.procs], &mapa, disk);
}

/* DosFindFirst (D-344, 4): the pattern resolved; its directory goes to files, its last component is the pattern. */
/*
 * The records of a search are built here, not in the reply segment: every
 * files.list of os2find is a nested IPC whose reply reuses the segment
 * buffers of this server, so records written there would be overwritten by
 * the next entry listed (the same reason as the copy of D-292, 3). Static: a
 * single loop (D-201). They are copied to the reply after the last call.
 */
static uint8_t registros[GEN_MAX_BYTES];

static void copiar_registros(uint8_t *records, uint32_t cap, uint32_t len)
{
    uint32_t i;

    for (i = 0; i < len && i < cap; i++)
        records[i] = registros[i];
}

uint32_t os2proc_find_first(const struct gen_caller *caller, uint32_t hdir, uint32_t attr, uint32_t room, uint32_t max,
                            const uint8_t *pattern, uint32_t pattern_len, uint32_t *handle, uint32_t *count,
                            uint8_t *records, uint32_t records_cap, uint32_t *records_len)
{
    struct os2exec_proc *p = proceso(caller);
    char full[OS2PATH_FULL_MAX], neutra[OS2PATH_NEUTRAL_MAX];
    uint32_t flen = 0, base, n, r;
    struct os2find_ops ops;
    enum os2name_motivo m;

    *handle = 0;
    *count = 0;
    *records_len = 0;
    if (p == 0)
        return ERROR_INVALID_HANDLE;
    m = os2path_resolve(&mapa, &cwds[p - x.procs], (const char *)pattern, pattern_len, OS2PATH_PATTERN, full, &flen);
    if (m != OS2NAME_OK)
        return apiret_de_motivo(m);
    for (base = flen; base > 3 && full[base - 1] != '\\'; base--)
        ;
    /* The directory: «X:\» for the root, else without the last separator. */
    if ((n = os2path_to_neutral(&mapa, full, base > 3 ? base - 1 : 3, neutra)) == 0)
        return ERROR_PATH_NOT_FOUND;
    if (records_cap > sizeof registros)
        records_cap = sizeof registros;
    ops = find_ops(p);
    r = os2find_first(&finds[p - x.procs], &ops, neutra, n, full + base, flen - base, attr, hdir, room, max,
                      registros, records_cap, records_len, count, handle);
    copiar_registros(records, records_cap, *records_len);
    return r;
}

uint32_t os2proc_find_next(const struct gen_caller *caller, uint32_t hdir, uint32_t room, uint32_t max,
                           uint32_t *count, uint8_t *records, uint32_t records_cap, uint32_t *records_len)
{
    struct os2exec_proc *p = proceso(caller);
    struct os2find_ops ops;
    uint32_t r;

    *count = 0;
    *records_len = 0;
    if (p == 0)
        return ERROR_INVALID_HANDLE;
    if (records_cap > sizeof registros)
        records_cap = sizeof registros;
    ops = find_ops(p);
    r = os2find_next(&finds[p - x.procs], &ops, hdir, room, max, registros, records_cap, records_len, count);
    copiar_registros(records, records_cap, *records_len);
    return r;
}

uint32_t os2proc_find_close(const struct gen_caller *caller, uint32_t hdir)
{
    struct os2exec_proc *p = proceso(caller);

    struct os2find_ops ops = find_ops(p);

    return p == 0 ? ERROR_INVALID_HANDLE : os2find_close(&finds[p - x.procs], &ops, hdir);
}

/* --- File management (Spec SG, R2; D-352) ----------------------------------------------- */

/*
 * The object that the name (len bytes) of the process p names, as the neutral
 * path of files in neutral, and its drive letter in *drive. Its length, or 0
 * with the reason in *m.
 */
static uint32_t resolve_object(const struct os2exec_proc *p, const uint8_t *name, uint32_t len, char *neutral,
                               char *drive, enum os2name_motivo *m)
{
    char full[OS2PATH_FULL_MAX];
    uint32_t flen = 0, n;

    *m = os2path_resolve(&mapa, &cwds[p - x.procs], (const char *)name, len, OS2PATH_OBJECT, full, &flen);
    if (*m != OS2NAME_OK)
        return 0;
    if ((n = os2path_to_neutral(&mapa, full, flen, neutral)) == 0)
        *m = OS2NAME_RUTA;   /* not reached: the resolver gives a mapped letter */
    *drive = full[0];
    return n;
}

/* DosDelete and DosForceDelete. The APIRETs are those of the column «Delete» of Spec SG, 5. */
uint32_t os2proc_delete_file(const struct gen_caller *caller, const uint8_t *name, uint32_t name_len)
{
    struct os2exec_proc *p = proceso(caller);
    char neutral[OS2PATH_NEUTRAL_MAX], drive;
    uint32_t n, s = servidor_files();
    enum os2name_motivo m;
    enum os_status st;

    if (p == 0 || s == 32 || os2path_is_device((const char *)name, name_len))   /* a device: inferred */
        return ERROR_PATH_NOT_FOUND;
    if ((n = resolve_object(p, name, name_len, neutral, &drive, &m)) == 0)
        return m == OS2NAME_CARACTER || m == OS2NAME_LARGO ? apiret_de_motivo(m) : ERROR_PATH_NOT_FOUND;
    st = gen_files_remove(s, (const uint8_t *)neutral, n);
    if (st == OS_NOT_FOUND)
        return ERROR_FILE_NOT_FOUND;
    return st == OS_NO_VOLUME ? ERROR_PATH_NOT_FOUND : apiret_de_files(st);
}

/*
 * DosCreateDir (Spec SG, R4). The APIRETs are those of the column «Make dir.» of
 * Spec SG, 5: every name that is not good gives 3, but a long one.
 */
uint32_t os2proc_create_dir(const struct gen_caller *caller, const uint8_t *name, uint32_t name_len)
{
    struct os2exec_proc *p = proceso(caller);
    char neutral[OS2PATH_NEUTRAL_MAX], drive;
    uint32_t n, s = servidor_files();
    enum os2name_motivo m;
    enum os_status st;

    if (p == 0 || s == 32 || os2path_is_device((const char *)name, name_len))   /* a device: inferred */
        return ERROR_PATH_NOT_FOUND;
    if ((n = resolve_object(p, name, name_len, neutral, &drive, &m)) == 0)
        return m == OS2NAME_LARGO ? ERROR_FILENAME_EXCED_RANGE : ERROR_PATH_NOT_FOUND;
    st = gen_files_make_dir(s, (const uint8_t *)neutral, n);
    switch (st) {
    case OS_ALREADY_EXISTS:
        return ERROR_ACCESS_DENIED;
    case OS_NOT_SUPPORTED:
        return ERROR_INVALID_FUNCTION;   /* provisional: a volume without directories */
    case OS_DIRECTORY_FULL:
        return ERROR_CANNOT_MAKE;
    case OS_NO_MEMORY:
        return ERROR_DISK_FULL;          /* observed: H10SH R3, MD in the root */
    case OS_NO_VOLUME:
    case OS_INVALID_NAME:
        return ERROR_PATH_NOT_FOUND;
    default:
        return apiret_de_files(st);
    }
}

/*
 * DosDeleteDir (Spec SG, R4): the column «Remove dir.» of Spec SG, 5. files says
 * that a directory is held, and the table of current directories says if that is
 * the reason of 16. A name that ends in «.» or «..» gives 5 and removes nothing
 * [OBS SG R1, d.dot], also if the directory is empty.
 */
uint32_t os2proc_delete_dir(const struct gen_caller *caller, const uint8_t *name, uint32_t name_len)
{
    struct os2exec_proc *p = proceso(caller);
    char neutral[OS2PATH_NEUTRAL_MAX], drive;
    uint32_t n, dir = 0, s = servidor_files();
    enum os2name_motivo m;
    enum os_status st;

    if (p == 0 || s == 32 || os2path_is_device((const char *)name, name_len))   /* a device: observed */
        return ERROR_PATH_NOT_FOUND;
    if ((n = resolve_object(p, name, name_len, neutral, &drive, &m)) == 0)
        return m == OS2NAME_LARGO ? ERROR_FILENAME_EXCED_RANGE : ERROR_PATH_NOT_FOUND;
    if (os2path_ends_in_dots((const char *)name, name_len)) {
        st = x.ops->files_existe(x.ops->ctx, neutral, n, &dir);
        return st == OS_OK ? ERROR_ACCESS_DENIED : apiret_de_files(st);
    }
    st = gen_files_remove_dir(s, (const uint8_t *)neutral, n);
    switch (st) {
    case OS_BUSY:
        return is_current_dir(neutral, n, 0) ? ERROR_CURRENT_DIRECTORY : ERROR_ACCESS_DENIED;
    case OS_NOT_EMPTY:
        return ERROR_ACCESS_DENIED;
    case OS_NO_VOLUME:
    case OS_INVALID_NAME:
        return ERROR_PATH_NOT_FOUND;
    default:
        return apiret_de_files(st);
    }
}

static void put_le(uint8_t *b, uint64_t v, uint32_t bytes)
{
    uint32_t i;

    for (i = 0; i < bytes; i++)
        b[i] = (uint8_t)(v >> (8u * i));
}

/* DosQueryPathInfo: the column «Query» of Spec SG, 5. DOSCALLS builds the structure of the program. */
uint32_t os2proc_stat_path(const struct gen_caller *caller, const uint8_t *name, uint32_t name_len, uint8_t *record,
                           uint32_t record_cap, uint32_t *record_len)
{
    struct os2exec_proc *p = proceso(caller);
    char neutral[OS2PATH_NEUTRAL_MAX], drive;
    uint32_t n, s = servidor_files(), attr = 0, valid = 0, i;
    uint64_t v[5] = { 0, 0, 0, 0, 0 };   /* size, allocated, created, accessed and written */
    enum os2name_motivo m;
    enum os_status st;

    *record_len = 0;
    if (p == 0 || s == 32)
        return ERROR_PATH_NOT_FOUND;
    if (os2path_is_device((const char *)name, name_len))
        return ERROR_INVALID_ACCESS;   /* observed: 12 */
    if ((n = resolve_object(p, name, name_len, neutral, &drive, &m)) == 0)
        return m == OS2NAME_COMODIN ? ERROR_INVALID_PATH : apiret_de_motivo(m);
    st = gen_files_stat(s, (const uint8_t *)neutral, n, &attr, &valid, &v[0], &v[1], &v[2], &v[3], &v[4]);
    if (st != OS_OK)
        return st == OS_NOT_FOUND ? ERROR_FILE_NOT_FOUND : apiret_de_files(st);
    if (record_cap < 48u)
        return ERROR_NOT_DOS_DISK;   /* not reached: the IDL gives 48 bytes */
    /* Written after the last IPC, which reuses the segment of record (see registros). */
    put_le(record, attr, 4);
    put_le(record + 4, valid, 4);
    for (i = 0; i < 5; i++)
        put_le(record + 8 + 8 * i, v[i], 8);
    *record_len = 48u;
    return 0;
}

/*
 * DosMove (Spec SG, R3). The APIRETs are those of the column «Move» of Spec SG,
 * 5: every name that is not good gives 3, but a long one. Two drives give 17
 * by their letters, also if both show the same volume. files gives one answer
 * for everything in use: 251 for a current directory, of any process, 5 for a
 * directory with an open file below it, and 32 for a file (Spec SG, R4).
 */
uint32_t os2proc_move_file(const struct gen_caller *caller, const uint8_t *old, uint32_t old_len, const uint8_t *new,
                           uint32_t new_len)
{
    struct os2exec_proc *p = proceso(caller);
    char from[OS2PATH_NEUTRAL_MAX], to[OS2PATH_NEUTRAL_MAX], from_drive = 0, to_drive = 0;
    uint32_t n, t = 0, dir = 0, s = servidor_files();
    enum os2name_motivo m;
    enum os_status st;

    if (p == 0 || s == 32 || os2path_is_device((const char *)old, old_len) ||
        os2path_is_device((const char *)new, new_len))   /* a device: inferred */
        return ERROR_PATH_NOT_FOUND;
    if ((n = resolve_object(p, old, old_len, from, &from_drive, &m)) == 0 ||
        (t = resolve_object(p, new, new_len, to, &to_drive, &m)) == 0)
        return m == OS2NAME_LARGO ? ERROR_FILENAME_EXCED_RANGE : ERROR_PATH_NOT_FOUND;
    if (from_drive != to_drive)
        return ERROR_NOT_SAME_DEVICE;
    st = gen_files_rename(s, (const uint8_t *)from, n, (const uint8_t *)to, t);
    switch (st) {
    case OS_NOT_FOUND:
        return ERROR_FILE_NOT_FOUND;
    case OS_ALREADY_EXISTS:
        return ERROR_ACCESS_DENIED;
    case OS_NOT_SUPPORTED:
        return ERROR_INVALID_FUNCTION;   /* provisional: another directory (R3b) */
    case OS_INVALID_REQUEST:
        return ERROR_CIRCULARITY_REQUESTED;
    case OS_BUSY:
        if (is_current_dir(from, n, 1))
            return ERROR_DIRECTORY_IN_CDS;
        return x.ops->files_existe(x.ops->ctx, from, n, &dir) == OS_OK && dir ? ERROR_ACCESS_DENIED
                                                                              : ERROR_SHARING_VIOLATION;
    case OS_NO_VOLUME:
    case OS_INVALID_NAME:
        return ERROR_PATH_NOT_FOUND;
    default:
        return apiret_de_files(st);
    }
}

static uint64_t get_le(const uint8_t *b, uint32_t bytes)
{
    uint64_t v = 0;

    while (bytes-- > 0)
        v = v << 8 | b[bytes];
    return v;
}

/* DosSetPathInfo: the column «Set» of Spec SG, 5. DOSCALLS checked the values of the program. */
uint32_t os2proc_set_path(const struct gen_caller *caller, const uint8_t *name, uint32_t name_len,
                          const uint8_t *record, uint32_t record_len)
{
    struct os2exec_proc *p = proceso(caller);
    char neutral[OS2PATH_NEUTRAL_MAX], drive;
    uint32_t n, s = servidor_files();
    enum os2name_motivo m;
    enum os_status st;

    if (record_len != 32u)
        return ERROR_INVALID_PARAMETER;   /* not reached: DOSCALLS gives FILE_CHANGE */
    if (p == 0 || s == 32)
        return ERROR_PATH_NOT_FOUND;
    if (os2path_is_device((const char *)name, name_len))
        return ERROR_INVALID_ACCESS;   /* observed: 12 */
    if ((n = resolve_object(p, name, name_len, neutral, &drive, &m)) == 0)
        return m == OS2NAME_COMODIN ? ERROR_INVALID_PATH : apiret_de_motivo(m);
    st = gen_files_set_stat(s, GEN_OBJREF_MODE_WRITE | GEN_OBJREF_MODE_DENY_READ | GEN_OBJREF_MODE_DENY_WRITE,
                            (uint32_t)get_le(record, 4), (uint32_t)get_le(record + 4, 4), get_le(record + 8, 8),
                            get_le(record + 16, 8), get_le(record + 24, 8), (const uint8_t *)neutral, n);
    switch (st) {
    case OS_NOT_FOUND:
        return ERROR_FILE_NOT_FOUND;
    case OS_NOT_SUPPORTED:
        return ERROR_INVALID_FUNCTION;   /* provisional: a volume without metadata */
    case OS_INVALID_ARGUMENT:
        return ERROR_INVALID_PARAMETER;  /* the directory attribute for a file */
    default:
        return apiret_de_files(st);
    }
}

/* --- Child processes (Spec H7, R2; D-26, D-203, D-286, D-290 to D-292) ------------------ */

#define EXEC_MODO_MAX 6u          /* EXEC_ASYNCRESULTDB, the last mode of bsedos.h */

/*
 * The copy of the block (D-292, 3): the first step of the handler, before any
 * IPC; everything after it uses only this copy. Static: a single loop
 * (D-201), and nothing keeps a pointer to it once the handler returns.
 */
static uint8_t copia_bloque[16384];

/*
 * objname for the guest (D-203, precision of 21 December 2026): s, n bytes,
 * and its zero, cut at cap (cbObjname): at most cap - 1 bytes and the zero;
 * nothing with cap 0.
 */
static void poner_objeto(uint8_t *obj, uint32_t cap, uint32_t *len, const char *s, uint32_t n)
{
    uint32_t i;

    *len = 0;
    if (cap == 0)
        return;
    for (i = 0; i < n && i + 1 < cap; i++)
        obj[i] = (uint8_t)s[i];
    obj[i++] = 0;
    *len = i;
}

static void log_execpgm_falla(uint32_t apiret, const char *detalle)
{
    kal42_puts("os2: execpgm falla apiret=");
    kal42_put_dec(apiret);
    kal42_puts(" ");
    kal42_puts(detalle);
    kal42_puts("\n");
}

/*
 * The line of a 21 (D-203, precision of 22 December 2026): the operation of
 * files, its status, IO_ERROR or CORRUPT, which stay distinct in COM2, and
 * the full path that failed (n bytes; lib/os2exec composes the text).
 */
static void log_execpgm_dispositivo(const char *op, enum os_status st, const char *ruta, uint32_t n)
{
    char linea[16 + OS2EXEC_MAX_RUTA + 32];

    (void)os2exec_linea_dispositivo(op, st, ruta, n, linea, sizeof linea);
    log_execpgm_falla(ERROR_NOT_READY, linea);
}

/*
 * The child of a load whose imports failed (D-203): created and ended
 * already, with TC_HARDERROR and 14. EXEC_SYNC answers with its codes at
 * once; the others get its PID, and its node ends at once (with a result to
 * collect only with EXEC_ASYNCRESULT).
 */
static uint32_t hijo_harderror(struct os2exec_proc *padre, uint32_t modo, os_procid_t proc, uint32_t *terminate,
                               uint32_t *result)
{
    struct os2hijos_respuesta r[OS2HIJOS_ESPERAS + 1];

    if (modo == OS2HIJOS_EXEC_SYNC || os_procid_v(proc) == 0) {
        *terminate = TC_HARDERROR;
        *result = RESULT_HARDERROR;
        return 0;
    }
    if (os2hijos_alta(&hijos, os_procid_v(padre->proc), os_procid_v(proc), os_procid_index(proc), modo) != 0)
        return ERROR_NO_PROC_SLOTS;
    responder_hijos(r, os2hijos_fin(&hijos, os_procid_v(proc), TC_HARDERROR, RESULT_HARDERROR, r));
    *terminate = os_procid_index(proc);
    *result = 0;
    return 0;
}

#ifdef OS2_MEDIDAS
/*
 * One load of DosExecPgm (Spec H7, R2), with both instants taken before
 * writing on COM2:
 *   os2: medida execpgm <NAME> pid=<child> inicio_ns=<t> fin_ns=<t>
 *        retenciones=<n> <part>=<n>/<ns> ...
 *   os2: medida impresion_ns=<n>
 * inicio is the reception of os2proc.exec_pgm and fin the end of
 * os2exec_crear (thread 1 started, before the reply); every part gives its
 * calls and their total ns; the second line is the time of writing the first.
 */
#ifdef OS2_MEDIDAS_DIFERIDAS
static void medida_execpgm(const char *nombre, uint32_t n, uint64_t desde, uint64_t fin, uint32_t pid,
                           uint32_t retenciones, uint32_t padre, uint32_t seq)
{
    struct medida_carga *c;
    uint32_t i;

    if (m_ncargas >= MEDIDAS_CARGAS) {
        m_perdidas++;
        return;
    }
    c = &m_cargas[m_ncargas++];
    for (i = 0; i < n && i < sizeof c->nombre; i++)
        c->nombre[i] = nombre[i];
    c->nombre_len = i;
    c->pid = pid;
    c->padre = padre;
    c->seq = seq;
    c->retenciones = retenciones;
    c->inicio = desde;
    c->fin = fin;
    c->tras_log = fin;
    c->arranque = 0;
    for (i = 0; i < PARTES; i++) {
        c->ns[i] = parte_ns[i];
        c->n[i] = parte_n[i];
    }
    c->reserva_uso = x.reserva_uso;
    c->reserva_pico = x.reserva_pico;
    c->nmod = x.nmod;
    c->lecturas = x.lecturas;
    c->bytes_leidos = x.bytes_leidos;
}

/* The instant after the line «os2: execpgm» of the last load (production, D-201). */
static void medida_tras_log(void)
{
    if (m_ncargas > 0)
        m_cargas[m_ncargas - 1].tras_log = ahora();
}

/*
 * The deferred measures, once, when the startup ends:
 *   os2: medida execpgm <NAME> pid=<n> padre=<n> seq=<n> inicio_ns=<t> fin_ns=<t>
 *        tras_log_ns=<t> arranque_ns=<t> retenciones=<n> <part>=<n>/<ns> ...
 *   os2: medida query_sysinfo pid=<n> seq=<n> recepcion_ns=<t> atencion_ns=<n>
 *   os2: medida reserva pid=<n> seq=<n> uso=<bytes> pico=<bytes> tam=<bytes>
 *        modulos=<n> lecturas=<n> bytes=<n>
 *   os2: medida perdidas=<n> impresion_ns=<n>
 * impresion_ns is the time of writing the first execpgm line. The reserve
 * line (Spec H10, H10a) gives, after every load, the use and peak of the
 * reserve of modules, the entries of the registry, and the files.read calls
 * and bytes since boot.
 */
static void medidas_escribir(void)
{
    uint64_t t0 = 0, impresion = 0;
    uint32_t i, k;

    for (i = 0; i < m_ncargas; i++) {
        const struct medida_carga *c = &m_cargas[i];

        if (i == 0)
            t0 = ahora();
        kal42_puts("os2: medida execpgm ");
        for (k = 0; k < c->nombre_len; k++) {
            char ch[2] = { c->nombre[k], 0 };

            kal42_puts(ch);
        }
        kal42_puts(" pid=");
        kal42_put_dec(c->pid);
        kal42_puts(" padre=");
        kal42_put_dec(c->padre);
        kal42_puts(" seq=");
        kal42_put_dec(c->seq);
        kal42_puts(" inicio_ns=");
        kal42_put_dec(c->inicio);
        kal42_puts(" fin_ns=");
        kal42_put_dec(c->fin);
        kal42_puts(" tras_log_ns=");
        kal42_put_dec(c->tras_log);
        kal42_puts(" arranque_ns=");
        kal42_put_dec(c->arranque);
        kal42_puts(" retenciones=");
        kal42_put_dec(c->retenciones);
        for (k = 0; k < PARTES; k++) {
            kal42_puts(" ");
            kal42_puts(nombre_parte[k]);
            kal42_puts("=");
            kal42_put_dec(c->n[k]);
            kal42_puts("/");
            kal42_put_dec(c->ns[k]);
        }
        kal42_puts("\n");
        if (i == 0)
            impresion = ahora() - t0;
    }
    /* Spec H10, H10a: the reserve and files.read after every load, in the order of the loads. */
    for (i = 0; i < m_ncargas; i++) {
        const struct medida_carga *c = &m_cargas[i];

        kal42_puts("os2: medida reserva pid=");
        kal42_put_dec(c->pid);
        kal42_puts(" seq=");
        kal42_put_dec(c->seq);
        kal42_puts(" uso=");
        kal42_put_dec(c->reserva_uso);
        kal42_puts(" pico=");
        kal42_put_dec(c->reserva_pico);
        kal42_puts(" tam=");
        kal42_put_dec(x.ops->reserva_tam);
        kal42_puts(" modulos=");
        kal42_put_dec(c->nmod);
        kal42_puts(" lecturas=");
        kal42_put_dec(c->lecturas);
        kal42_puts(" bytes=");
        kal42_put_dec(c->bytes_leidos);
        kal42_puts("\n");
    }
    for (i = 0; i < m_nconsultas; i++) {
        kal42_puts("os2: medida query_sysinfo pid=");
        kal42_put_dec(m_consultas[i].pid);
        kal42_puts(" seq=");
        kal42_put_dec(m_consultas[i].seq);
        kal42_puts(" recepcion_ns=");
        kal42_put_dec(m_consultas[i].recepcion);
        kal42_puts(" atencion_ns=");
        kal42_put_dec(m_consultas[i].atencion);
        kal42_puts("\n");
    }
    kal42_puts("os2: medida perdidas=");
    kal42_put_dec(m_perdidas);
    kal42_puts(" impresion_ns=");
    kal42_put_dec(impresion);
    kal42_puts("\n");
}
#else
static void medida_execpgm(const char *nombre, uint32_t n, uint64_t desde, uint64_t fin, uint32_t pid,
                           uint32_t retenciones)
{
    uint64_t t0 = ahora();
    uint32_t i;

    kal42_puts("os2: medida execpgm ");
    for (i = 0; i < n; i++) {
        char c[2] = { nombre[i], 0 };

        kal42_puts(c);
    }
    kal42_puts(" pid=");
    kal42_put_dec(pid);
    kal42_puts(" inicio_ns=");
    kal42_put_dec(desde);
    kal42_puts(" fin_ns=");
    kal42_put_dec(fin);
    kal42_puts(" retenciones=");
    kal42_put_dec(retenciones);
    for (i = 0; i < PARTES; i++) {
        kal42_puts(" ");
        kal42_puts(nombre_parte[i]);
        kal42_puts("=");
        kal42_put_dec(parte_n[i]);
        kal42_puts("/");
        kal42_put_dec(parte_ns[i]);
    }
    kal42_puts("\nos2: medida impresion_ns=");
    kal42_put_dec(ahora() - t0);
    kal42_puts("\n");
}
#endif
#endif

/*
 * DosExecPgm (os2proc.exec_pgm). The transport answers OK; the APIRET goes in
 * *apiret (D-291, 4). The block is copied first (D-292, 3) and checked
 * (lib/os2bloque); the EXE is searched in the current directory and the PATH
 * of the parent (decision 1 of R2; D-291, 3); the child gets the environment
 * and the arguments of the block as they are (decisions 2 and 4); EXEC_SYNC
 * defers the reply until the child ends.
 */
uint32_t os2proc_exec_pgm(const struct gen_caller *caller, uint32_t flag, const uint8_t *block, uint32_t block_len,
                          uint32_t *apiret, uint32_t *code_terminate, uint32_t *code_result, uint8_t *objname,
                          uint32_t objname_cap, uint32_t *objname_len)
{
    struct os2exec_proc *p = proceso(caller), *q = 0;
    struct os2exec_config cfg = { IMAGEN, sizeof IMAGEN - 1, PRIO_HILOS, 0, 0, 0, 0, 0, { 0 }, 0, 0, 0 };
    struct os2exec_error e;
    struct os2bloque b;
    const uint8_t *path = 0;
    char boot[OS2EXEC_MAX_RUTA], vista[OS2EXEC_MAX_RUTA];
    const char *dir_padre = 0;
    uint32_t path_len = 0, boot_len = 0, vista_len = 0, i, r, pid, n;
    uint64_t ficha;
    enum os_status st, falla = OS_OK;
    char obj[OS2EXEC_MAX_RUTA];
#ifdef OS2_MEDIDAS
    uint64_t desde = ahora(), fin;

    for (i = 0; i < PARTES; i++)
        parte_ns[i] = parte_n[i] = 0;
#ifdef OS2_MEDIDAS_DIFERIDAS
    if (caller->pid < GEN_MAX_TASKS)
        seq_exec[caller->pid]++;
#endif
#endif

    *apiret = 0;
    *code_terminate = 0;
    *code_result = 0;
    *objname_len = 0;
    /* Only an OS/2 thread with a live process (D-292, 2: no native caller). */
    if (p == 0 || block_len > sizeof copia_bloque) {
        *apiret = ERROR_INVALID_FUNCTION;
        return 0;
    }
    /* D-292 (3): the whole block into memory of our own, before any outgoing IPC. */
    for (i = 0; i < block_len; i++)
        copia_bloque[i] = block[i];
    block = 0;
    if (os2bloque_leer(copia_bloque, block_len, &b) != 0) {
        /* The monitor built it: an internal error (D-92). */
        log_execpgm_falla(ERROR_NOT_ENOUGH_MEMORY, "bloque invalido");
        fin_excepcion(p, TIPO_INTERNO, 0, 0);
        *apiret = ERROR_NOT_ENOUGH_MEMORY;
        return 0;
    }
    if (flag > EXEC_MODO_MAX) {
        *apiret = ERROR_INVALID_DATA;            /* provisional: not observed in ArcaOS */
        return 0;
    }
    if (flag > OS2HIJOS_EXEC_ASYNCRESULT || os2term_activa(&terms[p - x.procs])) {
        *apiret = ERROR_INVALID_FUNCTION;        /* provisional: EXEC_TRACE to EXEC_ASYNCRESULTDB, not in H7 */
        return 0;
    }
    if (os2hijos_en_uso(&hijos) >= OS2HIJOS_NODOS) {
        *apiret = ERROR_NO_PROC_SLOTS;          /* the table of the tree is full (provisional) */
        return 0;
    }
    /* The search of the EXE with the PATH of the parent (decision 1 of R2), also when pEnv was given. */
    os2bloque_variable(b.env_padre, b.env_padre_len, "PATH", &path, &path_len);
    r = os2exec_buscar_exe(&x, &cwds[p - x.procs], (const char *)b.nombre, b.nombre_len, (const char *)path, path_len,
                           boot, &boot_len, &falla);
    if (r == ERROR_NOT_READY) {
        /* D-203, precision of 22 December 2026: the full path of the first candidate that failed by the device. */
        *apiret = r;
        poner_objeto(objname, objname_cap, objname_len, boot, boot_len);
        log_execpgm_dispositivo("files.exists", falla, boot, boot_len);
        return 0;
    }
    if (r != 0) {
        /* D-203: the reason of the first candidate (2, 3, 5, 15 or 206) with the name as invoked. */
        *apiret = r;
        poner_objeto(objname, objname_cap, objname_len, (const char *)b.nombre, b.nombre_len);
        log_execpgm_falla(*apiret, "no encontrado");
        return 0;
    }
    cfg.lista_entorno = b.env;
    cfg.lista_entorno_len = b.env_len;
    cfg.lista_args = b.arg;
    cfg.lista_args_len = b.arg_len;
    cfg.padre = p->proc;   /* Spec H7, R3 (D-287, 3): the child inherits the handles of p */
    /* Spec H10, H10b (D-344, 6): «.» of LIBPATH is the current directory of the child, the one of p now. */
    cfg.unidad_actual = (char)('A' + os2path_query_disk(&cwds[p - x.procs]) - 1u);
    (void)os2path_query_dir(&cwds[p - x.procs], 0, &dir_padre, &cfg.dir_actual_len);
    cfg.dir_actual = dir_padre;
    vista_len = vista_de(boot, boot_len, vista);
    os2exec_liberar_pendientes(&x);   /* one pass over the pending releases (BUG-001) */
    st = os2exec_crear(&x, &cfg, boot, boot_len, &q, &e);
    if (st == OS_OK) {
        estado_inicial(q, p);   /* Spec H10, H10b (D-344, 2): a copy of the drives of p */
        /* Spec H10, H10d, rule 3: the session is inherited from the parent. */
        os2signal_start(&senales, (uint32_t)(q - x.procs), senales_procs[p - x.procs].session);
    }
#ifdef OS2_MEDIDAS
    fin = ahora();
    if (st == OS_OK && pid_de(q) < GEN_MAX_TASKS)
        inicio_hijo[pid_de(q)] = desde;
#ifdef OS2_MEDIDAS_DIFERIDAS
    medida_execpgm(vista, vista_len, desde, fin, st == OS_OK ? pid_de(q) : 0, st == OS_OK ? q->retenciones : 0,
                   caller->pid, caller->pid < GEN_MAX_TASKS ? seq_exec[caller->pid] : 0);
#else
    medida_execpgm(vista, vista_len, desde, fin, st == OS_OK ? pid_de(q) : 0, st == OS_OK ? q->retenciones : 0);
#endif
#endif
    if (st != OS_OK) {
        if (os2exec_clase_fallo(&e) == OS2EXEC_FALLO_IMPORTACION) {
            /* After the creation of the child: APIRET 0 and TC_HARDERROR (D-203). */
            *apiret = hijo_harderror(p, flag, e.proc, code_terminate, code_result);
            return 0;
        }
        /* Before it (D-203 and its precisions of 21 and 22 December 2026): lib/os2exec gives the APIRET and
         * pObjname. A once chosen EXE whose load fails ends the call: no other candidate runs. */
        *apiret = os2exec_apiret_fallo(&e, obj, &n);
        if (n != OS2EXEC_SIN_OBJETO)
            poner_objeto(objname, objname_cap, objname_len, obj, n);
        if (*apiret == ERROR_NOT_READY)
            log_execpgm_dispositivo(e.detalle, e.estado, obj, os2exec_ruta_fallo(&e, obj));
        else
            log_execpgm_falla(*apiret, e.detalle != 0 ? e.detalle : os_status_name(st));
        return 0;
    }
    pid = pid_de(q);
    if (os2hijos_alta(&hijos, os_procid_v(p->proc), os_procid_v(q->proc), pid, flag) != 0) {
        /* Checked above: an internal error (D-92); the child runs without a parent. */
        log_execpgm_falla(ERROR_NO_PROC_SLOTS, "arbol lleno");
        *apiret = ERROR_NO_PROC_SLOTS;
        return 0;
    }
    kal42_puts("os2: execpgm ");
    for (i = 0; i < vista_len; i++) {
        char c[2] = { vista[i], 0 };

        kal42_puts(c);
    }
    kal42_puts(" pid=");
    kal42_put_dec(pid);
    kal42_puts(" padre=");
    kal42_put_dec(pid_de(p));
    kal42_puts(" modo=");
    kal42_put_dec(flag);
    kal42_puts("\n");
#ifdef OS2_MEDIDAS_DIFERIDAS
    medida_tras_log();
#endif
    if (flag != OS2HIJOS_EXEC_SYNC) {
        *code_terminate = pid;   /* EXEC_ASYNC and EXEC_ASYNCRESULT: the PID, and 0 (observed) */
        return 0;
    }
    /* EXEC_SYNC: the reply waits for the end of the child (D-26, D-286, 2), with only the copy kept. */
    if ((ficha = gen_os2proc_exec_pgm_defer(caller)) == 0) {
        kal42_puts("os2: banco de esperas lleno pid=");
        kal42_put_dec(pid_de(p));
        kal42_puts("\n");
        *apiret = ERROR_NOT_ENOUGH_MEMORY;
        return 0;
    }
    os2hijos_ficha_sync(&hijos, os_procid_v(q->proc), ficha);
    senal_esperando(p, caller->tid, ESPERA1_EXEC, 0, ficha);   /* never interrupted (D-346, 3) */
    return 0;
}

/* Deferral of DosWaitChild (D-200): ctx is the caller. */
static uint64_t guardar_espera_hijo(void *ctx)
{
    return ultima_ficha = gen_os2proc_wait_child_defer((const struct gen_caller *)ctx);
}

/* DosWaitChild (os2proc.wait_child; Spec H7, R2; D-286). */
uint32_t os2proc_wait_child(const struct gen_caller *caller, uint32_t action, uint32_t option, uint32_t pid,
                            uint32_t *code_terminate, uint32_t *code_result, uint32_t *ended)
{
    struct os2exec_proc *p = proceso(caller);
    const struct os2hijos_diferir d = { guardar_espera_hijo, (void *)caller };
    struct os2hijos_respuesta out;
    uint32_t r;

    *code_terminate = *code_result = *ended = 0;
    if (p == 0)
        return ERROR_WAIT_NO_CHILDREN;
    r = os2hijos_esperar(&hijos, os_procid_v(p->proc), action, option, pid, &d, &out);
    if (r == OS2HIJOS_DIFERIDA) {
        senal_esperando(p, caller->tid, ESPERA1_HIJO, pid, ultima_ficha);
        return 0;   /* ignored: the generated demux does not answer */
    }
    if (r == ERROR_NOT_ENOUGH_MEMORY) {
        kal42_puts("os2: banco de esperas lleno pid=");
        kal42_put_dec(pid_de(p));
        kal42_puts("\n");
    }
    *code_terminate = out.terminate;
    *code_result = out.result;
    *ended = out.pid;
    return r;
}

/* The kill of DosKillProcess by p: schedules the end of each process that os2hijos_matar names. */
static uint32_t matar(struct os2exec_proc *p, uint32_t action, uint32_t pid)
{
    uint64_t m[OS2HIJOS_NODOS];
    uint32_t n = 0, i, r;

    if ((r = os2hijos_matar(&hijos, os_procid_v(p->proc), action, pid, m, &n)) != 0)
        return r;
    for (i = 0; i < n; i++) {
        struct os2exec_proc *q = os2exec_proc_de(&x, os_procid_index(os_procid(m[i])));
        const struct fin f = { 1, FIN_KILL, 0, 0, -1, 0, 0 };

        if (q != 0 && !q->liberando && os_procid_v(q->proc) == m[i] && !os2term_activa(&terms[q - x.procs]))
            programar(q, &f);
    }
    return 0;
}

/* DosKillProcess (os2proc.kill_process; Spec H7, R2; D-286): the end with TC_KILLPROCESS. */
uint32_t os2proc_kill_process(const struct gen_caller *caller, uint32_t action, uint32_t pid)
{
    struct os2exec_proc *p = proceso(caller);
    uint32_t r;
#ifdef OS2_PRUEBA_SENAL
    uint32_t punto;
#endif

    if (p == 0)
        return ERROR_INVALID_PROCID;
#ifdef OS2_PRUEBA_SENAL
    punto = prueba_tomar((uint32_t)(p - x.procs), PR_P9_ANTES, PR_P9_DESPUES);
    if (punto == PR_P9_ANTES)
        prueba_tecla("P9.antes", p);
    r = matar(p, action, pid);
    if (punto == PR_P9_DESPUES)
        prueba_tecla("P9.despues", p);
    return r;
#else
    r = matar(p, action, pid);
    return r;
#endif
}

/* --- os2mem, over lib/os2mem with the global limit (D-157) ----------------------------- */

uint32_t os2mem_alloc(const struct gen_caller *caller, uint32_t size, uint32_t flags, uint32_t *addr)
{
    struct os2exec_proc *p = proceso(caller);

    if (p == 0)
        return ERROR_INVALID_PARAMETER;
    return os2exec_dos_alloc(&x, p, size, flags, addr);   /* with the LDT (Spec H6b, R3) */
}

uint32_t os2mem_free(const struct gen_caller *caller, uint32_t addr, uint32_t *size)
{
    struct os2exec_proc *p = proceso(caller);

    *size = 0;
    if (p == 0)
        return ERROR_INVALID_ADDRESS;
    return os2exec_dos_free(p, addr, size);   /* size: the bytes with LDT descriptors (Spec H6b, R3) */
}

/* DosQueryMem (Spec S10, R6b; D-237): from the registry of the facade, without vmctl. */
uint32_t os2mem_query(const struct gen_caller *caller, uint32_t addr, uint32_t size, uint32_t *len, uint32_t *flags)
{
    struct os2exec_proc *p = proceso(caller);

    if (p == 0) {
        *len = size;
        *flags = 0;
        return ERROR_INVALID_ADDRESS;
    }
    return os2exec_consultar_mem(&x, p, addr, size, len, flags);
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

/* QSV_MS_COUNT (Spec ST and its amendment E1; D-215): the milliseconds of the
 * last point of the tick grid, modulo 2^32, so it advances by T (31 ms) like
 * the tick of OS/2. */
static uint32_t ms_count(void)
{
    os_instant_t t = os_instant(0);

    return clock_now(&t) == OS_OK ? tick_ms_count(t) : 0;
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
    case 14: return ms_count();   /* MS_COUNT: ms of the last tick mod 2^32 (Spec ST, D-215) */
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
    case 22: return GEN_OS2_TIMER_INTERVAL;   /* TIMER_INTERVAL: os2_timer_interval, 310 observed (D-215) */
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

static uint32_t query_sysinfo(const struct gen_caller *caller, uint32_t first, uint32_t last, uint8_t *buf,
                              uint32_t buf_cap, uint32_t *buf_len)
{
    struct os2exec_proc *p = proceso(caller);
    uint64_t libres = 0, usados = 0;
    uint32_t espacios, i, n;
    uint8_t mem[60];

    *buf_len = 0;
    if (first < 1 || last > 31 || first > last)   /* QSV_MAX = 31 (level 4.5, D-179) */
        return ERROR_INVALID_PARAMETER;
    if ((last - first + 1) * 4 > buf_cap)
        return ERROR_BUFFER_OVERFLOW;
    if (gen_vmctl_stats(&libres, &usados, &espacios, mem, sizeof mem, &n) != OS_OK)
        libres = usados = 0;
    for (i = first; i <= last; i++)
        poner32(buf + 4 * (i - first), sysinfo(i, p, libres, usados));
    *buf_len = (last - first + 1) * 4;
    return 0;
}

#if defined(OS2_MEDIDAS) && !defined(OS2_MEDIDAS_DIFERIDAS)
static void medida_query(const struct gen_caller *caller, uint64_t recepcion, uint64_t fin_atencion)
{
    uint64_t fin = caller->pid < GEN_MAX_TASKS ? fin_exec[caller->pid] : 0;

    kal42_puts("os2: medida query_sysinfo pid=");
    kal42_put_dec(caller->pid);
    kal42_puts(" recepcion_ns=");
    kal42_put_dec(recepcion);
    kal42_puts(" espera_max_us=");
    kal42_put_dec(fin != 0 && recepcion > fin ? (recepcion - fin) / 1000 : 0);
    kal42_puts(" atencion_us=");
    kal42_put_dec((fin_atencion - recepcion) / 1000);
    kal42_puts("\n");
}
#endif

uint32_t os2sys_query_sysinfo(const struct gen_caller *caller, uint32_t first, uint32_t last, uint8_t *buf,
                              uint32_t buf_cap, uint32_t *buf_len)
{
#ifdef OS2_MEDIDAS
    uint64_t recepcion = ahora();
    uint32_t r = query_sysinfo(caller, first, last, buf, buf_cap, buf_len);

#ifdef OS2_MEDIDAS_DIFERIDAS
    if (caller->pid < GEN_MAX_TASKS)
        seq_query[caller->pid]++;
    if (m_nconsultas < MEDIDAS_CONSULTAS) {
        struct medida_consulta *c = &m_consultas[m_nconsultas++];

        c->pid = caller->pid;
        c->seq = caller->pid < GEN_MAX_TASKS ? seq_query[caller->pid] : 0;
        c->recepcion = recepcion;
        c->atencion = ahora() - recepcion;
    } else {
        m_perdidas++;
    }
#else
    /* Both instants are taken before writing on COM2, which is slow. */
    medida_query(caller, recepcion, ahora());
#endif
    return r;
#else
    return query_sysinfo(caller, first, last, buf, buf_cap, buf_len);
#endif
}

#ifdef GEN_CHECK_STATUS
void gen_status_undeclared(uint32_t label, uint32_t status)
{
    kal42_puts("os2: estado no declarado etiqueta=");
    kal42_put_hex(label);
    kal42_puts(" estado=");
    kal42_put_dec(status);
    kal42_puts("\n");
}
#endif

/* --- os2sem (Spec SM, R2; D-217 to D-219, D-246) -------------------------------------- */

/*
 * The thread that calls, by value (D-219, 2): PID, OS/2 TID and generation of
 * its record. Returns its process, or 0 if the caller has no process or no
 * live record.
 */
static struct os2exec_proc *quien_llama(const struct gen_caller *c, struct os2sem_quien *q)
{
    struct os2exec_proc *p = proceso(c);
    const struct os2exec_hilo *h = p != 0 ? os2exec_hilo_de_tcb(p, c->tid) : 0;

    if (h == 0)
        return 0;
    q->pid = pid_de(p);
    q->tid = h->tid;
    q->gen = h->generacion;
    return p;
}

/* Position of p in the table of processes: the slot of its table of semaphores. */
static uint32_t ranura_de(const struct os2exec_proc *p)
{
    return (uint32_t)(p - x.procs);
}

uint32_t os2sem_create_mutex(const struct gen_caller *caller, uint32_t named, uint32_t attr, uint32_t owned,
                             uint32_t hmtx_in, uint32_t *hmtx)
{
    struct os2sem_quien q;
    struct os2exec_proc *p = quien_llama(caller, &q);

    *hmtx = hmtx_in;
    if (p == 0)
        return ERROR_NOT_ENOUGH_MEMORY;
    return os2sem_crear(&sems, ranura_de(p), os_procid_v(p->proc), q, named, attr, owned, hmtx_in, hmtx);
}

uint32_t os2sem_close_mutex(const struct gen_caller *caller, uint32_t hmtx)
{
    struct os2sem_quien q;
    struct os2exec_proc *p = quien_llama(caller, &q);

    if (p == 0)
        return ERROR_INVALID_HANDLE;
    return os2sem_cerrar(&sems, ranura_de(p), os_procid_v(p->proc), hmtx);
}

uint32_t os2sem_query_mutex(const struct gen_caller *caller, uint32_t hmtx, uint32_t pid_in, uint32_t tid_in,
                            uint32_t count_in, uint32_t *pid, uint32_t *tid, uint32_t *count)
{
    struct os2sem_quien q;
    struct os2exec_proc *p = quien_llama(caller, &q);

    *pid = pid_in;   /* what the API does not write comes back as it came (D-246, 4) */
    *tid = tid_in;
    *count = count_in;
    if (p == 0)
        return ERROR_INVALID_HANDLE;
    return os2sem_consultar(&sems, ranura_de(p), os_procid_v(p->proc), hmtx, pid_in, tid_in, count_in, pid, tid,
                            count);
}

/* Deferral of DosRequestMutexSem (D-200): ctx is the caller. */
static uint64_t guardar_pedido(void *ctx)
{
    return ultima_ficha = gen_os2sem_request_mutex_defer((const struct gen_caller *)ctx);
}

/* Answers a deferred DosRequestMutexSem: its APIRET. */
static void responder_pedido(void *ctx, uint64_t ficha, uint32_t rc)
{
    (void)ctx;
    gen_os2sem_request_mutex_reply(ficha, rc);
    espera1_respondida(ficha);
}

/* Drops the token of a wait whose thread is gone: no reply (D-209). */
static void descartar_pedido(void *ctx, uint64_t ficha)
{
    (void)ctx;
    gen_defer_drop(ficha);
}

/* The clock of the deadlines: the base of the monitor.sem_deadline conversion (D-190). */
static bool reloj_sem(void *ctx, uint64_t *t)
{
    os_instant_t now = os_instant(0);

    (void)ctx;
    if (clock_now(&now) != OS_OK)
        return false;
    *t = os_instant_v(now);
    return true;
}

/* time.alarm for the nearest deadline of all the waits; 0 cancels (D-218, 2). */
static bool armar_alarma(void *ctx, uint64_t instante)
{
    (void)ctx;
    return gen_time_alarm(os_instant(instante)) == OS_OK;
}

/* The operations of os2sem on this server; ctx is the calling thread, or 0 outside a request. */
static struct os2sem_ops ops_sem(void *ctx)
{
    const struct os2sem_ops o = { ctx, guardar_pedido, responder_pedido, reloj_sem, armar_alarma, descartar_pedido };

    return o;
}

/* The thread q of p ended and the process goes on (R5; D-246, 1): owner died for what it owned. */
static void sem_hilo_fin(const struct os2exec_proc *p, struct os2sem_quien q)
{
    const struct os2sem_ops o = ops_sem(0);

    os2sem_hilo_fin(&sems, ranura_de(p), os_procid_v(p->proc), q, &o);
}

/*
 * Phase 1 of the termination (Spec S13, R1; D-250, 5): the waits of p dropped
 * unanswered, and the mutexes of its stopped threads to thread 1 with their
 * count, under the identity of its record.
 */
static void sem_terminando(const struct os2exec_proc *p)
{
    const struct os2sem_ops o = ops_sem(0);

    os2sem_terminando(&sems, ranura_de(p), os_procid_v(p->proc), hilo_uno(p), &o);
}

/* The process in slot ended (R5; D-209): its table, waits and deadlines go, with no replies. */
static void sem_proceso_fin(uint32_t slot, uint64_t proc)
{
    const struct os2sem_ops o = ops_sem(0);

    os2sem_proceso_fin(&sems, slot, proc, &o);
}

/*
 * DosRequestMutexSem (Spec SM; D-217, D-218). deadline is 0 (immediate), the
 * maximum instant (indefinite) or an absolute instant that the monitor
 * computed (D-247). A wait is deferred (OS2SEM_DIFERIDA is ignored: the
 * generated demultiplexer does not answer).
 */
uint32_t os2sem_request_mutex(const struct gen_caller *caller, uint32_t hmtx, os_instant_t deadline)
{
    uint32_t r;
    struct os2sem_quien q;
    struct os2exec_proc *p = quien_llama(caller, &q);
    const struct os2sem_ops o = ops_sem((void *)caller);

    if (p == 0)
        return ERROR_INVALID_HANDLE;
    r = os2sem_pedir(&sems, ranura_de(p), os_procid_v(p->proc), q, hmtx, os_instant_v(deadline), &o);
    if (r == OS2SEM_DIFERIDA)
        senal_esperando(p, caller->tid, ESPERA1_MUTEX, 0, ultima_ficha);
    return r;
}

/* DosReleaseMutexSem (Spec SM, R3): the waiter that gets the mutex is answered from here. */
uint32_t os2sem_release_mutex(const struct gen_caller *caller, uint32_t hmtx)
{
    struct os2sem_quien q;
    struct os2exec_proc *p = quien_llama(caller, &q);
    const struct os2sem_ops o = ops_sem((void *)caller);

    if (p == 0)
        return ERROR_INVALID_HANDLE;
    return os2sem_liberar(&sems, ranura_de(p), os_procid_v(p->proc), q, hmtx, &o);
}

/* --- Endpoint ------------------------------------------------------------------------- */

static const struct srv_service servicios[] = {
    { SRV_OS2SYS, gen_os2sys_demux },
    { SRV_OS2PROC, gen_os2proc_demux },
    { SRV_OS2MEM, gen_os2mem_demux },
    { SRV_OS2SEM, gen_os2sem_demux },
};
#define NSERVICIOS (sizeof servicios / sizeof servicios[0])

/*
 * Faults of tasks notified by the root task (bound notification, D-25, D-58):
 * a fault of the monitor in the host. Its process ends with tipo=5. With
 * several processes alive more than one may be pending.
 */
static void fallos_notificados(void)
{
    for (;;) {
        os_procid_t proc = os_procid(0);
        os_vaddr_t dir = os_vaddr(0);
        uint32_t tid = 0, tipo = 0, k;
        uint64_t ip = 0;

        if (gen_task_fault_info(&proc, &tid, &tipo, &ip, &dir) != OS_OK || os_procid_v(proc) == 0)
            return;
        for (k = 0; k < OS2EXEC_MAX_PROCS; k++) {
            if (x.procs[k].vivo && !x.procs[k].liberando && os_procid_v(x.procs[k].proc) == os_procid_v(proc))
                fin_excepcion(&x.procs[k], TIPO_INTERNO, (uint32_t)ip, 0);
        }
    }
}

/* Bound notification of the server (srv_loop). KAL42_NOTIFY_PROC is not produced in S9. */
static void teclas(void);

void srv_notify(uint64_t bits)
{
    if (bits & KAL42_NOTIFY_FAULT)
        fallos_notificados();
    if (bits & KAL42_NOTIFY_BREAK)
        teclas();   /* Spec H10, H10d, rule 1 */
}

/*
 * Alarm hook (srv_loop; Spec SM; D-218): the OS/2 server is a client of
 * time.alarm. The notification does not say which wait expired: os2sem reads
 * the clock, resolves every expired wait (640) and then arms the alarm again
 * for the nearest deadline that remains, or cancels it. A stale or spurious
 * notification finds nothing expired and has no other effect.
 */
void srv_on_alarm(void)
{
    const struct os2sem_ops o = ops_sem(0);

    os2sem_vencer(&sems, &o);
}

#ifdef OS2_MEDIDAS
static void medida_exec(const char *ruta, uint64_t desde)
{
    kal42_puts("os2: medida exec ");
    kal42_puts(ruta);
    kal42_puts(" us=");
    kal42_put_dec((ahora() - desde) / 1000);
    kal42_puts("\n");
}
#endif

/* os2_exec(ruta, args, entorno) of D-147: without arguments in the milestone 4. Returns 1 if it launched it. */
static int os2_exec(const char *ruta)
{
    static const struct os2exec_config config = { IMAGEN, sizeof IMAGEN - 1, PRIO_HILOS, gen_startup_env, 0, 0, 0,
                                                  0, { 0 }, 0, 0, 0 };
    struct os2exec_error e;
    struct os2exec_proc *p = 0;
    size_t len = 0;
    enum os_status st;

#ifdef OS2_MEDIDAS
    uint64_t desde = ahora();
#endif

    while (ruta[len] != 0)
        len++;
    /* A later load: one pass over the processes in pending release (BUG-001). */
    os2exec_liberar_pendientes(&x);
    st = os2exec_crear(&x, &config, ruta, len, &p, &e);
    if (st == OS_OK) {
        estado_inicial(p, 0);   /* Spec H10, H10b (D-344, 2): without a parent, C:\ */
        os2signal_start(&senales, (uint32_t)(p - x.procs), SESSION_DEFAULT);   /* Spec H10, H10d, rule 3 */
    }
#ifdef OS2_MEDIDAS
    if (st == OS_OK && pid_de(p) < GEN_MAX_TASKS)
        fin_exec[pid_de(p)] = ahora();
    medida_exec(ruta, desde);
#endif
    if (st != OS_OK) {
        kal42_puts("os2: carga ");
        kal42_puts(ruta);
        kal42_puts(" falla ");
        kal42_puts(os_status_name(st));
        if (e.detalle != 0) {
            kal42_puts(" ");
            kal42_puts(e.detalle);
        }
        if (e.modulo[0] != 0) {
            kal42_puts(" ");
            kal42_puts(e.modulo);
        }
        kal42_puts(" ");
        kal42_put_dec(e.valor);
        if (e.direccion != 0) {   /* the base of a misaligned 16:16 object (D-277, 4) */
            kal42_puts(" dir=");
            kal42_put_hex(e.direccion);
        }
        kal42_puts("\n");
#ifdef OS2_ESTADISTICAS
        estadisticas();
#endif
        return 0;
    }
    /* A process of the startup list: a node of the tree without parent (Spec H7, R2). */
    if (os2hijos_alta(&hijos, 0, os_procid_v(p->proc), pid_de(p), OS2HIJOS_SIN_MODO) != 0)
        kal42_puts("os2: arbol de procesos lleno\n");
    kal42_puts("os2: exec ");
    kal42_puts(ruta);
    kal42_puts(" pid=");
    kal42_put_dec(pid_de(p));
    kal42_puts(" hmod=");
    kal42_put_dec(os2exec_hmod(p->inst[0].mod));
    kal42_puts("\n");
    return 1;
}

/* Live processes of the personality; one in pending release already ended (BUG-001). */
static unsigned vivos(void)
{
    unsigned k, n = 0;

    for (k = 0; k < OS2EXEC_MAX_PROCS; k++)
        n += x.procs[k].vivo && !x.procs[k].liberando;
    return n;
}

/*
 * Startup list (D-147, D-201): in series, the next entry once no process is
 * alive (skipping the ones that fail to load); in parallel, every entry at
 * once. When the list is over and no process is alive, «os2: arranque
 * terminado».
 */
static void lanzar(void)
{
    if (GEN_STARTUP_PARALLEL) {
        /*
         * Every entry is launched from main, before the server serves its
         * endpoint: no process can end before an entry beyond os2_max_procs
         * is rejected, so the rejection always finds os2_max_procs alive.
         */
        while (siguiente < GEN_STARTUP_N)
            os2_exec(gen_startup[siguiente++]);
    } else {
        while (siguiente < GEN_STARTUP_N && vivos() == 0)
            os2_exec(gen_startup[siguiente++]);
    }
    if (siguiente == GEN_STARTUP_N && vivos() == 0 && !arranque_terminado) {
        arranque_terminado = 1;
#ifdef OS2_MEDIDAS_DIFERIDAS
        medidas_escribir();
#endif
        kal42_puts("os2: arranque terminado\n");
    }
}

/*
 * Spec H10, H10a (precision of D-343): the static reserve of module bytes,
 * os2_module_space of servers.toml, and the operations of the loader with it
 * and with the LIBPATH of servers.toml.
 */
static uint8_t reserva_modulos[GEN_OS2_MODULE_SPACE];
static struct os2exec_ops ops_os2;

int main(void)
{
#ifdef OS2_MEDIDAS
    ops_os2 = *ops_con_medidas();
#else
    ops_os2 = os2exec_ops_sel4;
#endif
    ops_os2.reserva = reserva_modulos;
    ops_os2.reserva_tam = GEN_OS2_MODULE_SPACE;
    ops_os2.libpath = gen_libpath;
    ops_os2.drive_volume = gen_drive_volume;   /* Spec H10, H10b: the map of letters of the image */
    os2exec_init(&x, &ops_os2);
    os2sem_init(&sems);
    os2hijos_init(&hijos);
    os2signal_init(&senales, senales_procs, OS2EXEC_MAX_PROCS);
    for (unsigned k = 0; k < OS2EXEC_MAX_PROCS; k++)
        os2term_init(&terms[k]);
    /* Bank of DosWaitThread: os2_max_procs × (max_threads − 1), computed by stubgen (D-209). */
    srv_defer_init(GEN_DEFERRED_SLOTS_OS2);
    gen_task_ready();
    {
        /* Spec H10, H10d, rule 1: Ctrl+C reaches os2 as the break key, not as the key 0x03. */
        enum os_status st = gen_text_break_subscribe(1);

        if (st != OS_OK) {
            kal42_puts("os2: senal suscripcion falla ");
            kal42_puts(os_status_name(st));
            kal42_puts("\n");
        }
    }
    lanzar();
    srv_loop(servicios, NSERVICIOS);
}
