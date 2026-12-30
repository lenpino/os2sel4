/*
 * Test personality of the S10P image (Spec S10, R2 and R3; D-204, D-205; B
 * only). Like s4test, for every case it creates an OS/2 task with the
 * monitor and lib/os2exec, maps code (0x10000, R|X), the TIB block (0x20000,
 * R|W) and the stack (0x30000, R|W), and loads the code through the load
 * window. Since R3, lib/os2exec reserves the internal regions of every
 * thread (os2exec_reservar_hilo, D-205): its GDT and its per-thread block at
 * 0xF400_0000 + tid × 0x4000 (directory and table read-write in the EPT,
 * provisional, D-205, modification of R2; thread-local frame read-write);
 * os2proc.thread_start hands the monitor pgdir and tlm (0x1BC0_0000), so
 * every thread runs with guest paging. The monitor writes the directory and
 * the table, enters with CR0.PG = 1, CR4.PSE = 1 and CR3 = pgdir and logs
 * the registers it reads back (test-s10p.sh checks them).
 *   1 paginacion  a VMCALL that is not in the map and DosWrite of a buffer
 *                 with paging; a load of DS (implicit access of the CPU to
 *                 the supervisor GDT, D-205) and a read of the TIB block
 *   2 pf          a read above the identity limit (D-16): #PF, exit 0 with
 *                 vector 14 and the linear address
 *   3 hilos       two threads on the same core with the same linear address
 *                 of the thread-local page: thread 1 writes it and sleeps
 *                 (DosSleep), thread 2 reads it (zero), writes its own value
 *                 and reads it back; thread 1 then reads its own value.
 *                 Thread 2 also passes DosAllocMem an output pointer into
 *                 the thread-local page: the address lands in the frame of
 *                 thread 2 and the frame of thread 1 is untouched.
 *                 Then, invariant of D-205 (4): the directory and the table
 *                 of each thread, read through the load window, are
 *                 compared word by word with what the monitor wrote
 *                 (paginacion_llenar): «S10P bloque tid=<t> sin cambios», or
 *                 one «S10P bloque tid=<t> <directorio|tabla> entrada=<i>
 *                 escrito=<x> leido=<x>» line per differing entry
 *   4 gdt         (R3) an API pointer to the GDT (DosAllocMem with ppb in
 *                 it) gives ERROR_INVALID_ADDRESS, and a read of the GDT
 *                 from the guest gives #PF (present, user: error 5)
 *   5 tlm         (R3) the guest copies «S10P cruce» across the upper edge
 *                 of the thread-local page (into a committed page at
 *                 0x1BC0_1000) and writes it with DosWrite (the monitor
 *                 splits the range: the first 5 bytes come from the frame of
 *                 the thread); DosWrite leaves the count and DosAllocMem the
 *                 address in the thread-local page, and the facade finds
 *                 them in the frame of the block
 *   6 sin bloque  (R3) os2proc.thread_start with pgdir = 0: the monitor
 *                 rejects it (internal error, kind 5) and the thread never
 *                 enters the guest
 *   7 medida      (R3) cost with lib/clock, from os2proc.thread_start to
 *                 os2proc.exception, of four runs of the same code: none,
 *                 VMCALLs (DosSleep(0)), CPUIDs and reads of one dword per
 *                 page of 4 MB. «S10P medida <nombre> n=<n> ns=<t>»
 *   8 sonda G     (R5b) the probe of the monitor (OS2_PRUEBA_EPOCA) writes
 *                 G, read-only in the task: VM fault at KAL42_EPOCH_GLOBAL
 *   9 sonda       (R5b) the probe writes at the address that G would have in
 *     ventana     the host window, which is not mapped: VM fault there; after
 *                 both, vmctl.stats is back at rest («S10P reposo tras las
 *                 sondas»)
 *  10 épocas      (R5b; D-213) thread A repeats DosQueryHType(1, X, attr),
 *                 so the monitor writes into X, while thread B repeats
 *                 DosFreeMem(X) and DosAllocMem, which hands out X again.
 *                 After every DosFreeMem the personality commits a page in
 *                 a process C that never runs, writes a signature in it
 *                 through the load window and keeps the last four: memory
 *                 reclaims the frames of X when (E) holds and hands them to
 *                 C. Every signature must stay intact, no monitor faults,
 *                 and vmctl.space_stats of A's process must show retained
 *                 and reclaimed frames («S10P épocas ...»); test-s10p.sh
 *                 also requires that memory handed frames of X to C
 *                 («memoria: prueba de épocas pid=<p> ... entregados=<n>»,
 *                 n > 0, OS2_PRUEBA_EPOCA)
 *  11 remapeo     (R5b; precision of D-213, point 2) thread B frees X and
 *                 asks for it again while the monitor of thread A is inside
 *                 the forced window, so the old frame is retained and still
 *                 in the host window at the same address: DosAllocMem must
 *                 hand out X, the pending copy of the monitor (pType) must
 *                 land in the new frame, and after the retained frame is
 *                 reclaimed (third DosAllocMem) a read through the host
 *                 window (DosWrite from X + 4) must give the content of the
 *                 new frame («S10P remapeo» on COM1). It depends on seL4
 *                 17.0.0 overwriting a present 4 KB entry and unmapPage
 *                 checking the frame (src/arch/x86/kernel/vspace.c)
 * Prints «S10P caso <n> OK» per case and «S10P OK B», or «S10P FALLA <caso>
 * <motivo> <valor>».
 */

#include <sel4/sel4.h>

#include "arranque.h"
#include "clock.h"
#include "flags.h"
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
#include "paginacion.h"
#include "kal42_boot.h"
#include "servicios.h"
#include "transport_sel4.h"

#define PRIO_MONITOR 100
#define IMAGEN "monitor"

#define DIR_CODIGO 0x10000u
#define DIR_CODIGO_2 (DIR_CODIGO + 0x800u)   /* entry of thread 2 */
#define DIR_TIB 0x20000u
#define DIR_PILA 0x30000u
#define TAM_PILA 0x10000u
#define ESP_INICIAL 0x40000u
#define ESP_HILO_2 0x38000u
#define TIB_VERSION 20u
#define DIR_ARGS 0x3F000u
#define DIR_SALIDA 0x3F0F0u
#define DIR_TEXTO 0x3F100u
#define DIR_MEDIDA 0x400000u   /* 4 MB object of the memory loop of case 7 */
#define TAM_MEDIDA 0x400000u

#define TLM OS2EXEC_TLM
#define BLOQUE(tid) OS2EXEC_BLOQUE_HILO(tid)
#define GDT(tid) OS2EXEC_GDT(tid)
#define LIMITE 0x40000000u   /* identity limit of the monitor (D-16) */
#define PROT_R 0x1u
#define PROT_W 0x2u
#define EXACT 0x1u
#define COMMIT 0x2u

#define HILOS 3   /* tids 1 and 2 */
#define SONDA_EPOCA_G 0xE9000000u         /* monitor.c, OS2_PRUEBA_EPOCA */
#define SONDA_EPOCA_VENTANA 0xE9001000u
#define KIND_FALLO_MONITOR 100u           /* cases 8 and 9: a VM fault of the monitor, not an exception */
#define KIND_EXCEPCION 1u
#define KIND_INTERNO 5u

