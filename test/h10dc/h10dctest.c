/*
 * Test personality of the image h10dc: the gate of H10d (Spec H10, H10d,
 * section 4; D-348, 7; B only). Like s10ptest, it creates every process
 * with the monitor and lib/os2exec and loads the guest program of
 * test/h10dc/arch/x86_64/invitado.S through the load window, with its code
 * object in the LDT too (tile 1, the 16-bit selector 0x000F). The monitor of
 * this image is built with OS2_PRUEBA_COMPUERTA (compuerta.c).
 *   1 pulsos     thread 2 of the monitor (priority above thread 1) sends
 *                notifications; at least 100 000 interruptions checked in
 *                loop A, and 3000, 3000 and 2000 in B, C and D
 *   2 control    the same program with the rounds of case 1 and no
 *                notification: its result block must be equal, byte by
 *                byte, x87 included, and so must the counts of #DB, CPUID,
 *                the planned #PF and DosAllocMem
 *   3 negativo   as case 1 with smaller targets, and the monitor alters one
 *                bit of ESI in the 2500th checked capture of loop A: the
 *                comparison must find exactly that difference
 * Prints «H10DC caso <n> OK» with every counter of the monitor, «H10DC
 * resultado igual» and «H10DC OK B», or «H10DC FALLA <caso> <motivo>
 * <valor>».
 */

#include <sel4/sel4.h>

#include "esperado.h"
#include "flags.h"
#include "gen_cspace.h"
#include "gen_errors.h"
#include "gen_objects_client.h"
#include "gen_os2mem_demux.h"
#include "gen_os2proc_demux.h"
#include "gen_os2proc_const.h"
#include "gen_task_client.h"
#include "gen_vmctl_client.h"
#include "h10dc.h"
#include "internas.h"
#include "os2exec.h"
#include "os2mem.h"
#include "kal42_boot.h"
#include "servicios.h"
#include "transport_sel4.h"

#define PRIO_MONITOR 100
#define PRIO_PULSOS (PRIO_MONITOR + 1)   /* thread 2 preempts thread 1 when its wait ends */
#define IMAGEN "monitor"
#define TIB_VERSION 20u
#define HILOS 3
#define KIND_EXCEPCION 1u
#define VECTOR_UD 6u

/* Targets of case 1 (checked interruptions per phase) and of case 3. */
#define OBJETIVO_A 100000u
#define OBJETIVO_B 3000u
#define OBJETIVO_C 3000u
#define OBJETIVO_D 2000u
#define NEGATIVO_K 2500u

static struct excepcion {
    int vista;
    uint32_t kind, vector, error, eip, addr, eax, ebx, esp;
} exc[HILOS];

static struct os2exec x;
static struct os2exec_proc *actual;
static os_procid_t proc_actual;
static unsigned caso_actual;
static uint32_t allocs;
/*
 * Thread 2 is created once thread 1 asked os2proc.thread_start: its monitor
 * waits for sel4runtime with seL4_Yield (D-93, lib/boot/boot.c), which does
 * not yield to the lower priority of thread 1.
 */
static int hilo2_pendiente, hilo1_listo;
static const struct os2exec_config config = { IMAGEN, sizeof IMAGEN - 1, PRIO_MONITOR, 0, 0, 0, 0, 0, { 0 }, 0, 0, 0 };

static void falla(const char *motivo, uint64_t valor) __attribute__((noreturn));
static void falla(const char *motivo, uint64_t valor)
{
    kal42_puts("H10DC FALLA ");
    kal42_put_dec(caso_actual);
    kal42_puts(" ");
    kal42_puts(motivo);
    kal42_puts(" ");
    kal42_put_hex(valor);
    kal42_puts("\n");
    kal42_halt();
}

static void exigir(const char *motivo, uint32_t st, uint32_t esperado)
{
    if (st != esperado)
        falla(motivo, st);
}

static int es_actual(const struct gen_caller *c)
{
    return c->kind == GEN_KIND_OS2 && c->pid == os_procid_index(proc_actual) && c->tid >= 1 && c->tid < HILOS;
}

/* --- os2proc and os2mem ----------------------------------------------------------------------- */

uint32_t os2proc_thread_start(const struct gen_caller *caller, uint32_t *eip, uint32_t *esp, uint32_t *tib,
                              uint32_t *pgdir, uint32_t *tlm, uint32_t *env)
{
    /* Only thread 1 asks: thread 2 of the monitor sends the notifications and never enters the guest. */
    if (!es_actual(caller) || caller->tid != 1)
        falla("os2proc.thread_start de otro llamador", (uint64_t)caller->pid << 16 | caller->tid);
    *eip = H10DC_CODIGO;
    *esp = H10DC_TOPE;
    *tib = H10DC_TIB;
    *env = H10DC_TIB;   /* no environment block: only DosExecPgm would read it (as s10ptest) */
    *pgdir = OS2EXEC_BLOQUE_HILO(caller->tid);
    *tlm = OS2EXEC_TLM;
    hilo1_listo = 1;
    return 0;
}

