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
 */

#include <sel4/sel4.h>

#include "flags.h"
#include "gen_console_client.h"
#include "gen_cspace.h"
#include "gen_errors.h"
#include "gen_objects_client.h"
#include "gen_os2mem_demux.h"
#include "gen_os2proc_demux.h"
#include "gen_task_client.h"
#include "gen_vmctl_client.h"
#include "os2mem.h"
#include "os2sel4_boot.h"
#include "transport_sel4.h"

#define PRIO_MONITOR 100
#define IMAGEN "monitor"

#define DIR_CODIGO 0x10000u
#define DIR_TIB 0x20000u
#define DIR_PILA 0x30000u
#define TAM_PILA 0x10000u
#define ESP_INICIAL 0x40000u
#define TIB_VERSION 20u           /* D-40, at +0x10 of the block */

/* vmctl and objects (Spec S8). */
#define KIND_INVITADO 1u
#define PROT_R 0x1u
#define EXACT 0x1u
#define COMMIT 0x2u
#define GDT_HILO_1 0xF0002000ull   /* GDT of thread 1 (D-76), reserved by the facade (D-131) */
#define DER_WRITE 0x2u
#define DER_QUERY 0x8u
#define OBJ_CONSOLA 1u

/* Last exception received (process.exception). */
static struct excepcion {
    int vista;
    struct gen_caller caller;
    uint32_t kind, vector, error, eip, addr, eax, ebx, esp;
} exc;

static os_procid_t proc_actual;
static unsigned caso_actual;
static struct arena arena_actual;   /* OS/2 reservations of the current process */
static int flush_all_visto;         /* os2proc.flush_all received (case 15) */
static int centinela_visto;         /* case 17: os2proc.thread_start of thread 2 */
static int esperando_centinela;     /* case 17: thread 1 must not report again */

#define CASO_INTERNO 17u

