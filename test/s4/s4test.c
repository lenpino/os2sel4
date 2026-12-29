/*
 * Test personality of the S4 image (Spec S4, "Pruebas"; B only). For every
 * case it creates an OS/2 task with the monitor, maps code (0x10000, R|X),
 * the TIB block (0x20000, R|W, tib_version = 20 at +0x10) and the stack
 * (0x30000, R|W, ESP = 0x40000), writes the code through the load window,
 * starts thread 1 and serves process (thread_start and exception) until it
 * receives the exception. It checks the values, replies and ends the process.
 * It repeats the series three times and compares memctl.stats and task.stats
 * between the first and the last (no leaks). Prints «S4 caso <n> OK» per case
 * and «S4 OK B», or «S4 FALLA <caso> <motivo>».
 *
 * S8 amendment (R8, OS/2 part): the personality uses vmctl and lib/os2mem/
 * (objects, GDT and DosAllocMem), follows the OS/2 creation sequence with
 * objects.install of handles 0, 1 and 2 towards the console (D-126) and the
 * termination sequence of D-133, and serves os2proc (thread_start,
 * exception, flush_all) and os2mem. Cases 10 to 16 exercise the handle APIs
 * routed to the console through io and objects. Leak checks add
 * objects.stats and console.stats.
 *
 * S6b amendment (R7; D-154): every process is created and ended with the
 * isolated sequences of lib/os2exec (os2exec_proc_crear, os2exec_iniciar_hilo
 * and os2exec_terminar, through proc since Spec S9); its objects and DosAllocMem go to the
 * private arena of the process, tied to the global floor (D-157). s4test
 * keeps its own os2proc: it is the regression of the monitor, without
 * trampoline.
 */

#include <sel4/sel4.h>

#include "arranque.h"
#include "flags.h"
#include "gen_console_client.h"
#include "gen_cspace.h"
#include "gen_errors.h"
#include "gen_objects_client.h"
#include "gen_os2mem_demux.h"
#include "gen_os2proc_demux.h"
#include "gen_os2proc_const.h"
#include "gen_task_client.h"
#include "gen_vmctl_client.h"
#include "os2exec.h"
#include "os2mem.h"
#include "kal42_boot.h"
#include "servicios.h"
#include "transport_sel4.h"

#define PRIO_MONITOR 100
#define IMAGEN "monitor"

#define DIR_CODIGO 0x10000u
#define DIR_TIB 0x20000u
#define DIR_PILA 0x30000u
#define TAM_PILA 0x10000u
#define ESP_INICIAL 0x40000u
#define TIB_VERSION 20u           /* D-40, at +0x10 of the block */


/* Last exception received (process.exception). */
static struct excepcion {
    int vista;
    struct gen_caller caller;
    uint32_t kind, vector, error, eip, addr, eax, ebx, esp;
} exc;

static struct os2exec x;            /* lib/os2exec: global floor and processes */
static struct os2exec_proc *actual; /* current process: arena and vmctl of lib/os2mem */
static os_procid_t proc_actual;
static unsigned caso_actual;
static const struct os2exec_config config = { IMAGEN, sizeof IMAGEN - 1, PRIO_MONITOR, 0, 0, 0, 0, 0, { 0 }, 0, 0, 0 };
static int flush_all_visto;         /* os2proc.flush_all received (case 15) */
static int centinela_visto;         /* case 17: os2proc.thread_start of thread 2 */
static int esperando_centinela;     /* case 17: thread 1 must not report again */

#define CASO_INTERNO 17u