uint32_t os2proc_exception(const struct gen_caller *caller, uint32_t kind, uint32_t vector, uint32_t error,
                           uint32_t eip, uint32_t addr, uint32_t eax, uint32_t ebx, uint32_t esp, const uint8_t *datos,
                           uint32_t datos_len, uint32_t *action, uint32_t *number, uint32_t *nparam, uint32_t *info0,
                           uint32_t *info1, uint32_t *entry)
{
    (void)datos;
    (void)datos_len;
    *action = GEN_OS2PROC_ACTION_TERMINATE;
    *number = *nparam = *info0 = *info1 = *entry = 0;
    if (!es_actual(caller))
        falla("os2proc.exception de otro llamador", caller->pid);
    if (exc[caller->tid].vista)
        falla("segunda excepción del hilo", caller->tid);
    exc[caller->tid] = (struct excepcion){ 1, kind, vector, error, eip, addr, eax, ebx, esp };
    return 0;
}

uint32_t os2proc_flush_all(const struct gen_caller *caller)
{
    falla("os2proc.flush_all inesperado", caller->pid);
}

void os2proc_exit(const struct gen_caller *caller, uint32_t action, uint32_t result)
{
    (void)action;
    (void)result;
    falla("os2proc.exit inesperado", caller->pid);
}

void os2proc_start_fail(const struct gen_caller *caller, uint32_t hmod, uint32_t eax)
{
    (void)hmod;
    (void)eax;
    falla("os2proc.start_fail inesperado", caller->pid);
}

uint32_t os2proc_start_done(const struct gen_caller *caller)
{
    falla("os2proc.start_done inesperado", caller->pid);
}

/* DosCreateThread and DosResumeThread (Spec S10, R7): the threads of s10p are created by this personality with task.create_thread. */
uint32_t os2proc_create_thread(const struct gen_caller *caller, uint32_t pfn, uint32_t param, uint32_t flag,
                               uint32_t stack, uint32_t *tid)
{
    (void)pfn;
    (void)param;
    (void)flag;
    (void)stack;
    (void)tid;
    falla("os2proc.create_thread inesperado", caller->pid);
}

uint32_t os2proc_resume_thread(const struct gen_caller *caller, uint32_t tid)
{
    (void)tid;
    falla("os2proc.resume_thread inesperado", caller->pid);
}

/* DosWaitThread (Spec S10, R8): its guests do not wait for threads. */
uint32_t os2proc_wait_thread(const struct gen_caller *caller, uint32_t tid, uint32_t option, uint32_t *ended)
{
    (void)tid;
    (void)option;
    (void)ended;
    falla("os2proc.wait_thread inesperado", caller->pid);
}

/* The private termination protocol (Spec S13, R1): its guests have no DLL with a termination routine. */
uint32_t os2proc_term_next(const struct gen_caller *caller, uint32_t hecha, uint32_t *kind, uint32_t *hmod,
                           uint32_t *entry)
{
    (void)hecha;
    (void)kind;
    (void)hmod;
    (void)entry;
    falla("os2proc.term_next inesperado", caller->pid);
}

/* os2proc.ldt_objects (Spec H6b, R3): the LDT list of the current process. */
uint32_t os2proc_ldt_objects(const struct gen_caller *caller, uint32_t desde, uint32_t *hay, uint32_t *indice,
                             uint32_t *addr, uint32_t *size, uint32_t *clase, uint32_t *dueno)
{
    struct os2exec_ldt_obj o = { 0 };

    *indice = 0;
    *hay = es_actual(caller) && actual != 0 && os2exec_ldt_objeto(actual, desde, indice, &o);
    *addr = o.dir;
    *size = o.tam;
    *clase = o.clase;
    *dueno = o.dueno;
    return 0;
}

/* os2proc.query_module_name (Spec H7, R1): DosQueryModuleName is not used by this image. */
uint32_t os2proc_query_module_name(const struct gen_caller *caller, uint32_t hmod, uint8_t *name, uint32_t name_cap,
                                   uint32_t *name_len)
{
    (void)caller;
    (void)hmod;
    (void)name;
    (void)name_cap;
    *name_len = 0;
    return ERROR_INVALID_HANDLE;
}