/* Case 10 (R5b): DosQueryHType and DosFreeMem, the variables of the guest and process C. */
#define DOS_QUERY_HTYPE 224u
#define DOS_FREE_MEM 304u
#define ARGS_HTYPE 0x00u        /* hFile, pType, pAttr */
#define ARGS_FREE 0x20u         /* pb */
#define ARGS_ALLOC 0x30u        /* ppb, cb, flag */
#define VAR_X (DIR_ARGS + 0x40u)   /* X, written by DosAllocMem of thread B */
#define VAR_FIN (DIR_ARGS + 0x44u) /* 1 once thread B ends */
/* The four words of the forced window of lib/guestmem (PRUEBA_VENTANA of monitor.c). */
#define VAR_ARMADO (DIR_ARGS + 0x48u)
#define VAR_AVISO (DIR_ARGS + 0x4Cu)
#define VAR_LIBERADO (DIR_ARGS + 0x50u)
#define VAR_VENTANAS (DIR_ARGS + 0x54u)
#define VENTANAS_MIN 50u
#define ITERACIONES_B 200u
#define DIR_C 0x100000u         /* the pages of process C, 64 KB apart */
#define PAGINAS_C 4u
#define FIRMA 0x5EA1C0DEu
#define ERROR_INVALID_ADDRESS_RC 487u

/* Exceptions received, per tid. */
static struct excepcion {
    int vista;
    uint32_t kind, vector, error, eip, addr, eax, ebx, esp;
} exc[HILOS];

static struct os2exec x;
static struct os2exec_proc *actual;
static os_procid_t proc_actual;
static unsigned caso_actual;
static const struct os2exec_config config = { IMAGEN, sizeof IMAGEN - 1, PRIO_MONITOR, 0, 0, 0, 0, 0, { 0 }, 0, 0, 0 };
static uint64_t t_inicio, t_fin;   /* case 7: thread_start and exception of thread 1 */
static uint64_t fallo_ip, fallo_dir;   /* cases 8 and 9: the VM fault of the monitor */

/* Case 11: the DosAllocMem calls of thread B and the text written into the new frame of X. */
#define DOS_WRITE_ARGS 0x64u      /* hFile, pBuffer, cbWrite, pcbActual */
#define ARGS_ALLOC_Y 0x80u        /* ppb = VAR_Y, cb, flag */
#define VAR_Y (DIR_ARGS + 0x5Cu)
#define VAR_ATTR (DIR_ARGS + 0x60u)
#define VAR_ESCRITOS (DIR_ARGS + 0x74u)
static const uint8_t marca_11[] = { 0, 0, 0, 0, 'S', '1', '0', 'P', ' ', 'r', 'e', 'm', 'a', 'p', 'e', 'o', '\r', '\n' };
#define LARGO_MARCA (sizeof marca_11 - 4)
static uint32_t allocs_11;
static void remapeo_alloc(uint32_t addr);

/* Case 10: process C, its pages and what was observed. */
static struct os2exec_proc *proc_c;
static uint32_t pasos_c, dir_x, retenidos_max;
static void paso_c(void);