static void falla(const char *motivo, uint64_t valor) __attribute__((noreturn));
static void falla(const char *motivo, uint64_t valor)
{
    os2sel4_puts("S4 FALLA ");
    os2sel4_put_dec(caso_actual);
    os2sel4_puts(" ");
    os2sel4_puts(motivo);
    os2sel4_puts(" ");
    os2sel4_put_hex(valor);
    os2sel4_puts("\n");
    os2sel4_halt();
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
uint32_t os2proc_thread_start(const struct gen_caller *caller, uint32_t *eip, uint32_t *esp, uint32_t *tib)
{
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
                           uint32_t eip, uint32_t addr, uint32_t eax, uint32_t ebx, uint32_t esp)
{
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

/* --- os2mem service with lib/os2mem/ (D-131) --------------------------------------- */

static enum os_status vm_reserve(void *ctx, uint64_t addr, uint64_t size, uint32_t prot)
{
    os_vaddr_t base;

    (void)ctx;
    return gen_vmctl_reserve(proc_actual, os_vaddr(addr), os_size(size), os_size(ARENA_GRANO), prot, EXACT, &base);
}

static enum os_status vm_commit(void *ctx, uint64_t addr, uint64_t size, uint32_t prot)
{
    (void)ctx;
    return gen_vmctl_commit(proc_actual, os_vaddr(addr), os_size(size), prot);
}

static enum os_status vm_release(void *ctx, uint64_t addr)
{
    (void)ctx;
    return gen_vmctl_release(proc_actual, os_vaddr(addr));
}

static const struct os2mem_vm vm = { 0, vm_reserve, vm_commit, vm_release };

uint32_t os2mem_alloc(const struct gen_caller *caller, uint32_t size, uint32_t flags, uint32_t *addr)
{
    if (!es_actual(caller))
        return ERROR_INVALID_PARAMETER;
    /* Case 17: an APIRET that os2mem.alloc does not declare (8 and 87 only). */
    if (caso_actual == CASO_INTERNO)
        return ERROR_INVALID_HANDLE;
    return os2mem_dos_alloc(&arena_actual, &vm, size, flags, addr);
}

uint32_t os2mem_free(const struct gen_caller *caller, uint32_t addr)
{
    if (!es_actual(caller))
        return ERROR_INVALID_ADDRESS;
    return os2mem_dos_free(&arena_actual, &vm, addr);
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
        uint32_t kind = OS2SEL4_BADGE_KIND(badge);
        struct gen_caller caller;
        struct gen_msg req, rep;

        if (kind == 0) {
            os_procid_t fproc = os_procid(0);
            os_vaddr_t dir = os_vaddr(0);
            uint64_t ip = 0;
            uint32_t ftid = 0, ftipo = 0;

            gen_task_fault_info(&fproc, &ftid, &ftipo, &ip, &dir);
            os2sel4_puts("S4 fallo del monitor tipo=");
            os2sel4_put_dec(ftipo);
            os2sel4_puts(" ip=");
            os2sel4_put_hex(ip);
            os2sel4_puts(" dir=");
            os2sel4_put_hex(os_vaddr_v(dir));
            os2sel4_puts("\n");
            falla("fallo del monitor en el host", os_procid_v(fproc));
        }
        caller.kind = kind;
        caller.pid = OS2SEL4_BADGE_PID(badge);
        caller.tid = OS2SEL4_BADGE_TID(badge);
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
    if (arena_buscar(&arena_actual, exc.ebx) >= 0)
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
    v = (volatile uint8_t *)(OS2SEL4_LOAD_WINDOW + os_size_v(off));
    for (i = 0; i < n; i++)
        v[i] = datos[i];
    exigir("vmctl.load_unmap", gen_vmctl_load_unmap(proc_actual), OS_OK);
}

static void correr(unsigned n)
{
    const struct caso *c = &casos[n - 1];
    static const uint8_t tib[0x14] = { [0x10] = TIB_VERSION };

    os_vaddr_t base = os_vaddr(0);
    os_handle_t h;
    uint32_t i;

    caso_actual = n;
    flush_all_visto = 0;
    /* OS/2 creation sequence (Spec S8, «Secuencias de la personalidad»). */
    exigir("task.create", gen_task_create(KIND_INVITADO, IMAGEN, sizeof IMAGEN - 1, &proc_actual), OS_OK);
    exigir("vmctl.space_create", gen_vmctl_space_create(proc_actual, KIND_INVITADO), OS_OK);
    arena_init(&arena_actual);
    exigir("objeto código", os2mem_objeto(&arena_actual, &vm, DIR_CODIGO, 0x1000, PAG_READ | PAG_EXECUTE), 0);
    exigir("objeto TIB", os2mem_objeto(&arena_actual, &vm, DIR_TIB, 0x1000, PAG_READ | PAG_WRITE), 0);
    exigir("objeto pila", os2mem_objeto(&arena_actual, &vm, DIR_PILA, TAM_PILA, PAG_READ | PAG_WRITE), 0);
    exigir("vmctl.reserve GDT",
           gen_vmctl_reserve(proc_actual, os_vaddr(GDT_HILO_1), os_size(0x2000), os_size(0x1000), PROT_R,
                             EXACT | COMMIT, &base),
           OS_OK);
    cargar(DIR_CODIGO, c->codigo, c->largo, 0x1000);
    cargar(DIR_TIB, tib, sizeof tib, 0x1000);
    if (c->datos != 0)
        cargar(DIR_ARGS, c->datos, c->n_datos, 0x1000);
    for (i = 0; i < 3; i++)
        exigir("objects.install", gen_objects_install(proc_actual, i, GEN_SERVER_CONSOLE, os_objid(OBJ_CONSOLA),
                                                      DER_WRITE | DER_QUERY, &h),
               OS_OK);
    exigir("task.create_thread", gen_task_create_thread(proc_actual, 1, PRIO_MONITOR), OS_OK);
    exigir("task.start_thread", gen_task_start_thread(proc_actual, 1), OS_OK);
    esperar_excepcion();
    if (exc.caller.pid != os_procid_index(proc_actual) || exc.caller.tid != 1)
        falla("llamador de exception", exc.caller.pid);
    c->verificar();
    /* Termination (D-133). */
    exigir("task.quiesce", gen_task_quiesce(proc_actual), OS_OK);
    exigir("objects.proc_exit", gen_objects_proc_exit(proc_actual), OS_OK);
    exigir("vmctl.space_destroy", gen_vmctl_space_destroy(proc_actual), OS_OK);
    exigir("task.destroy", gen_task_destroy(proc_actual), OS_OK);
    os2sel4_puts("S4 caso ");
    os2sel4_put_dec(n);
    os2sel4_puts(" OK\n");
}

struct contadores {
    uint64_t libres, usados;     /* vmctl.stats */
    uint32_t espacios;
    uint64_t ut;                 /* task.stats */
    uint32_t tareas;
    uint32_t handles, tablas;    /* objects.stats */
    uint32_t refs;               /* console.stats */
};

static void contar(struct contadores *c)
{
    os_size_t ut = os_size(0);

    exigir("vmctl.stats", gen_vmctl_stats(&c->libres, &c->usados, &c->espacios), OS_OK);
    exigir("task.stats", gen_task_stats(&ut, &c->tareas), OS_OK);
    exigir("objects.stats", gen_objects_stats(&c->handles, &c->tablas), OS_OK);
    exigir("console.stats", gen_console_stats(&c->refs), OS_OK);
    c->ut = os_size_v(ut);
}

int main(void)
{
    struct contadores primera = { 0 }, ultima;
    unsigned v, n;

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
    os2sel4_puts("S4 OK " OS2SEL4_CONFIG "\n");
    os2sel4_halt();
}