/* Spec H7, R2: DosExecPgm, DosWaitChild and DosKillProcess are not part of this test. */
uint32_t os2proc_exec_pgm(const struct gen_caller *caller, uint32_t flag, const uint8_t *block, uint32_t block_len,
                          uint32_t *apiret, uint32_t *code_terminate, uint32_t *code_result, uint8_t *objname,
                          uint32_t objname_cap, uint32_t *objname_len)
{
    (void)caller;
    (void)flag;
    (void)block;
    (void)block_len;
    (void)objname;
    (void)objname_cap;
    *apiret = ERROR_INVALID_FUNCTION;
    *code_terminate = *code_result = *objname_len = 0;
    return 0;
}

uint32_t os2proc_wait_child(const struct gen_caller *caller, uint32_t action, uint32_t option, uint32_t pid,
                            uint32_t *code_terminate, uint32_t *code_result, uint32_t *ended)
{
    (void)caller;
    (void)action;
    (void)option;
    (void)pid;
    *code_terminate = *code_result = *ended = 0;
    return ERROR_WAIT_NO_CHILDREN;
}

uint32_t os2proc_kill_process(const struct gen_caller *caller, uint32_t action, uint32_t pid)
{
    (void)caller;
    (void)action;
    (void)pid;
    return ERROR_INVALID_PROCID;
}

/* Spec H7, R3: DosSetRelMaxFH is not used by this image. */
uint32_t os2proc_max_fh(const struct gen_caller *caller, uint32_t delta, uint32_t *total)
{
    (void)caller;
    (void)delta;
    *total = 0;
    return ERROR_INVALID_FUNCTION;
}

/* Spec H7b, R4: the signal exceptions are not used by this image. */
uint32_t os2proc_signal_focus(const struct gen_caller *caller, uint32_t flag, uint32_t *times)
{
    (void)caller;
    (void)flag;
    *times = 0;
    return ERROR_INVALID_FUNCTION;
}

uint32_t os2proc_ack_signal(const struct gen_caller *caller, uint32_t signal)
{
    (void)caller;
    (void)signal;
    return ERROR_INVALID_SIGNAL_NUMBER;
}

/* Spec H10, H10b: the directories, drives and searches are not used by this image. */
uint32_t os2proc_resolve(const struct gen_caller *caller, uint32_t use, const uint8_t *name, uint32_t name_len,
                         uint32_t *reason, uint8_t *path, uint32_t path_cap, uint32_t *path_len)
{
    (void)caller;
    (void)use;
    (void)name;
    (void)name_len;
    (void)path;
    (void)path_cap;
    *reason = 0;
    *path_len = 0;
    return ERROR_INVALID_FUNCTION;
}

uint32_t os2proc_set_current_dir(const struct gen_caller *caller, const uint8_t *name, uint32_t name_len)
{
    (void)caller;
    (void)name;
    (void)name_len;
    return ERROR_PATH_NOT_FOUND;
}

uint32_t os2proc_query_current_dir(const struct gen_caller *caller, uint32_t disk, uint8_t *dir, uint32_t dir_cap,
                                   uint32_t *dir_len)
{
    (void)caller;
    (void)disk;
    (void)dir;
    (void)dir_cap;
    *dir_len = 0;
    return ERROR_INVALID_DRIVE;
}

uint32_t os2proc_query_current_disk(const struct gen_caller *caller, uint32_t *disk, uint32_t *logical)
{
    (void)caller;
    *disk = 0;
    *logical = 0;
    return 0;
}

uint32_t os2proc_set_default_disk(const struct gen_caller *caller, uint32_t disk)
{
    (void)caller;
    (void)disk;
    return ERROR_INVALID_DRIVE;
}

uint32_t os2proc_find_first(const struct gen_caller *caller, uint32_t hdir, uint32_t attr, uint32_t room, uint32_t max,
                            const uint8_t *pattern, uint32_t pattern_len, uint32_t *handle, uint32_t *count,
                            uint8_t *records, uint32_t records_cap, uint32_t *records_len)
{
    (void)caller;
    (void)hdir;
    (void)attr;
    (void)room;
    (void)max;
    (void)pattern;
    (void)pattern_len;
    (void)records;
    (void)records_cap;
    *handle = 0;
    *count = 0;
    *records_len = 0;
    return ERROR_PATH_NOT_FOUND;
}

uint32_t os2proc_find_next(const struct gen_caller *caller, uint32_t hdir, uint32_t room, uint32_t max,
                           uint32_t *count, uint8_t *records, uint32_t records_cap, uint32_t *records_len)
{
    (void)caller;
    (void)hdir;
    (void)room;
    (void)max;
    (void)records;
    (void)records_cap;
    *count = 0;
    *records_len = 0;
    return ERROR_INVALID_HANDLE;
}