static void falla(const char *motivo, uint64_t valor) __attribute__((noreturn));
static void falla(const char *motivo, uint64_t valor)
{
    kal42_puts("S4 FALLA ");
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

/* Only the OS/2 threads of the current process. */
static int es_actual(const struct gen_caller *c)
{
    return c->kind == GEN_KIND_OS2 && c->pid == os_procid_index(proc_actual);
}

/* --- os2proc service (D-90; formerly process) ------------------------------------- */

/* os2proc declares no APIRET (decision 19): an unknown caller is a test bug. */
uint32_t os2proc_thread_start(const struct gen_caller *caller, uint32_t *eip, uint32_t *esp, uint32_t *tib,
                              uint32_t *pgdir, uint32_t *tlm, uint32_t *env)
{
    /* Spec H7, R2 (D-291, 1): no environment block in this test; a value other than 0, the same for
     * every thread, that only DosExecPgm would read, and this test does not call it. */
    *env = DIR_TIB;
    /* Guest paging of thread 1 (Spec S10, R3; D-205): block of os2exec_iniciar_hilo. */
    *pgdir = OS2EXEC_BLOQUE_HILO(1);
    *tlm = OS2EXEC_TLM;
    /* Case 17: thread 2 is the sentinel; the error keeps it out of the guest. */
    if (esperando_centinela && es_actual(caller) && caller->tid == 2) {
        centinela_visto = 1;
        return ERROR_INVALID_FUNCTION;
    }
    if (!es_actual(caller) || caller->tid != 1)
        falla("os2proc.thread_start de otro llamador", caller->pid);
    *eip = DIR_CODIGO;
    *esp = ESP_INICIAL;
    *tib = DIR_TIB;
    return 0;
}

uint32_t os2proc_exception(const struct gen_caller *caller, uint32_t kind, uint32_t vector, uint32_t error,
                           uint32_t eip, uint32_t addr, uint32_t eax, uint32_t ebx, uint32_t esp, const uint8_t *datos,
                           uint32_t datos_len, uint32_t *action, uint32_t *number, uint32_t *nparam, uint32_t *info0,
                           uint32_t *info1, uint32_t *entry)
{
    /* Spec H7b, R2: this test personality never delivers; the monitor does not return to the guest. */
    (void)datos;
    (void)datos_len;
    *action = GEN_OS2PROC_ACTION_TERMINATE;
    *number = *nparam = *info0 = *info1 = *entry = 0;
    if (!es_actual(caller))
        falla("os2proc.exception de otro llamador", caller->pid);
    if (esperando_centinela)
        falla("el hilo volvió al invitado tras el error interno", kind);
    exc = (struct excepcion){ 1, *caller, kind, vector, error, eip, addr, eax, ebx, esp };
    return 0;
}

/* DosResetBuffer(0xFFFF) (D-129): nothing is buffered; it only records the call. */
uint32_t os2proc_flush_all(const struct gen_caller *caller)
{
    if (!es_actual(caller))
        falla("os2proc.flush_all de otro llamador", caller->pid);
    flush_all_visto = 1;
    return 0;
}

void os2proc_exit(const struct gen_caller *caller, uint32_t action, uint32_t result)
{
    (void)caller;
    (void)action;
    (void)result;
}

/* Private startup protocol (Spec S6b, R1): the S4 guests have no trampoline. */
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

/* DosCreateThread and DosResumeThread (Spec S10, R7): the S4 guests create no threads. */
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

/* --- os2mem service with lib/os2mem/ (D-131) over the process of lib/os2exec ---------- */

uint32_t os2mem_alloc(const struct gen_caller *caller, uint32_t size, uint32_t flags, uint32_t *addr)
{
    if (!es_actual(caller))
        return ERROR_INVALID_PARAMETER;
    /* Case 17: an APIRET that os2mem.alloc does not declare (8 and 87 only). */
    if (caso_actual == CASO_INTERNO)
        return ERROR_INVALID_HANDLE;
    return os2exec_dos_alloc(&x, actual, size, flags, addr);
}

uint32_t os2mem_free(const struct gen_caller *caller, uint32_t addr, uint32_t *size)
{
    *size = 0;
    if (!es_actual(caller))
        return ERROR_INVALID_ADDRESS;
    return os2exec_dos_free(actual, addr, size);
}

/* DosQueryMem (Spec S10, R6b): not used by this image. */
uint32_t os2mem_query(const struct gen_caller *caller, uint32_t addr, uint32_t size, uint32_t *len, uint32_t *flags)
{
    (void)caller;
    (void)addr;
    *len = size;
    *flags = 0;
    return ERROR_INVALID_ADDRESS;
}

/*
 * Serves the endpoint until a process.exception arrives. A fault notice from
 * the root task (the monitor faulted in the host) ends the test.
 */
static int excepcion_vista(void)
{
    return exc.vista;
}

static int centinela(void)
{
    return centinela_visto;
}

/* Serves the endpoint until listo() is true. */
static void atender(int (*listo)(void))
{
    while (!listo()) {
        seL4_Word badge;
        seL4_MessageInfo_t info = seL4_Recv(GEN_SLOT_ENDPOINT, &badge);
        uint32_t kind = KAL42_BADGE_KIND(badge);
        struct gen_caller caller;
        struct gen_msg req, rep;

        if (kind == 0) {
            os_procid_t fproc = os_procid(0);
            os_vaddr_t dir = os_vaddr(0);
            uint64_t ip = 0;
            uint32_t ftid = 0, ftipo = 0;

            gen_task_fault_info(&fproc, &ftid, &ftipo, &ip, &dir);
            kal42_puts("S4 fallo del monitor tipo=");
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
    }
}

static void esperar_excepcion(void)
{
    exc.vista = 0;
    atender(excepcion_vista);
}

/* --- Cases -------------------------------------------------------------------------- */

struct caso {
    const uint8_t *codigo;
    uint32_t largo;
    void (*verificar)(void);
    const uint8_t *datos;      /* optional: bytes written at DIR_ARGS */
    uint32_t n_datos;
};

/* DosAllocMem arguments of case 8, on the stack (D-22: EDX = block). */
#define DIR_ARGS 0x3F000u
#define DIR_PPB (DIR_ARGS + 12)

static void excepcion(uint32_t kind, uint32_t vector)
{
    if (exc.kind != kind || exc.vector != vector)
        falla("kind y vector", (uint64_t)exc.kind << 32 | exc.vector);
}

/* Case 1 (milestone 3): mov eax, 0xFFFF0001 · vmcall · ud2. */
static const uint8_t codigo_1[] = { 0xB8, 0x01, 0x00, 0xFF, 0xFF, 0x0F, 0x01, 0xC1, 0x0F, 0x0B };

static void verificar_1(void)
{
    excepcion(1, 6);
    if (exc.eip != DIR_CODIGO + 8)
        falla("eip", exc.eip);
    if (exc.eax != ERROR_INVALID_FUNCTION)
        falla("eax", exc.eax);
}

/* Case 2 (TIB): mov eax, fs:[0x10] · ud2. */
static const uint8_t codigo_2[] = { 0x64, 0xA1, 0x10, 0x00, 0x00, 0x00, 0x0F, 0x0B };

static void verificar_2(void)
{
    excepcion(1, 6);
    if (exc.eax != TIB_VERSION)
        falla("eax", exc.eax);
}

/* Case 3 (FS limit): mov eax, fs:[0x2E] · ud2. */
static const uint8_t codigo_3[] = { 0x64, 0xA1, 0x2E, 0x00, 0x00, 0x00, 0x0F, 0x0B };

static void verificar_3(void)
{
    excepcion(1, 13);
    if (exc.error != 0 || exc.eip != DIR_CODIGO)
        falla("código de error o eip", (uint64_t)exc.error << 32 | exc.eip);
}

/* Case 4 (LDT selector): mov ax, 0x0F · mov ds, ax · ud2. */
static const uint8_t codigo_4[] = { 0x66, 0xB8, 0x0F, 0x00, 0x8E, 0xD8, 0x0F, 0x0B };

static void verificar_4(void)
{
    excepcion(1, 13);
    if (exc.error != 0x0C || exc.eip != DIR_CODIGO + 4)
        falla("código de error o eip", (uint64_t)exc.error << 32 | exc.eip);
}

/* Case 5 (write to code): mov dword [0x10000], 0. */
static const uint8_t codigo_5[] = { 0xC7, 0x05, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0F, 0x0B };

static void verificar_5(void)
{
    excepcion(2, 0);
    if (exc.addr != DIR_CODIGO)
        falla("addr", exc.addr);
}

/* Case 6 (null pointer): mov eax, [0]. */
static const uint8_t codigo_6[] = { 0xA1, 0x00, 0x00, 0x00, 0x00, 0x0F, 0x0B };

static void verificar_6(void)
{
    excepcion(2, 0);
    if (exc.addr != 0)
        falla("addr", exc.addr);
}

/* Case 7 (CPUID): xor eax, eax · cpuid · ud2. */
static const uint8_t codigo_7[] = { 0x31, 0xC0, 0x0F, 0xA2, 0x0F, 0x0B };

static void verificar_7(void)
{
    excepcion(1, 6);
    if (exc.eax < 1)
        falla("eax", exc.eax);
}

/*
 * Case 8 (real API): DosAllocMem (DLL 1, ordinal 299) with the argument
 * block at 0x3F000 · mov ebx, [ppb] · ud2.
 *   mov eax, 0x0001012B · mov edx, 0x3F000 · vmcall · mov ebx, [0x3F00C] · ud2
 */
static const uint8_t codigo_8[] = { 0xB8, 0x2B, 0x01, 0x01, 0x00, 0xBA, 0x00, 0xF0, 0x03, 0x00, 0x0F, 0x01,
                                    0xC1, 0x8B, 0x1D, 0x0C, 0xF0, 0x03, 0x00, 0x0F, 0x0B };
/* Block in stack order: ppb, cb, flag (api/doscalls.toml). */
static const uint8_t args_8[] = {
    0x0C, 0xF0, 0x03, 0x00,                     /* ppb = 0x3F00C */
    0x00, 0x00, 0x01, 0x00,                     /* cb = 0x10000 */
    PAG_READ | PAG_WRITE | PAG_COMMIT, 0, 0, 0, /* flag */
};

static void verificar_8(void)
{
    excepcion(1, 6);
    if (exc.eax != 0)
        falla("eax", exc.eax);
    if (exc.ebx < 0x10000u || exc.ebx % 0x10000u != 0)
        falla("ebx", exc.ebx);
}

/* Case 9 (invalid pointer): DosAllocMem with EDX = 0 · ud2. */
static const uint8_t codigo_9[] = { 0xB8, 0x2B, 0x01, 0x01, 0x00, 0x31, 0xD2, 0x0F, 0x01, 0xC1, 0x0F, 0x0B };

static void verificar_9(void)
{
    excepcion(1, 6);
    if (exc.eax != ERROR_INVALID_ADDRESS)
        falla("eax", exc.eax);
}

/*
 * Cases 10 to 16 (Spec S8, «Fachada OS/2»): handle APIs routed through io and
 * objects. Argument blocks start at DIR_ARGS; the output words are at
 * DIR_SALIDA and the buffer at DIR_TEXTO, all inside the committed stack.
 */
#define DIR_SALIDA 0x3F0F0u
#define DIR_TEXTO 0x3F100u
#define LE(v) (uint8_t)(v), (uint8_t)((v) >> 8), (uint8_t)((v) >> 16), (uint8_t)((v) >> 24)

/* mov eax, api · mov edx, DIR_ARGS + off · vmcall */
#define LLAMADA(api, off) 0xB8, LE(0x00010000u | (api)), 0xBA, LE(DIR_ARGS + (off)), 0x0F, 0x01, 0xC1
#define MOV_EBX_SALIDA 0x8B, 0x1D, LE(DIR_SALIDA)   /* mov ebx, [DIR_SALIDA] */
#define UD2 0x0F, 0x0B

#define DOS_QUERY_HTYPE 224u
#define DOS_RESET_BUFFER 254u
#define DOS_SET_FILE_PTR 256u
#define DOS_CLOSE 257u
#define DOS_WRITE 282u
#define DOS_ALLOC_MEM 299u
#define DOS_FREE_MEM 304u

/* Case 10: DosWrite(1, "S4 hola\r\n", 9, &n) · mov ebx, [n] · ud2. */
static const uint8_t codigo_10[] = { LLAMADA(DOS_WRITE, 0), MOV_EBX_SALIDA, UD2 };
static const uint8_t args_10[] = {
    LE(1), LE(DIR_TEXTO), LE(9), LE(DIR_SALIDA),
    [DIR_TEXTO - DIR_ARGS] = 'S', '4', ' ', 'h', 'o', 'l', 'a', '\r', '\n',
};

static void verificar_10(void)
{
    excepcion(1, 6);
    if (exc.eax != 0 || exc.ebx != 9)
        falla("eax o n", (uint64_t)exc.eax << 32 | exc.ebx);
}

/* Case 11: DosWrite(7, …): no entry at index 7. */
static const uint8_t codigo_11[] = { LLAMADA(DOS_WRITE, 0), UD2 };
static const uint8_t args_11[] = { LE(7), LE(DIR_TEXTO), LE(9), LE(DIR_SALIDA) };

static void verificar_11(void)
{
    excepcion(1, 6);
    if (exc.eax != ERROR_INVALID_HANDLE)
        falla("eax", exc.eax);
}

/* Case 12: DosSetFilePtr(1, 0, FILE_BEGIN, &p) on the console. */
static const uint8_t codigo_12[] = { LLAMADA(DOS_SET_FILE_PTR, 0), UD2 };
static const uint8_t args_12[] = { LE(1), LE(0), LE(0), LE(DIR_SALIDA) };

static void verificar_12(void)
{
    excepcion(1, 6);
    if (exc.eax != ERROR_SEEK_ON_DEVICE)
        falla("eax", exc.eax);
}

/* Case 13: DosQueryHType(1, &t, &a) · mov ebx, [t] · ud2. */
static const uint8_t codigo_13[] = { LLAMADA(DOS_QUERY_HTYPE, 0), MOV_EBX_SALIDA, UD2 };
static const uint8_t args_13[] = { LE(1), LE(DIR_SALIDA), LE(DIR_SALIDA + 4) };

static void verificar_13(void)
{
    excepcion(1, 6);
    if (exc.eax != 0 || (exc.ebx & 0xFF) != 1)
        falla("eax o tipo", (uint64_t)exc.eax << 32 | exc.ebx);
}

/* Case 14: DosClose(2) · mov ebx, eax · DosWrite(2, …) · ud2. */
static const uint8_t codigo_14[] = { LLAMADA(DOS_CLOSE, 0), 0x89, 0xC3, LLAMADA(DOS_WRITE, 0x10), UD2 };
static const uint8_t args_14[] = { LE(2), LE(0), LE(0), LE(0), LE(2), LE(DIR_TEXTO), LE(9), LE(DIR_SALIDA) };

static void verificar_14(void)
{
    excepcion(1, 6);
    if (exc.ebx != 0 || exc.eax != ERROR_INVALID_HANDLE)
        falla("close o write", (uint64_t)exc.ebx << 32 | exc.eax);
}

/* Case 15: DosResetBuffer(0xFFFF) goes to os2proc.flush_all. */
static const uint8_t codigo_15[] = { LLAMADA(DOS_RESET_BUFFER, 0), UD2 };
static const uint8_t args_15[] = { LE(0xFFFF) };

static void verificar_15(void)
{
    excepcion(1, 6);
    if (exc.eax != 0 || !flush_all_visto)
        falla("eax o flush_all", (uint64_t)exc.eax << 32 | (uint32_t)flush_all_visto);
}

/*
 * Case 16: DosAllocMem as in case 8, then DosFreeMem of that address:
 * mov ebx, [ppb] · mov [DIR_ARGS + 0x10], ebx · DosFreeMem · ud2.
 */
static const uint8_t codigo_16[] = { LLAMADA(DOS_ALLOC_MEM, 0), 0x8B, 0x1D, LE(DIR_PPB), 0x89, 0x1D, LE(DIR_ARGS + 0x10),
                                     LLAMADA(DOS_FREE_MEM, 0x10), UD2 };

static void verificar_16(void)
{
    excepcion(1, 6);
    if (exc.eax != 0 || exc.ebx < 0x10000u || exc.ebx % 0x10000u != 0)
        falla("eax o dirección", (uint64_t)exc.eax << 32 | exc.ebx);
    if (arena_buscar(&actual->arena, exc.ebx) >= 0)
        falla("la reserva sigue en la arena", exc.ebx);
}

/*
 * Case 17: DosAllocMem answered with an APIRET that os2mem.alloc does not
 * declare (6). The monitor reports kind 5 (D-92, D-128) with the status in
 * vector and (dll << 16) | ordinal in error, and the thread does not resume:
 * a thread 2 of the same priority is started afterwards and its
 * thread_start must arrive before anything else from thread 1 (the ud2).
 */
static const uint8_t codigo_17[] = { LLAMADA(DOS_ALLOC_MEM, 0), UD2 };

static void verificar_17(void)
{
    excepcion(5, ERROR_INVALID_HANDLE);
    if (exc.error != (1u << 16 | DOS_ALLOC_MEM) || exc.caller.tid != 1)
        falla("error del kind 5", exc.error);
    esperando_centinela = 1;
    centinela_visto = 0;
    {
        uint32_t creada = 0;   /* Spec S11: the monitor zeroes the window of the slot before entering */

        exigir("vmctl.window_create centinela", gen_vmctl_window_create(proc_actual, 2, &creada), OS_OK);
    }
    exigir("task.create_thread centinela", gen_task_create_thread(proc_actual, 2, PRIO_MONITOR), OS_OK);
    exigir("task.start_thread centinela", gen_task_start_thread(proc_actual, 2), OS_OK);
    atender(centinela);
    esperando_centinela = 0;
}

#define CASO(n) { codigo_##n, sizeof codigo_##n, verificar_##n, 0, 0 }
#define CASO_ARGS(n, a) { codigo_##n, sizeof codigo_##n, verificar_##n, a, sizeof a }

static const struct caso casos[] = {
    CASO(1), CASO(2), CASO(3), CASO(4), CASO(5), CASO(6), CASO(7),
    { codigo_8, sizeof codigo_8, verificar_8, args_8, sizeof args_8 },
    CASO(9),
    CASO_ARGS(10, args_10), CASO_ARGS(11, args_11), CASO_ARGS(12, args_12), CASO_ARGS(13, args_13),
    CASO_ARGS(14, args_14), CASO_ARGS(15, args_15), CASO_ARGS(16, args_8), CASO_ARGS(17, args_8),
};

#define NCASOS (sizeof casos / sizeof casos[0])
#define VUELTAS 3

/* Writes n bytes into [dir, dir + n) of the process through the load window. */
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

static void correr(unsigned n)
{
    const struct caso *c = &casos[n - 1];
    static const uint8_t tib[0x14] = { [0x10] = TIB_VERSION };
    struct os2exec_error e;

    caso_actual = n;
    flush_all_visto = 0;
    /* OS/2 creation sequence of lib/os2exec (Spec S8, «Secuencias de la personalidad»; D-154). */
    exigir("os2exec_proc_crear", os2exec_proc_crear(&x, &config, &actual, &e), OS_OK);
    proc_actual = actual->proc;
    exigir("objeto código", os2mem_objeto(&actual->arena, &actual->vm, DIR_CODIGO, 0x1000, PAG_READ | PAG_EXECUTE),
           0);
    exigir("objeto TIB", os2mem_objeto(&actual->arena, &actual->vm, DIR_TIB, 0x1000, PAG_READ | PAG_WRITE), 0);
    exigir("objeto pila", os2mem_objeto(&actual->arena, &actual->vm, DIR_PILA, TAM_PILA, PAG_READ | PAG_WRITE), 0);
    cargar(DIR_CODIGO, c->codigo, c->largo, 0x1000);
    cargar(DIR_TIB, tib, sizeof tib, 0x1000);
    if (c->datos != 0)
        cargar(DIR_ARGS, c->datos, c->n_datos, 0x1000);
    /* GDT of thread 1, objects.install of 0, 1 and 2, create_thread and start_thread. */
    exigir("os2exec_iniciar_hilo", os2exec_iniciar_hilo(&x, actual, &config, &e), OS_OK);
    esperar_excepcion();
    if (exc.caller.pid != os_procid_index(proc_actual) || exc.caller.tid != 1)
        falla("llamador de exception", exc.caller.pid);
    c->verificar();
    /* Termination of lib/os2exec, through proc since S9 (FAULT with the kind of the exception). */
    exigir("os2exec_terminar", os2exec_terminar(&x, actual, OS2EXEC_FAULT, exc.kind), OS_OK);
    kal42_puts("S4 caso ");
    kal42_put_dec(n);
    kal42_puts(" OK\n");
}

struct contadores {
    uint64_t libres, usados;     /* vmctl.stats */
    uint8_t mem[60];             /* its tables, not compared */
    uint32_t n_mem;
    uint32_t espacios;
    uint64_t ut;                 /* task.stats */
    uint32_t tareas;
    uint32_t handles, tablas;    /* objects.stats */
    uint32_t refs;               /* console.stats */
};

static void contar(struct contadores *c)
{
    os_size_t ut = os_size(0);

    exigir("vmctl.stats", gen_vmctl_stats(&c->libres, &c->usados, &c->espacios, c->mem, sizeof c->mem, &c->n_mem), OS_OK);
    exigir("task.stats", gen_task_stats(&ut, &c->tareas), OS_OK);
    exigir("objects.stats", gen_objects_stats(&c->handles, &c->tablas), OS_OK);
    exigir("console.stats", gen_console_stats(&c->refs), OS_OK);
    c->ut = os_size_v(ut);
}

int main(void)
{
    struct contadores primera = { 0 }, ultima;
    unsigned v, n;

    os2exec_init(&x, &os2exec_ops_sel4);
    gen_task_ready();
    for (v = 0; v < VUELTAS; v++) {
        for (n = 1; n <= NCASOS; n++)
            correr(n);
        if (v == 0)
            contar(&primera);
    }
    contar(&ultima);
    caso_actual = 0;
    if (primera.libres != ultima.libres || primera.usados != ultima.usados || primera.espacios != ultima.espacios)
        falla("fuga en vmctl.stats", primera.usados << 32 | ultima.usados);
    if (primera.ut != ultima.ut || primera.tareas != ultima.tareas)
        falla("fuga en task.stats", primera.ut ^ ultima.ut);
    if (primera.handles != ultima.handles || primera.tablas != ultima.tablas)
        falla("fuga en objects.stats", (uint64_t)primera.handles << 32 | ultima.handles);
    if (primera.refs != ultima.refs)
        falla("fuga en console.stats", (uint64_t)primera.refs << 32 | ultima.refs);
    if (ultima.usados != 0 || ultima.espacios != 0 || ultima.handles != 0 || ultima.refs != 0)
        falla("contadores al terminar", ultima.usados << 32 | ultima.handles);
    kal42_puts("S4 OK " OS2SEL4_CONFIG "\n");
    kal42_halt();
}