static void falla(const char *motivo, uint64_t valor) __attribute__((noreturn));
static void falla(const char *motivo, uint64_t valor)
{
    kal42_puts("S10P FALLA ");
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

static uint64_t ahora(void)
{
    os_instant_t t;

    exigir("clock_now", clock_now(&t), OS_OK);
    return os_instant_v(t);
}

static int es_actual(const struct gen_caller *c)
{
    return c->kind == GEN_KIND_OS2 && c->pid == os_procid_index(proc_actual) && c->tid >= 1 && c->tid < HILOS;
}

/* --- os2proc service ------------------------------------------------------------------------ */

uint32_t os2proc_thread_start(const struct gen_caller *caller, uint32_t *eip, uint32_t *esp, uint32_t *tib,
                              uint32_t *pgdir, uint32_t *tlm, uint32_t *env)
{
    /* Spec H7, R2 (D-291, 1): no environment block in this test; a value other than 0, the same for
     * every thread, that only DosExecPgm would read, and this test does not call it. */
    *env = DIR_TIB;
    if (!es_actual(caller))
        falla("os2proc.thread_start de otro llamador", caller->pid);
    *eip = caller->tid == 1 ? DIR_CODIGO : DIR_CODIGO_2;
    /* Cases 8 and 9: probe values of the monitor (OS2_PRUEBA_EPOCA); the thread never enters the guest. */
    if (caso_actual == 8)
        *eip = SONDA_EPOCA_G;
    else if (caso_actual == 9)
        *eip = SONDA_EPOCA_VENTANA;
    *esp = caller->tid == 1 ? ESP_INICIAL : ESP_HILO_2;
    *tib = DIR_TIB;
    /* Case 6: no per-thread block; since R3 the monitor rejects it. */
    *pgdir = caso_actual == 6 ? 0 : BLOQUE(caller->tid);
    *tlm = TLM;
    t_inicio = ahora();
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
    t_fin = ahora();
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
    uint32_t st;

    if (!es_actual(caller))
        return ERROR_INVALID_PARAMETER;
    st = os2exec_dos_alloc(&x, actual, size, flags, addr);
    /* Case 10: DosAllocMem hands out X again every time. */
    if (caso_actual == 11 && st == 0)
        remapeo_alloc(*addr);
    if (caso_actual == 10 && st == 0) {
        if (dir_x == 0)
            dir_x = *addr;
        else if (*addr != dir_x)
            falla("DosAllocMem no volvió a entregar X", *addr);
    }
    return st;
}

uint32_t os2mem_free(const struct gen_caller *caller, uint32_t addr, uint32_t *size)
{
    uint32_t st;

    *size = 0;
    if (!es_actual(caller))
        return ERROR_INVALID_ADDRESS;
    st = os2exec_dos_free(actual, addr, size);
    /* Case 10: X is retired; process C asks for a page, which may get its frame. */
    if (caso_actual == 10 && st == 0)
        paso_c();
    return st;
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


/* Serves the endpoint until the exceptions of the first n threads arrived. */
static void atender(unsigned n)
{
    for (;;) {
        unsigned t, listos = 0;
        seL4_Word badge;
        seL4_MessageInfo_t info;
        uint32_t kind;
        struct gen_caller caller;
        struct gen_msg req, rep;

        for (t = 1; t <= n; t++)
            listos += exc[t].vista;
        if (listos == n)
            return;
        info = seL4_Recv(GEN_SLOT_ENDPOINT, &badge);
        kind = KAL42_BADGE_KIND(badge);
        if (kind == 0) {
            os_procid_t fproc = os_procid(0);
            os_vaddr_t dir = os_vaddr(0);
            uint64_t ip = 0;
            uint32_t ftid = 0, ftipo = 0;

            gen_task_fault_info(&fproc, &ftid, &ftipo, &ip, &dir);
            kal42_puts("S10P fallo del monitor tipo=");
            kal42_put_dec(ftipo);
            kal42_puts(" ip=");
            kal42_put_hex(ip);
            kal42_puts(" dir=");
            kal42_put_hex(os_vaddr_v(dir));
            kal42_puts("\n");
            if ((caso_actual != 8 && caso_actual != 9) || ftid != 1 || exc[1].vista)
                falla("fallo del monitor en el host", os_procid_v(fproc));
            /* Cases 8 and 9: the fault of the probe, recorded as the end of thread 1. */
            exc[1] = (struct excepcion){ 1, KIND_FALLO_MONITOR, ftipo, 0, (uint32_t)ip, (uint32_t)os_vaddr_v(dir), 0, 0, 0 };
            fallo_ip = ip;
            fallo_dir = os_vaddr_v(dir);
            continue;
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

/* --- Guest code ------------------------------------------------------------------------------- */

#define LE(v) (uint8_t)(v), (uint8_t)((v) >> 8), (uint8_t)((v) >> 16), (uint8_t)((v) >> 24)
/* mov eax, (1 << 16) | api · mov edx, DIR_ARGS + off · vmcall */
#define LLAMADA(api, off) 0xB8, LE(0x00010000u | (api)), 0xBA, LE(DIR_ARGS + (off)), 0x0F, 0x01, 0xC1
#define UD2 0x0F, 0x0B
#define DOS_SLEEP 229u
#define DOS_WRITE 282u
#define DOS_ALLOC_MEM 299u

/*
 * Case 1: mov eax, 0xFFFF0001 · vmcall · mov esi, eax · DosWrite(1, texto, 9,
 * &n) · mov bx, 0x53 · mov ds, bx · mov ebx, [0x20010] · mov edi, [n] · ud2.
 */
static const uint8_t codigo_1[] = {
    0xB8, 0x01, 0x00, 0xFF, 0xFF, 0x0F, 0x01, 0xC1,   /* mov eax, 0xFFFF0001 · vmcall */
    0x89, 0xC6,                                       /* mov esi, eax */
    LLAMADA(DOS_WRITE, 0),
    0x66, 0xBB, 0x53, 0x00, 0x8E, 0xDB,               /* mov bx, 0x53 · mov ds, bx */
    0x8B, 0x1D, LE(DIR_TIB + 0x10),                   /* mov ebx, [TIB + 0x10] */
    UD2,
};
static const uint8_t args_1[] = {
    LE(1), LE(DIR_TEXTO), LE(17), LE(DIR_SALIDA),
    [DIR_TEXTO - DIR_ARGS] = 'S', '1', '0', 'P', ' ', 'p', 'a', 'g', 'i', 'n', 'a', 'c', 'i', 'o', 'n', '\r', '\n',
};

/* Case 2: mov eax, [0x40000000] · ud2 (the limit of the identity, D-16). */
static const uint8_t codigo_2[] = { 0xA1, LE(0x40000000u), UD2 };

/*
 * Case 3, thread 1: mov dword [TLM], 0x11111111 · DosSleep(100) · mov ebx,
 * [TLM] · ud2. Thread 2 (at +0x800): mov esi, [TLM] · mov dword [TLM],
 * 0x22222222 · DosAllocMem(TLM + 0x10, 0x1000, RW | COMMIT) · mov eax, esi ·
 * mov ebx, [TLM] · ud2. The address of DosAllocMem must reach the frame of
 * thread 2, not the one of thread 1 (lib/guestmem translates with the
 * thread-local page of the calling thread).
 */
static const uint8_t codigo_3[] = {
    0xC7, 0x05, LE(TLM), LE(0x11111111u),
    LLAMADA(DOS_SLEEP, 0),
    0x8B, 0x1D, LE(TLM),
    UD2,
    [0x800] = 0x8B, 0x35, LE(TLM),                   /* mov esi, [TLM] */
    0xC7, 0x05, LE(TLM), LE(0x22222222u),
    LLAMADA(DOS_ALLOC_MEM, 0x10),
    0x89, 0xF0,                                       /* mov eax, esi */
    0x8B, 0x1D, LE(TLM),
    UD2,
};
static const uint8_t args_3[] = {
    LE(100), 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    LE(TLM + 0x10), LE(0x1000), LE(PAG_READ | PAG_WRITE | PAG_COMMIT),
};

/* Case 4: DosAllocMem(GDT(1), 0x1000, RW | COMMIT) · mov ebx, eax · mov eax, [GDT(1)] · ud2. */
static const uint8_t codigo_4[] = {
    LLAMADA(DOS_ALLOC_MEM, 0),
    0x89, 0xC3,                                       /* mov ebx, eax */
    0xA1, LE(0xF0002000u),                            /* mov eax, [GDT(1)] */
    UD2,
};
static const uint8_t args_4[] = { LE(0xF0002000u), LE(0x1000), LE(PAG_READ | PAG_WRITE | PAG_COMMIT) };

/*
 * Case 5: mov esi, texto · mov edi, TLM + 0xFFB · mov ecx, 12 · rep movsb ·
 * DosWrite(1, TLM + 0xFFB, 12, TLM + 0x100) · mov ebx, eax ·
 * DosAllocMem(TLM + 0x200, 0x1000, RW | COMMIT) · ud2.
 */
#define CRUCE (TLM + 0xFFBu)
static const uint8_t codigo_5[] = {
    0xBE, LE(DIR_TEXTO),                              /* mov esi, texto */
    0xBF, LE(CRUCE),                                  /* mov edi, TLM + 0xFFB */
    0xB9, LE(12),                                     /* mov ecx, 12 */
    0xF3, 0xA4,                                       /* rep movsb */
    LLAMADA(DOS_WRITE, 0),
    0x89, 0xC3,                                       /* mov ebx, eax */
    LLAMADA(DOS_ALLOC_MEM, 0x10),
    UD2,
};
static const uint8_t args_5[] = {
    LE(1), LE(CRUCE), LE(12), LE(TLM + 0x100),
    LE(TLM + 0x200), LE(0x1000), LE(PAG_READ | PAG_WRITE | PAG_COMMIT),
    [DIR_TEXTO - DIR_ARGS] = 'S', '1', '0', 'P', ' ', 'c', 'r', 'u', 'c', 'e', '\r', '\n',
};

/* Case 6: never runs. */
static const uint8_t codigo_6[] = { UD2 };

/*
 * Case 7, with the counts at DIR_ARGS (VMCALLs, CPUIDs, passes over the 4 MB
 * at DIR_MEDIDA): three loops that skip a count of 0, then ud2.
 */
static const uint8_t codigo_7[] = {
    0x8B, 0x3D, LE(DIR_ARGS),                         /*  0: mov edi, [args + 0] */
    0x85, 0xFF, 0x74, 0x10,                           /*  6: test edi, edi · jz 26 */
    LLAMADA(DOS_SLEEP, 0x10),                         /* 10: DosSleep(0) */
    0x4F, 0x75, 0xF0,                                 /* 23: dec edi · jnz 10 */
    0x8B, 0x3D, LE(DIR_ARGS + 4),                     /* 26: mov edi, [args + 4] */
    0x85, 0xFF, 0x74, 0x07,                           /* 32: test edi, edi · jz 43 */
    0x31, 0xC0, 0x0F, 0xA2,                           /* 36: xor eax, eax · cpuid */
    0x4F, 0x75, 0xF9,                                 /* 40: dec edi · jnz 36 */
    0x8B, 0x3D, LE(DIR_ARGS + 8),                     /* 43: mov edi, [args + 8] */
    0x85, 0xFF, 0x74, 0x18,                           /* 49: test edi, edi · jz 77 */
    0xBE, LE(DIR_MEDIDA),                             /* 53: mov esi, DIR_MEDIDA */
    0x8B, 0x06,                                       /* 58: mov eax, [esi] */
    0x81, 0xC6, LE(0x1000),                           /* 60: add esi, 0x1000 */
    0x81, 0xFE, LE(DIR_MEDIDA + TAM_MEDIDA),          /* 66: cmp esi, end */
    0x72, 0xF0,                                       /* 72: jb 58 */
    0x4F, 0x75, 0xE8,                                 /* 74: dec edi · jnz 53 */
    UD2,                                              /* 77 */
};

/*
 * Case 10, thread A: esi = writes accepted, edi = writes rejected with 487
 * (X freed). pAttr is a fixed word of the argument page, so that only pType
 * goes to X and a forced window (thread B) ends in an accepted write.
 * loop: X = [VAR_X] · DosQueryHType(1, X, DIR_ARGS + 0x60) · count · repeat
 * while [VAR_FIN] = 0; then mov eax, edi · mov ebx, esi · ud2 (eip + 63). Any
 * other return code ends at the second ud2 (eip + 65) with it in eax.
 * Thread B (at +0x800): DosAllocMem(&VAR_X, 0x1000, RW | COMMIT), then
 * ITERACIONES_B times DosFreeMem([VAR_X]) and DosAllocMem again; then
 * [VAR_FIN] = 1 · xor eax, eax · ud2 (eip + 0x800 + 176). In the iterations
 * with an odd count it forces the window of lib/guestmem (OS2_PRUEBA_EPOCA):
 * [VAR_ARMADO] = 1, waits until the monitor of thread A, inside the span of a
 * validated write, sets [VAR_AVISO], frees X, sets [VAR_LIBERADO] and waits
 * until the monitor copied and cleared [VAR_AVISO]; only then DosAllocMem. A
 * failure sets [VAR_FIN] = 1 and ends at the second ud2 (eip + 0x800 + 188)
 * with its code in eax.
 */
static const uint8_t codigo_10[] = {
    0x31, 0xF6,                                       /*  0: xor esi, esi */
    0x31, 0xFF,                                       /*  2: xor edi, edi */
    0xA1, LE(VAR_X),                                  /*  4: mov eax, [VAR_X] */
    0xA3, LE(DIR_ARGS + ARGS_HTYPE + 4),              /*  9: mov [pType], eax */
    0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90,   /* 14: nop (pAttr is fixed, outside X) */
    LLAMADA(DOS_QUERY_HTYPE, ARGS_HTYPE),             /* 22 */
    0x85, 0xC0, 0x74, 0x0A,                           /* 35: test eax, eax · jz 49 */
    0x3D, LE(ERROR_INVALID_ADDRESS_RC),               /* 39: cmp eax, 487 */
    0x75, 0x13,                                       /* 44: jne 65 */
    0x47, 0xEB, 0x01,                                 /* 46: inc edi · jmp 50 */
    0x46,                                             /* 49: inc esi */
    0x83, 0x3D, LE(VAR_FIN), 0x00,                    /* 50: cmp dword [VAR_FIN], 0 */
    0x74, 0xC9,                                       /* 57: je 4 */
    0x89, 0xF8, 0x89, 0xF3,                           /* 59: mov eax, edi · mov ebx, esi */
    UD2,                                              /* 63 */
    UD2,                                              /* 65 */
    [0x800] = 0xBF, LE(ITERACIONES_B),                /*   0: mov edi, ITERACIONES_B */
    LLAMADA(DOS_ALLOC_MEM, ARGS_ALLOC),               /*   5 */
    0x85, 0xC0, 0x0F, 0x85, LE(152),                  /*  18: test eax, eax · jnz 178 */
    0xF7, 0xC7, LE(1),                                /*  26: test edi, 1 */
    0x74, 0x47,                                       /*  32: jz 105 */
    0xC7, 0x05, LE(VAR_ARMADO), LE(1),                /*  34: mov dword [VAR_ARMADO], 1 */
    0x83, 0x3D, LE(VAR_AVISO), 0x01,                  /*  44: cmp dword [VAR_AVISO], 1 */
    0x75, 0xF7,                                       /*  51: jne 44 */
    0xA1, LE(VAR_X),                                  /*  53: mov eax, [VAR_X] */
    0xA3, LE(DIR_ARGS + ARGS_FREE),                   /*  58: mov [pb], eax */
    LLAMADA(DOS_FREE_MEM, ARGS_FREE),                 /*  63 */
    0x85, 0xC0, 0x0F, 0x85, LE(94),                   /*  76: test eax, eax · jnz 178 */
    0xC7, 0x05, LE(VAR_LIBERADO), LE(1),              /*  84: mov dword [VAR_LIBERADO], 1 */
    0x83, 0x3D, LE(VAR_AVISO), 0x00,                  /*  94: cmp dword [VAR_AVISO], 0 */
    0x75, 0xF7,                                       /* 101: jne 94 */
    0xEB, 0x1F,                                       /* 103: jmp 136 */
    0xA1, LE(VAR_X),                                  /* 105: mov eax, [VAR_X] */
    0xA3, LE(DIR_ARGS + ARGS_FREE),                   /* 110: mov [pb], eax */
    LLAMADA(DOS_FREE_MEM, ARGS_FREE),                 /* 115 */
    0x85, 0xC0, 0x0F, 0x85, LE(42),                   /* 128: test eax, eax · jnz 178 */
    LLAMADA(DOS_ALLOC_MEM, ARGS_ALLOC),               /* 136 */
    0x85, 0xC0, 0x0F, 0x85, LE(21),                   /* 149: test eax, eax · jnz 178 */
    0x4F,                                             /* 157: dec edi */
    0x0F, 0x85, LE((uint32_t)-138),                   /* 158: jnz 26 */
    0xC7, 0x05, LE(VAR_FIN), LE(1),                   /* 164: mov dword [VAR_FIN], 1 */
    0x31, 0xC0,                                       /* 174: xor eax, eax */
    UD2,                                              /* 176 */
    0xC7, 0x05, LE(VAR_FIN), LE(1),                   /* 178: mov dword [VAR_FIN], 1 */
    UD2,                                              /* 188 */
};
static const uint8_t args_10[] = {
    [ARGS_HTYPE] = LE(1), 0, 0, 0, 0, LE(DIR_ARGS + 0x60u),
    [ARGS_ALLOC] = LE(VAR_X), LE(0x1000), LE(PAG_READ | PAG_WRITE | PAG_COMMIT),
};

/*
 * Case 11, thread A: waits until X exists · DosQueryHType(1, X, VAR_ATTR)
 * (its write to X takes the forced window) · mov esi, eax · waits for
 * [VAR_FIN] · DosWrite(1, X + 4, LARGO_MARCA, VAR_ESCRITOS) · mov ebx, esi ·
 * ud2 (eip + 71): eax = DosWrite, ebx = DosQueryHType. Thread B (at +0x800):
 * [VAR_ARMADO] = 1 · DosAllocMem(&VAR_X) · waits for [VAR_AVISO] = 1 ·
 * DosFreeMem(X) · DosAllocMem(&VAR_X) (X again, with the old frame retained) ·
 * [VAR_LIBERADO] = 1 · waits for [VAR_AVISO] = 0 · DosAllocMem(&VAR_Y), which
 * reclaims the old frame · [VAR_FIN] = 1 · xor eax, eax · ud2 (eip + 0x800 +
 * 144); a failure sets [VAR_FIN] = 1 and ends at eip + 0x800 + 156.
 */
static const uint8_t codigo_11[] = {
    0x83, 0x3D, LE(VAR_X), 0x00,                      /*  0: cmp dword [VAR_X], 0 */
    0x74, 0xF7,                                       /*  7: je 0 */
    0xA1, LE(VAR_X),                                  /*  9: mov eax, [VAR_X] */
    0xA3, LE(DIR_ARGS + ARGS_HTYPE + 4),              /* 14: mov [pType], eax */
    LLAMADA(DOS_QUERY_HTYPE, ARGS_HTYPE),             /* 19 */
    0x89, 0xC6,                                       /* 32: mov esi, eax */
    0x83, 0x3D, LE(VAR_FIN), 0x00,                    /* 34: cmp dword [VAR_FIN], 0 */
    0x74, 0xF7,                                       /* 41: je 34 */
    0xA1, LE(VAR_X),                                  /* 43: mov eax, [VAR_X] */
    0x83, 0xC0, 0x04,                                 /* 48: add eax, 4 */
    0xA3, LE(DIR_ARGS + DOS_WRITE_ARGS + 4),          /* 51: mov [pBuffer], eax */
    LLAMADA(DOS_WRITE, DOS_WRITE_ARGS),               /* 56 */
    0x89, 0xF3,                                       /* 69: mov ebx, esi */
    UD2,                                              /* 71 */
    [0x800] = 0xC7, 0x05, LE(VAR_ARMADO), LE(1),      /*   0: mov dword [VAR_ARMADO], 1 */
    LLAMADA(DOS_ALLOC_MEM, ARGS_ALLOC),               /*  10 */
    0x85, 0xC0, 0x0F, 0x85, LE(115),                  /*  23: test eax, eax · jnz 146 */
    0x83, 0x3D, LE(VAR_AVISO), 0x01,                  /*  31: cmp dword [VAR_AVISO], 1 */
    0x75, 0xF7,                                       /*  38: jne 31 */
    0xA1, LE(VAR_X),                                  /*  40: mov eax, [VAR_X] */
    0xA3, LE(DIR_ARGS + ARGS_FREE),                   /*  45: mov [pb], eax */
    LLAMADA(DOS_FREE_MEM, ARGS_FREE),                 /*  50 */
    0x85, 0xC0, 0x0F, 0x85, LE(75),                   /*  63: test eax, eax · jnz 146 */
    LLAMADA(DOS_ALLOC_MEM, ARGS_ALLOC),               /*  71: X again, the old frame retained */
    0x85, 0xC0, 0x0F, 0x85, LE(54),                   /*  84: test eax, eax · jnz 146 */
    0xC7, 0x05, LE(VAR_LIBERADO), LE(1),              /*  92: mov dword [VAR_LIBERADO], 1 */
    0x83, 0x3D, LE(VAR_AVISO), 0x00,                  /* 102: cmp dword [VAR_AVISO], 0 */
    0x75, 0xF7,                                       /* 109: jne 102 */
    LLAMADA(DOS_ALLOC_MEM, ARGS_ALLOC_Y),             /* 111: reclaims the old frame */
    0x85, 0xC0, 0x0F, 0x85, LE(14),                   /* 124: test eax, eax · jnz 146 */
    0xC7, 0x05, LE(VAR_FIN), LE(1),                   /* 132: mov dword [VAR_FIN], 1 */
    0x31, 0xC0,                                       /* 142: xor eax, eax */
    UD2,                                              /* 144 */
    0xC7, 0x05, LE(VAR_FIN), LE(1),                   /* 146: mov dword [VAR_FIN], 1 */
    UD2,                                              /* 156 */
};
static const uint8_t args_11[] = {
    [ARGS_HTYPE] = LE(1), 0, 0, 0, 0, LE(VAR_ATTR),
    [ARGS_ALLOC] = LE(VAR_X), LE(0x1000), LE(PAG_READ | PAG_WRITE | PAG_COMMIT),
    [DOS_WRITE_ARGS] = LE(1), 0, 0, 0, 0, LE(LARGO_MARCA), LE(VAR_ESCRITOS),
    [ARGS_ALLOC_Y] = LE(VAR_Y), LE(0x1000), LE(PAG_READ | PAG_WRITE | PAG_COMMIT),
};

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

/* Reads n bytes of [dir, dir + n) of the process through the load window (an internal region too). */
static void leer(uint32_t dir, uint8_t *datos, uint32_t n, uint32_t tam)
{
    os_size_t off = os_size(0);
    volatile uint8_t *v;
    uint32_t i;

    exigir("vmctl.load_map (lectura)", gen_vmctl_load_map(proc_actual, os_vaddr(dir), os_size(tam), &off), OS_OK);
    v = (volatile uint8_t *)(KAL42_LOAD_WINDOW + os_size_v(off));
    for (i = 0; i < n; i++)
        datos[i] = v[i];
    exigir("vmctl.load_unmap (lectura)", gen_vmctl_load_unmap(proc_actual), OS_OK);
}

static uint32_t palabra(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/*
 * Invariant of D-205 (4): the monitor never changes the directory and the
 * table after the first entry, and the guest cannot reach them. Reads them
 * through the load window and compares them with paginacion_llenar.
 */
static void comprobar_bloque(uint32_t tid)
{
    static uint32_t escrito[2 * PAG_ENTRADAS];
    os_size_t off = os_size(0);
    volatile uint32_t *v;
    uint32_t i, distintas = 0;

    if (paginacion_llenar(escrito, escrito + PAG_ENTRADAS, BLOQUE(tid), TLM, LIMITE) != 0)
        falla("paginacion_llenar", tid);
    exigir("vmctl.load_map del bloque", gen_vmctl_load_map(proc_actual, os_vaddr(BLOQUE(tid)), os_size(0x2000), &off),
           OS_OK);
    v = (volatile uint32_t *)(KAL42_LOAD_WINDOW + os_size_v(off));
    for (i = 0; i < 2 * PAG_ENTRADAS; i++) {
        uint32_t leido = v[i];

        if (leido == escrito[i])
            continue;
        distintas++;
        kal42_puts("S10P bloque tid=");
        kal42_put_dec(tid);
        kal42_puts(i < PAG_ENTRADAS ? " directorio entrada=" : " tabla entrada=");
        kal42_put_dec(i % PAG_ENTRADAS);
        kal42_puts(" escrito=");
        kal42_put_hex(escrito[i]);
        kal42_puts(" leido=");
        kal42_put_hex(leido);
        kal42_puts("\n");
    }
    exigir("vmctl.load_unmap del bloque", gen_vmctl_load_unmap(proc_actual), OS_OK);
    if (distintas != 0)
        falla("bloque por hilo modificado", distintas);
    kal42_puts("S10P bloque tid=");
    kal42_put_dec(tid);
    kal42_puts(" sin cambios\n");
}

/* Creates the process of case n with its code and data, and starts thread 1. */
static void crear(unsigned n, const uint8_t *codigo, uint32_t largo, const uint8_t *datos, uint32_t n_datos)
{
    static const uint8_t tib[0x14] = { [0x10] = TIB_VERSION };
    struct os2exec_error e;
    unsigned t;

    caso_actual = n;
    for (t = 0; t < HILOS; t++)
        exc[t].vista = 0;
    exigir("os2exec_proc_crear", os2exec_proc_crear(&x, &config, &actual, &e), OS_OK);
    proc_actual = actual->proc;
    exigir("objeto código", os2mem_objeto(&actual->arena, &actual->vm, DIR_CODIGO, 0x1000, PAG_READ | PAG_EXECUTE),
           0);
    exigir("objeto TIB", os2mem_objeto(&actual->arena, &actual->vm, DIR_TIB, 0x1000, PAG_READ | PAG_WRITE), 0);
    exigir("objeto pila", os2mem_objeto(&actual->arena, &actual->vm, DIR_PILA, TAM_PILA, PAG_READ | PAG_WRITE), 0);
    if (n == 7)
        exigir("objeto de la medida",
               os2mem_objeto(&actual->arena, &actual->vm, DIR_MEDIDA, TAM_MEDIDA, PAG_READ | PAG_WRITE), 0);
    cargar(DIR_CODIGO, codigo, largo, 0x1000);
    cargar(DIR_TIB, tib, sizeof tib, 0x1000);
    if (datos != 0)
        cargar(DIR_ARGS, datos, n_datos, 0x1000);
    /* GDT and per-thread block of thread 1 (os2exec_reservar_hilo, D-205), then the thread. */
    exigir("os2exec_iniciar_hilo", os2exec_iniciar_hilo(&x, actual, &config, &e), OS_OK);
}

static void terminar(unsigned n)
{
    exigir("os2exec_terminar", os2exec_terminar(&x, actual, OS2EXEC_FAULT, exc[1].kind), OS_OK);
    kal42_puts("S10P caso ");
    kal42_put_dec(n);
    kal42_puts(" OK\n");
}

static void excepcion(unsigned tid, uint32_t kind, uint32_t vector)
{
    if (exc[tid].kind != kind || exc[tid].vector != vector) {
        kal42_puts("S10P excepción tid=");
        kal42_put_dec(tid);
        kal42_puts(" kind=");
        kal42_put_dec(exc[tid].kind);
        kal42_puts(" vector=");
        kal42_put_dec(exc[tid].vector);
        kal42_puts(" error=");
        kal42_put_hex(exc[tid].error);
        kal42_puts(" eip=");
        kal42_put_hex(exc[tid].eip);
        kal42_puts(" addr=");
        kal42_put_hex(exc[tid].addr);
        kal42_puts("\n");
        falla("kind y vector", (uint64_t)exc[tid].kind << 32 | exc[tid].vector);
    }
}

static void caso_1(void)
{
    crear(1, codigo_1, sizeof codigo_1, args_1, sizeof args_1);
    atender(1);
    excepcion(1, KIND_EXCEPCION, 6);
    if (exc[1].eip != DIR_CODIGO + sizeof codigo_1 - 2)
        falla("eip", exc[1].eip);
    if (exc[1].eax != 0)
        falla("DosWrite", exc[1].eax);
    if (exc[1].ebx != TIB_VERSION)
        falla("TIB tras cargar DS", exc[1].ebx);
    terminar(1);
}

static void caso_2(void)
{
    crear(2, codigo_2, sizeof codigo_2, 0, 0);
    atender(1);
    excepcion(1, KIND_EXCEPCION, 14);
    if (exc[1].addr != 0x40000000u || exc[1].eip != DIR_CODIGO)
        falla("dirección o eip del #PF", (uint64_t)exc[1].addr << 32 | exc[1].eip);
    terminar(2);
}

static void caso_3(void)
{
    struct os2exec_error e;
    uint8_t frame[0x1000];
    uint32_t addr;

    crear(3, codigo_3, sizeof codigo_3, args_3, sizeof args_3);
    /* Thread 2 of the same priority, on the same core, while thread 1 sleeps. */
    exigir("os2exec_reservar_hilo 2", os2exec_reservar_hilo(&x, actual, 2, &e), OS_OK);
    {
        uint32_t creada = 0;   /* Spec S11: the monitor zeroes the window of the slot before entering */

        exigir("vmctl.window_create 2", gen_vmctl_window_create(proc_actual, 2, &creada), OS_OK);
    }
    exigir("task.create_thread 2", gen_task_create_thread(proc_actual, 2, PRIO_MONITOR), OS_OK);
    exigir("task.start_thread 2", gen_task_start_thread(proc_actual, 2), OS_OK);
    atender(2);
    excepcion(1, KIND_EXCEPCION, 6);
    excepcion(2, KIND_EXCEPCION, 6);
    if (exc[2].eax != 0)
        falla("memoria local inicial del hilo 2", exc[2].eax);
    if (exc[2].ebx != 0x22222222u)
        falla("memoria local del hilo 2", exc[2].ebx);
    if (exc[1].ebx != 0x11111111u)
        falla("memoria local del hilo 1", exc[1].ebx);
    /* The output pointer of thread 2 went to its own frame; the frame of thread 1 is untouched. */
    leer(BLOQUE(2) + OS2EXEC_BLOQUE_TLM, frame, sizeof frame, 0x1000);
    addr = palabra(frame + 0x10);
    if (addr == 0 || addr % 0x10000 != 0)
        falla("DosAllocMem del hilo 2 en su memoria local", addr);
    leer(BLOQUE(1) + OS2EXEC_BLOQUE_TLM, frame, sizeof frame, 0x1000);
    if (palabra(frame) != 0x11111111u || palabra(frame + 0x10) != 0)
        falla("memoria local del hilo 1 tras DosAllocMem del hilo 2", palabra(frame + 0x10));
    comprobar_bloque(1);
    comprobar_bloque(2);
    terminar(3);
}

static void caso_4(void)
{
    crear(4, codigo_4, sizeof codigo_4, args_4, sizeof args_4);
    atender(1);
    excepcion(1, KIND_EXCEPCION, 14);
    if (exc[1].ebx != ERROR_INVALID_ADDRESS)
        falla("puntero de API hacia la GDT", exc[1].ebx);
    if (exc[1].addr != GDT(1) || exc[1].eip != DIR_CODIGO + 15 || exc[1].error != 5)
        falla("#PF de la GDT (dirección, eip y código)",
              (uint64_t)exc[1].addr << 32 | (uint64_t)(exc[1].eip & 0xFFFFu) << 16 | exc[1].error);
    terminar(4);
}

static void caso_5(void)
{
    static const uint8_t texto[] = { 'S', '1', '0', 'P', ' ' };
    os_vaddr_t b = os_vaddr(0);
    uint8_t frame[0x1000];
    uint32_t i, addr;

    crear(5, codigo_5, sizeof codigo_5, args_5, sizeof args_5);
    /* The page after the thread-local page, committed: the copy and DosWrite cross into it. */
    exigir("página siguiente a la memoria local",
           gen_vmctl_reserve(proc_actual, os_vaddr(TLM + 0x1000), os_size(0x1000), os_size(0x1000), PROT_R | PROT_W,
                             EXACT | COMMIT, &b),
           OS_OK);
    atender(1);
    excepcion(1, KIND_EXCEPCION, 6);
    if (exc[1].ebx != 0)
        falla("DosWrite desde la memoria local", exc[1].ebx);
    if (exc[1].eax != 0)
        falla("DosAllocMem hacia la memoria local", exc[1].eax);
    /* The writes of the monitor went to the frame of the block. */
    leer(BLOQUE(1) + OS2EXEC_BLOQUE_TLM, frame, sizeof frame, 0x1000);
    if (palabra(frame + 0x100) != 12)
        falla("cuenta de DosWrite en la memoria local", palabra(frame + 0x100));
    addr = palabra(frame + 0x200);
    if (addr == 0 || addr % 0x10000 != 0)
        falla("dirección de DosAllocMem en la memoria local", addr);
    for (i = 0; i < sizeof texto; i++) {
        if (frame[0xFFB + i] != texto[i])
            falla("copia del invitado en la memoria local", i);
    }
    terminar(5);
}

static void caso_6(void)
{
    crear(6, codigo_6, sizeof codigo_6, 0, 0);
    atender(1);
    excepcion(1, KIND_INTERNO, 0);
    if (exc[1].error != 0 || exc[1].addr != TLM)
        falla("error interno sin bloque", (uint64_t)exc[1].error << 32 | exc[1].addr);
    terminar(6);
}

/* One run of case 7 with n VMCALLs, n CPUIDs and n passes; prints its duration. */
static uint64_t medir(const char *nombre, uint32_t vmcalls, uint32_t cpuids, uint32_t pasadas)
{
    const uint8_t args[0x14] = { LE(vmcalls), LE(cpuids), LE(pasadas), 0, 0, 0, 0, LE(0) };
    uint64_t ns;

    crear(7, codigo_7, sizeof codigo_7, args, sizeof args);
    atender(1);
    excepcion(1, KIND_EXCEPCION, 6);
    ns = t_fin - t_inicio;
    exigir("os2exec_terminar", os2exec_terminar(&x, actual, OS2EXEC_FAULT, exc[1].kind), OS_OK);
    kal42_puts("S10P medida ");
    kal42_puts(nombre);
    kal42_puts(" n=");
    kal42_put_dec(vmcalls + cpuids + pasadas);
    kal42_puts(" ns=");
    kal42_put_dec(ns);
    kal42_puts("\n");
    return ns;
}

#define N_VMCALL 100000u
#define N_CPUID 100000u
#define N_PASADAS 10000u   /* × 1024 pages */

static void caso_7(void)
{
    medir("base", 0, 0, 0);
    medir("vmcall", N_VMCALL, 0, 0);
    medir("cpuid", 0, N_CPUID, 0);
    medir("memoria", 0, 0, N_PASADAS);
    medir("base", 0, 0, 0);
    kal42_puts("S10P caso 7 OK\n");
}

/* vmctl.stats at rest: free frames plus the retained tables, used frames and spaces (D-83). */
struct reposo {
    uint64_t libres_y_retenidas, usados;
    uint32_t espacios;
};

static struct reposo reposo(void)
{
    struct reposo r;
    uint8_t t[60];
    uint32_t n = 0, i;

    exigir("vmctl.stats", gen_vmctl_stats(&r.libres_y_retenidas, &r.usados, &r.espacios, t, sizeof t, &n), OS_OK);
    for (i = 0; i + 12 <= n; i += 12)
        r.libres_y_retenidas += palabra(t + i + 4);
    return r;
}

/*
 * Cases 8 and 9 (R5b; D-213 modified): a monitor cannot write G, which is
 * read-only in the task, nor reach it through the host window, where it has no
 * address. The probe of the monitor writes; the VM fault must be at the
 * address written (test-s10p.sh also checks that its ip is the store that the
 * monitor logged). Then the process ends and memory is back at rest.
 */
static void sonda(unsigned n, uint64_t esperada)
{
    crear(n, codigo_6, sizeof codigo_6, 0, 0);
    atender(1);
    if (exc[1].kind != KIND_FALLO_MONITOR || exc[1].vector != seL4_Fault_VMFault)
        falla("la escritura del monitor no falló", (uint64_t)exc[1].kind << 32 | exc[1].vector);
    if (fallo_dir != esperada)
        falla("dirección del fallo del monitor", fallo_dir);
    terminar(n);
}

static void caso_8_y_9(void)
{
    struct reposo antes = reposo(), despues;

    sonda(8, KAL42_EPOCH_GLOBAL);
    sonda(9, KAL42_GUEST_WINDOW + KAL42_EPOCH_GLOBAL);
    despues = reposo();
    if (despues.libres_y_retenidas != antes.libres_y_retenidas || despues.usados != antes.usados ||
        despues.espacios != antes.espacios)
        falla("vmctl.stats en reposo tras las sondas", despues.usados << 32 | despues.espacios);
    kal42_puts("S10P reposo tras las sondas\n");
}

/*
 * Case 10: page i of process C (DIR_C + i × 64 KB). With fill, commits it and
 * fills it with FIRMA through the load window; otherwise checks that every
 * word is still FIRMA and releases it.
 */
static void pagina_c(uint32_t i, int llenar)
{
    uint32_t dir = DIR_C + i * 0x10000u, j;
    os_vaddr_t b = os_vaddr(0);
    os_size_t off = os_size(0);
    volatile uint32_t *v;

    if (llenar)
        exigir("vmctl.reserve en C",
               gen_vmctl_reserve(proc_c->proc, os_vaddr(dir), os_size(0x1000), os_size(0x1000), PROT_R | PROT_W,
                                 EXACT | COMMIT, &b),
               OS_OK);
    exigir("vmctl.load_map en C", gen_vmctl_load_map(proc_c->proc, os_vaddr(dir), os_size(0x1000), &off), OS_OK);
    v = (volatile uint32_t *)(KAL42_LOAD_WINDOW + os_size_v(off));
    for (j = 0; j < 0x1000 / 4; j++) {
        if (llenar)
            v[j] = FIRMA;
        else if (v[j] != FIRMA)
            falla("firma de C modificada", (uint64_t)j << 32 | v[j]);
    }
    exigir("vmctl.load_unmap en C", gen_vmctl_load_unmap(proc_c->proc), OS_OK);
    if (!llenar)
        exigir("vmctl.release en C", gen_vmctl_release(proc_c->proc, os_vaddr(dir), 0), OS_OK);
}

/* vmctl.space_stats of proc: the retained and the reclaimed frames (D-213). */
static void epocas_de(os_procid_t proc, uint32_t *retenidos, uint32_t *recuperados)
{
    uint32_t usuario, interno, tablas, causa;

    exigir("vmctl.space_stats", gen_vmctl_space_stats(proc, &usuario, &interno, &tablas, &causa, retenidos, recuperados),
           OS_OK);
}

/* After every DosFreeMem(X): the oldest page of C is checked and released, a new one is committed and signed. */
static void paso_c(void)
{
    uint32_t retenidos, recuperados;

    epocas_de(proc_actual, &retenidos, &recuperados);
    if (retenidos > retenidos_max)
        retenidos_max = retenidos;
    if (pasos_c >= PAGINAS_C)
        pagina_c(pasos_c % PAGINAS_C, 0);
    pagina_c(pasos_c % PAGINAS_C, 1);
    pasos_c++;
}

static void caso_10(void)
{
    struct os2exec_error e;
    uint8_t args[0x60];
    uint32_t i, retenidos, recuperados, ventanas;

    pasos_c = dir_x = retenidos_max = 0;
    exigir("os2exec_proc_crear de C", os2exec_proc_crear(&x, &config, &proc_c, &e), OS_OK);
    crear(10, codigo_10, sizeof codigo_10, args_10, sizeof args_10);
    exigir("os2exec_reservar_hilo 2", os2exec_reservar_hilo(&x, actual, 2, &e), OS_OK);
    {
        uint32_t creada = 0;   /* Spec S11: the monitor zeroes the window of the slot before entering */

        exigir("vmctl.window_create 2", gen_vmctl_window_create(proc_actual, 2, &creada), OS_OK);
    }
    exigir("task.create_thread 2", gen_task_create_thread(proc_actual, 2, PRIO_MONITOR), OS_OK);
    exigir("task.start_thread 2", gen_task_start_thread(proc_actual, 2), OS_OK);
    atender(2);
    excepcion(1, KIND_EXCEPCION, 6);
    excepcion(2, KIND_EXCEPCION, 6);
    if (exc[2].eip != DIR_CODIGO_2 + 176)
        falla("hilo B: DosFreeMem o DosAllocMem falló", exc[2].eax);
    if (exc[1].eip != DIR_CODIGO + 63)
        falla("hilo A: DosQueryHType devolvió otro código", exc[1].eax);
    if (exc[1].ebx == 0)
        falla("hilo A: ninguna escritura en X", exc[1].eax);
    if (pasos_c != ITERACIONES_B)
        falla("páginas de C", pasos_c);
    epocas_de(proc_actual, &retenidos, &recuperados);
    /* The windows in which thread B freed X between the notice and the copy of the monitor. */
    leer(DIR_ARGS, args, sizeof args, 0x1000);
    ventanas = palabra(args + (VAR_VENTANAS - DIR_ARGS));
    kal42_puts("S10P épocas pid=");
    kal42_put_dec(os_procid_index(proc_actual));
    kal42_puts(" iteraciones=");
    kal42_put_dec(ITERACIONES_B);
    kal42_puts(" escrituras=");
    kal42_put_dec(exc[1].ebx);
    kal42_puts(" rechazadas=");
    kal42_put_dec(exc[1].eax);
    kal42_puts(" retenidos=");
    kal42_put_dec(retenidos_max);
    kal42_puts(" recuperados=");
    kal42_put_dec(recuperados);
    kal42_puts(" ventanas=");
    kal42_put_dec(ventanas);
    kal42_puts("\n");
    if (ventanas < VENTANAS_MIN)
        falla("ventanas forzadas", ventanas);
    if (retenidos_max == 0 || recuperados == 0)
        falla("frames retenidos y recuperados de X", (uint64_t)retenidos_max << 32 | recuperados);
    /* The last pages of C: the monitor never wrote into a frame that C got. */
    for (i = 0; i < PAGINAS_C; i++)
        pagina_c(i, 0);
    exigir("os2exec_terminar de C", os2exec_terminar(&x, proc_c, OS2EXEC_FAULT, 0), OS_OK);
    terminar(10);
}

/*
 * Case 11, the DosAllocMem calls of thread B: the first one is X; the second
 * one must hand out X again with the old frame retained, and the personality
 * writes the text into the new frame; after the third one the old frame is
 * reclaimed.
 */
static void remapeo_alloc(uint32_t addr)
{
    uint32_t retenidos, recuperados;

    epocas_de(proc_actual, &retenidos, &recuperados);
    switch (++allocs_11) {
    case 1:
        dir_x = addr;
        break;
    case 2:
        if (addr != dir_x)
            falla("DosAllocMem no volvió a entregar X", addr);
        if (retenidos == 0)
            falla("el frame anterior de X no quedó retenido", recuperados);
        cargar(dir_x, marca_11, sizeof marca_11, 0x1000);
        break;
    case 3:
        if (retenidos != 0 || recuperados == 0)
            falla("el frame anterior de X no se recuperó", (uint64_t)retenidos << 32 | recuperados);
        break;
    default:
        falla("DosAllocMem de más", allocs_11);
    }
}

static void caso_11(void)
{
    struct os2exec_error e;
    uint8_t args[0x80], frame[sizeof marca_11];
    uint32_t i;

    dir_x = allocs_11 = 0;
    crear(11, codigo_11, sizeof codigo_11, args_11, sizeof args_11);
    exigir("os2exec_reservar_hilo 2", os2exec_reservar_hilo(&x, actual, 2, &e), OS_OK);
    {
        uint32_t creada = 0;   /* Spec S11: the monitor zeroes the window of the slot before entering */

        exigir("vmctl.window_create 2", gen_vmctl_window_create(proc_actual, 2, &creada), OS_OK);
    }
    exigir("task.create_thread 2", gen_task_create_thread(proc_actual, 2, PRIO_MONITOR), OS_OK);
    exigir("task.start_thread 2", gen_task_start_thread(proc_actual, 2), OS_OK);
    atender(2);
    excepcion(1, KIND_EXCEPCION, 6);
    excepcion(2, KIND_EXCEPCION, 6);
    if (exc[2].eip != DIR_CODIGO_2 + 144)
        falla("hilo B: DosFreeMem o DosAllocMem falló", exc[2].eax);
    if (exc[1].eip != DIR_CODIGO + 71 || exc[1].ebx != 0 || exc[1].eax != 0)
        falla("hilo A: DosQueryHType o DosWrite", (uint64_t)exc[1].ebx << 32 | exc[1].eax);
    if (allocs_11 != 3)
        falla("DosAllocMem del hilo B", allocs_11);
    leer(DIR_ARGS, args, sizeof args, 0x1000);
    if (palabra(args + (VAR_VENTANAS - DIR_ARGS)) != 1)
        falla("ventana forzada", palabra(args + (VAR_VENTANAS - DIR_ARGS)));
    if (palabra(args + (VAR_ESCRITOS - DIR_ARGS)) != LARGO_MARCA)
        falla("bytes de DosWrite", palabra(args + (VAR_ESCRITOS - DIR_ARGS)));
    /* The pending copy of the monitor (pType of the console, 1) landed in the new frame, next to the text. */
    leer(dir_x, frame, sizeof frame, 0x1000);
    if (palabra(frame) != 1)
        falla("la copia del monitor no está en el frame nuevo", palabra(frame));
    for (i = 4; i < sizeof frame; i++) {
        if (frame[i] != marca_11[i])
            falla("texto del frame nuevo", i);
    }
    kal42_puts("S10P remapeo pType=");
    kal42_put_dec(palabra(frame));
    kal42_puts(" attr=");
    kal42_put_hex(palabra(args + (VAR_ATTR - DIR_ARGS)));
    kal42_puts("\n");
    terminar(11);
}

int main(void)
{
    os2exec_init(&x, &os2exec_ops_sel4);
    gen_task_ready();
    caso_1();
    caso_2();
    caso_3();
    caso_4();
    caso_5();
    caso_6();
    caso_7();
    caso_8_y_9();
    caso_10();
    caso_11();
    kal42_puts("S10P OK " OS2SEL4_CONFIG "\n");
    kal42_halt();
}