uint32_t os2proc_find_close(const struct gen_caller *caller, uint32_t hdir)
{
    (void)caller;
    (void)hdir;
    return ERROR_INVALID_HANDLE;
}

/* Spec SG, R2: this image has no files, so there is nothing to remove, to query or to change. */
uint32_t os2proc_delete_file(const struct gen_caller *caller, const uint8_t *name, uint32_t name_len)
{
    (void)caller;
    (void)name;
    (void)name_len;
    return ERROR_FILE_NOT_FOUND;
}

uint32_t os2proc_stat_path(const struct gen_caller *caller, const uint8_t *name, uint32_t name_len, uint8_t *record,
                           uint32_t record_cap, uint32_t *record_len)
{
    (void)caller;
    (void)name;
    (void)name_len;
    (void)record;
    (void)record_cap;
    *record_len = 0;
    return ERROR_FILE_NOT_FOUND;
}

uint32_t os2proc_move_file(const struct gen_caller *caller, const uint8_t *old, uint32_t old_len, const uint8_t *new,
                           uint32_t new_len)
{
    (void)caller;
    (void)old;
    (void)old_len;
    (void)new;
    (void)new_len;
    return ERROR_FILE_NOT_FOUND;
}

uint32_t os2proc_set_path(const struct gen_caller *caller, const uint8_t *name, uint32_t name_len,
                          const uint8_t *record, uint32_t record_len)
{
    (void)caller;
    (void)name;
    (void)name_len;
    (void)record;
    (void)record_len;
    return ERROR_FILE_NOT_FOUND;
}

/* Spec SG, R4: nor a directory to make or to remove. */
uint32_t os2proc_create_dir(const struct gen_caller *caller, const uint8_t *name, uint32_t name_len)
{
    (void)caller;
    (void)name;
    (void)name_len;
    return ERROR_FILE_NOT_FOUND;
}

uint32_t os2proc_delete_dir(const struct gen_caller *caller, const uint8_t *name, uint32_t name_len)
{
    (void)caller;
    (void)name;
    (void)name_len;
    return ERROR_FILE_NOT_FOUND;
}

/* Spec H10, H10d, d2, part 2 a and c: this image gives no signal, so the
 * monitor never asks; if it did, there would be nothing to deliver. */
uint32_t os2proc_signal_take(const struct gen_caller *caller, uint32_t *deliver, uint32_t *signal, uint32_t *entry)
{
    (void)caller;
    *deliver = 0;
    *signal = 0;
    *entry = 0;
    return 0;
}

uint32_t os2proc_signal_return(const struct gen_caller *caller, uint32_t signal)
{
    (void)caller;
    (void)signal;
    return 0;
}

void os2proc_term_done(const struct gen_caller *caller)
{
    falla("os2proc.term_done inesperado", caller->pid);
}

/* Spec H7b, R1: the end of an unresolved exception of DOSCALLS; this image raises none. */
void os2proc_xcpt_end(const struct gen_caller *caller, uint32_t cause, uint32_t number, uint32_t eip)
{
    (void)cause;
    (void)number;
    (void)eip;
    falla("os2proc.xcpt_end inesperado", caller->pid);
}

uint32_t os2mem_alloc(const struct gen_caller *caller, uint32_t size, uint32_t flags, uint32_t *addr)
{
    *addr = 0;
    if (!es_actual(caller))
        return ERROR_INVALID_PARAMETER;
    allocs++;
    return os2exec_dos_alloc(&x, actual, size, flags, addr);
}

uint32_t os2mem_free(const struct gen_caller *caller, uint32_t addr, uint32_t *size)
{
    (void)addr;
    *size = 0;
    falla("os2mem.free inesperado", caller->pid);
}

uint32_t os2mem_query(const struct gen_caller *caller, uint32_t addr, uint32_t size, uint32_t *len, uint32_t *flags)
{
    (void)caller;
    (void)addr;
    *len = size;
    *flags = 0;
    return ERROR_INVALID_ADDRESS;
}

/* Serves the endpoint until thread 1 reports its exception. */
static void atender(void)
{
    while (!exc[1].vista) {
        seL4_Word badge;
        seL4_MessageInfo_t info;
        uint32_t kind;
        struct gen_caller caller;
        struct gen_msg req, rep;

        info = seL4_Recv(GEN_SLOT_ENDPOINT, &badge);
        kind = KAL42_BADGE_KIND(badge);
        if (kind == 0) {
            os_procid_t fproc = os_procid(0);
            os_vaddr_t dir = os_vaddr(0);
            uint64_t ip = 0;
            uint32_t ftid = 0, ftipo = 0;

            gen_task_fault_info(&fproc, &ftid, &ftipo, &ip, &dir);
            kal42_puts("H10DC fallo del monitor tid=");
            kal42_put_dec(ftid);
            kal42_puts(" tipo=");
            kal42_put_dec(ftipo);
            kal42_puts(" ip=");
            kal42_put_hex(ip);
            kal42_puts(" dir=");
            kal42_put_hex(os_vaddr_v(dir));
            kal42_puts("\n");
            falla("fallo del monitor en el host", os_procid_v(fproc));
        }
        caller.kind = kind;
        caller.pid = KAL42_BADGE_PID(badge);
        caller.tid = KAL42_BADGE_TID(badge);
        transport_decode(info, &req);
        if ((req.label >> 8) == 3) {
            if (gen_os2proc_demux(&caller, &req, &rep) == GEN_DEMUX_REPLY)
                seL4_Reply(transport_encode(&rep));
        } else if ((req.label >> 8) == 11) {
            if (gen_os2mem_demux(&caller, &req, &rep) == GEN_DEMUX_REPLY)
                seL4_Reply(transport_encode(&rep));
        } else {
            falla("servicio inesperado", req.label);
        }
        if (hilo2_pendiente && hilo1_listo) {
            hilo2_pendiente = 0;
            exigir("task.create_thread 2", gen_task_create_thread(proc_actual, 2, PRIO_PULSOS), OS_OK);
            exigir("task.start_thread 2", gen_task_start_thread(proc_actual, 2), OS_OK);
        }
    }
}

/* --- The cases --------------------------------------------------------------------------------- */

static void poner32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static uint32_t palabra(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* Writes n bytes at dir of the process through the load window, which maps [dir, dir + tam). */
static void cargar(uint32_t dir, const uint8_t *datos, uint32_t n, uint32_t tam)
{
    os_size_t off = os_size(0);
    volatile uint8_t *v;
    uint32_t i;

    exigir("vmctl.load_map", gen_vmctl_load_map(proc_actual, os_vaddr(dir), os_size(tam), &off), OS_OK);
    v = (volatile uint8_t *)(KAL42_LOAD_WINDOW + os_size_v(off));
    for (i = 0; i < n; i++)
        v[i] = datos[i];
    exigir("vmctl.load_unmap", gen_vmctl_load_unmap(proc_actual), OS_OK);
}

/* Reads the data page of the process. */
static void leer_datos(uint8_t *datos)
{
    os_size_t off = os_size(0);
    volatile uint8_t *v;
    uint32_t i;

    exigir("vmctl.load_map (lectura)",
           gen_vmctl_load_map(proc_actual, os_vaddr(H10DC_DATOS), os_size(H10DC_TAM_DATOS), &off), OS_OK);
    v = (volatile uint8_t *)(KAL42_LOAD_WINDOW + os_size_v(off));
    for (i = 0; i < H10DC_TAM_DATOS; i++)
        datos[i] = v[i];
    exigir("vmctl.load_unmap (lectura)", gen_vmctl_load_unmap(proc_actual), OS_OK);
}

/* A run: the process with the configuration of the data page; with notifications, thread 2 of the monitor too. */
static void correr(unsigned n, uint32_t modo, const uint32_t objetivo[4], uint32_t k, uint8_t *datos)
{
    static const uint8_t tib[0x14] = { [0x10] = TIB_VERSION };
    static uint8_t pagina[H10DC_TAM_DATOS];
    struct os2exec_error e;
    uint32_t i, fin_ud2 = H10DC_CODIGO + (uint32_t)(invitado_fin - invitado_inicio) - 2u;

    caso_actual = n;
    allocs = 0;
    hilo2_pendiente = hilo1_listo = 0;
    for (i = 0; i < HILOS; i++)
        exc[i].vista = 0;
    if ((uint32_t)(invitado_fin - invitado_inicio) > H10DC_TAM_CODIGO)
        falla("el programa no cabe en su objeto", (uint64_t)(invitado_fin - invitado_inicio));
    for (i = 0; i < sizeof pagina; i++)
        pagina[i] = 0;
    poner32(pagina + (H10DC_CONFIG - H10DC_DATOS), modo);
    for (i = 0; i < 4; i++)
        poner32(pagina + (H10DC_CONFIG - H10DC_DATOS) + 4 + 4 * i, objetivo[i]);
    poner32(pagina + (H10DC_CONFIG - H10DC_DATOS) + 20, k);
    poner32(pagina + (H10DC_ARGS - H10DC_DATOS), H10DC_PPB);
    poner32(pagina + (H10DC_ARGS - H10DC_DATOS) + 4, 0);
    poner32(pagina + (H10DC_ARGS - H10DC_DATOS) + 8, PAG_READ | PAG_WRITE | PAG_COMMIT);
    for (i = 0; i < 256; i++)
        poner32(pagina + (H10DC_TABLA - H10DC_DATOS) + 4 * i, h10dc_tabla(i));

    exigir("os2exec_proc_crear", os2exec_proc_crear(&x, &config, &actual, &e), OS_OK);
    proc_actual = actual->proc;
    exigir("objeto código",
           os2mem_objeto(&actual->arena, &actual->vm, H10DC_CODIGO, H10DC_TAM_CODIGO, PAG_READ | PAG_EXECUTE), 0);
    exigir("objeto TIB", os2mem_objeto(&actual->arena, &actual->vm, H10DC_TIB, 0x1000, PAG_READ | PAG_WRITE), 0);
    exigir("objeto pila",
           os2mem_objeto(&actual->arena, &actual->vm, H10DC_PILA, H10DC_TAM_PILA, PAG_READ | PAG_WRITE), 0);
    exigir("objeto datos",
           os2mem_objeto(&actual->arena, &actual->vm, H10DC_DATOS, H10DC_TAM_DATOS, PAG_READ | PAG_WRITE), 0);
    exigir("objeto copias",
           os2mem_objeto(&actual->arena, &actual->vm, H10DC_FUENTE, 3u * H10DC_TAM_COPIA, PAG_READ | PAG_WRITE), 0);
    /* The code object in the LDT: the monitor writes the 16-bit descriptor of tile 1 (D-275). */
    exigir("LDT del código",
           os2exec_ldt_agregar(&x, actual, H10DC_CODIGO, H10DC_TAM_CODIGO, OS2EXEC_LDT_CODIGO, 0), OS_OK);
    cargar(H10DC_CODIGO, invitado_inicio, (uint32_t)(invitado_fin - invitado_inicio), H10DC_TAM_CODIGO);
    cargar(H10DC_TIB, tib, sizeof tib, 0x1000);
    cargar(H10DC_DATOS, pagina, sizeof pagina, H10DC_TAM_DATOS);
    exigir("os2exec_iniciar_hilo", os2exec_iniciar_hilo(&x, actual, &config, &e), OS_OK);
    if (modo != MODO_CONTROL) {
        uint32_t creada = 0;

        exigir("os2exec_reservar_hilo 2", os2exec_reservar_hilo(&x, actual, 2, &e), OS_OK);
        exigir("vmctl.window_create 2", gen_vmctl_window_create(proc_actual, 2, &creada), OS_OK);
        hilo2_pendiente = 1;   /* created by atender once thread 1 is running */
    }
    atender();
    if (exc[1].kind != KIND_EXCEPCION || exc[1].vector != VECTOR_UD || exc[1].eip != fin_ud2) {
        kal42_puts("H10DC excepción kind=");
        kal42_put_dec(exc[1].kind);
        kal42_puts(" vector=");
        kal42_put_dec(exc[1].vector);
        kal42_puts(" eip=");
        kal42_put_hex(exc[1].eip);
        kal42_puts(" addr=");
        kal42_put_hex(exc[1].addr);
        kal42_puts("\n");
        falla("el programa no llegó a su fin", exc[1].eip);
    }
    leer_datos(datos);
    exigir("os2exec_terminar", os2exec_terminar(&x, actual, OS2EXEC_FAULT, exc[1].kind), OS_OK);
}

static uint32_t contador(const uint8_t *datos, unsigned i)
{
    return palabra(datos + (H10DC_CONTADORES - H10DC_DATOS) + 4u * i);
}

static uint32_t resultado(const uint8_t *datos, unsigned off)
{
    return palabra(datos + (H10DC_RESULTADO - H10DC_DATOS) + off);
}

/* The counters of the monitor and the result of the program, in one line. */
static void informar(const char *nombre, const uint8_t *datos)
{
    static const char *const nombres[C_N] = {
        "notif", "salidas7", "sin_pedir", "ventana_activa", "eip_distintos", "notif_en_ventana",
        "otra_con_ventana", "comprobadas_a", "comprobadas_b", "comprobadas_c", "comprobadas_d", "diferencias",
        "campos", "fuera", "medio_b", "medio_c", "inst", "inst_dif", "db", "cpuid", "falla", "movss_delta",
        "movss_int", "popss_delta", "popss_int", "pulsos", "rondas_a", "rondas_b", "rondas_c", "rondas_d",
        "tras_eax", "ppc7", "normal_delta", "tf_ventanas", "d16", "alteradas", "dif_a", "dif_b", "dif_c", "dif_d",
        "campos_or", "rf_a", "rf_b", "rf_c", "rf_d", "rf_inst", "estrictas", "campos_estrictos",
        "rf_ventana", "rf_escrito", "rf_vmcall", "rf_dentro", "rf_fuera", "rf_notif",
    };
    unsigned i;

    kal42_puts("H10DC ");
    kal42_puts(nombre);
    for (i = 0; i < C_N; i++) {
        kal42_puts(" ");
        kal42_puts(nombres[i]);
        kal42_puts("=");
        kal42_put_dec(contador(datos, i));
    }
    kal42_puts(" allocs=");
    kal42_put_dec(allocs);
    kal42_puts(" n_a=");
    kal42_put_dec(resultado(datos, R_N_A));
    kal42_puts(" tras=");
    kal42_put_dec(resultado(datos, R_TRAS));
    kal42_puts(" en_vmcall=");
    kal42_put_dec(resultado(datos, R_EN_VMCALL));
    kal42_puts("\n");
}

/* The checks common to the runs with notifications (points 2 and 3 of the gate). */
static void comprobar_pulsos(const uint8_t *d)
{
    if (contador(d, C_SALIDAS7) != contador(d, C_NOTIF))
        falla("salidas con razón 7 distintas de las notificaciones", contador(d, C_SALIDAS7));
    if (contador(d, C_PPC7) != contador(d, C_SALIDAS7))
        falla("salidas con razón 7 sin el bit de la ventana", contador(d, C_PPC7));
    if (contador(d, C_SIN_PEDIR) != 0)
        falla("salidas con razón 7 sin pedirlas", contador(d, C_SIN_PEDIR));
    if (contador(d, C_VENTANA_ACTIVA) != 0)
        falla("la ventana sigue activa después de su salida", contador(d, C_VENTANA_ACTIVA));
    if (contador(d, C_OTRA_CON_VENTANA) != 0)
        falla("otra salida con la ventana pedida", contador(d, C_OTRA_CON_VENTANA));
    if (contador(d, C_EIP_DISTINTOS) != 0)
        falla("EIP distintos", contador(d, C_EIP_DISTINTOS));
    if (contador(d, C_INST_DIF) != 0)
        falla("diferencias en las posiciones difíciles", contador(d, C_INST_DIF));
    if (contador(d, C_CPUID) != 1 || contador(d, C_FALLA) != 1 || allocs != 2)
        falla("CPUID, #PF o DosAllocMem no corrió una vez",
              (uint64_t)contador(d, C_CPUID) << 32 | contador(d, C_FALLA) << 16 | allocs);
    if (contador(d, C_TF_VENTANAS) == 0)
        falla("ninguna ventana con TF", 0);
    if (contador(d, C_MEDIO_B) == 0 || contador(d, C_MEDIO_C) == 0 || contador(d, C_D16) == 0)
        falla("faltan interrupciones a mitad de REP MOVSD o en código de 16 bits",
              (uint64_t)contador(d, C_MEDIO_B) << 32 | contador(d, C_MEDIO_C));
    if (contador(d, C_TRAS_EAX) != resultado(d, R_TRAS) || resultado(d, R_TRAS) == 0)
        falla("EAX tras la llamada", contador(d, C_TRAS_EAX));
}

/* D-349 (2): the three rules of RF, with no alteration (cases 1 and 2). */
static void comprobar_rf(const uint8_t *d)
{
    if (contador(d, C_RF_VENTANA) != 0)
        falla("RF de la ventana distinto del de la notificación", contador(d, C_RF_VENTANA));
    if (contador(d, C_RF_ESCRITO) != 0)
        falla("RF cambiado entre una salida y la entrada", contador(d, C_RF_ESCRITO));
    if (contador(d, C_RF_VMCALL) != 0)
        falla("RF = 1 en una salida por VMCALL o CPUID", contador(d, C_RF_VMCALL));
}

/* What the program computed, the same in every run. */
static void comprobar_resultado(const uint8_t *d)
{
    if (resultado(d, R_N_A) != (uint32_t)H10DC_N_A * resultado(d, R_RONDAS) ||
        resultado(d, R_ST0) != resultado(d, R_N_A) || resultado(d, R_ST0 + 4) != 0)
        falla("contador de A o ST(0)", resultado(d, R_ST0));
    if (resultado(d, R_CMP_B) != 0 || resultado(d, R_CMP_C) != 0)
        falla("copia incompleta", (uint64_t)resultado(d, R_CMP_B) << 32 | resultado(d, R_CMP_C));
    if (resultado(d, R_FALLA) != 0x4E4E4E4Eu || resultado(d, R_TF_ESI) != 100 || resultado(d, R_TF_EDI) != 300)
        falla("E4 o E5", resultado(d, R_FALLA));
    if (resultado(d, R_MOVSS) != 0x601 || resultado(d, R_POPSS) != 0x701 || resultado(d, R_NORMAL) != 0x801)
        falla("E6 a E8", resultado(d, R_MOVSS));
    if (resultado(d, R_D_ESI) != (D_ESI_ALTO | 0xFFFFu))
        falla("SI del bucle de 16 bits", resultado(d, R_D_ESI));
}

static uint8_t datos1[H10DC_TAM_DATOS], datos2[H10DC_TAM_DATOS], datos3[H10DC_TAM_DATOS];

static void caso_1(void)
{
    static const uint32_t objetivo[4] = { OBJETIVO_A, OBJETIVO_B, OBJETIVO_C, OBJETIVO_D };

    correr(1, MODO_PULSOS, objetivo, 0, datos1);
    informar("caso 1", datos1);
    comprobar_resultado(datos1);
    comprobar_pulsos(datos1);
    comprobar_rf(datos1);
    if (contador(datos1, C_COMPROBADAS + FASE_A) < OBJETIVO_A || contador(datos1, C_DIFERENCIAS) != 0)
        falla("contexto exacto", (uint64_t)contador(datos1, C_COMPROBADAS) << 32 | contador(datos1, C_DIFERENCIAS));
    kal42_puts("H10DC caso 1 OK\n");
}

static void caso_2(void)
{
    uint32_t objetivo[4], i, distintos = 0, db1 = contador(datos1, C_DB);

    for (i = 0; i < 4; i++)
        objetivo[i] = resultado(datos1, R_RONDAS + 4 * i);
    correr(2, MODO_CONTROL, objetivo, 0, datos2);
    informar("caso 2", datos2);
    comprobar_resultado(datos2);
    comprobar_rf(datos2);
    if (contador(datos2, C_NOTIF) != 0 || contador(datos2, C_SALIDAS7) != 0 || allocs != 2)
        falla("notificaciones en el control", contador(datos2, C_NOTIF));
    if (contador(datos2, C_CPUID) != 1 || contador(datos2, C_FALLA) != 1 || contador(datos2, C_DB) != db1)
        falla("#DB, CPUID o #PF distintos del caso 1", (uint64_t)contador(datos2, C_DB) << 32 | db1);
    for (i = 0; i < H10DC_TAM_RESULTADO; i++) {
        uint32_t off = (H10DC_RESULTADO - H10DC_DATOS) + i;

        if (datos1[off] == datos2[off])
            continue;
        distintos++;
        kal42_puts("H10DC resultado distinto off=");
        kal42_put_hex(i);
        kal42_puts(" con=");
        kal42_put_hex(datos1[off]);
        kal42_puts(" sin=");
        kal42_put_hex(datos2[off]);
        kal42_puts("\n");
    }
    if (distintos != 0)
        falla("resultado distinto sin interrupciones", distintos);
    kal42_puts("H10DC resultado igual\n");
    kal42_puts("H10DC caso 2 OK\n");
}

static void caso_3(void)
{
    static const uint32_t objetivo[4] = { 5000, 200, 200, 200 };

    correr(3, MODO_NEGATIVO, objetivo, NEGATIVO_K, datos3);
    informar("caso 3", datos3);
    comprobar_resultado(datos3);
    comprobar_pulsos(datos3);
    /* Four alterations: ESI and RF of one capture, RF read at the next entry, RF of the next VMCALL. */
    if (contador(datos3, C_ALTERADAS) != 4 || contador(datos3, C_DIFERENCIAS) != 1 ||
        contador(datos3, C_CAMPOS) != CG_ESI)
        falla("el control negativo no encontró la alteración",
              (uint64_t)contador(datos3, C_DIFERENCIAS) << 32 | contador(datos3, C_CAMPOS));
    if (contador(datos3, C_RF_VENTANA) != 1 || contador(datos3, C_RF_ESCRITO) != 1 ||
        contador(datos3, C_RF_VMCALL) != 1)
        falla("el control negativo de RF no encontró las tres alteraciones",
              (uint64_t)contador(datos3, C_RF_VENTANA) << 32 | contador(datos3, C_RF_ESCRITO) << 16 |
                  contador(datos3, C_RF_VMCALL));
    kal42_puts("H10DC caso 3 OK\n");
}

int main(void)
{
    os2exec_init(&x, &os2exec_ops_sel4);
    gen_task_ready();
    caso_1();
    caso_2();
    caso_3();
    kal42_puts("H10DC OK " OS2SEL4_CONFIG "\n");
    kal42_halt();
}
