/*
 * Test personality of the S10P image (Spec S10, R2; D-204, D-205; B only).
 * Like s4test, for every case it creates an OS/2 task with the monitor and
 * lib/os2exec, maps code (0x10000, R|X), the TIB block (0x20000, R|W) and
 * the stack (0x30000, R|W), and loads the code through the load window. Every
 * thread also gets the per-thread block of D-205 at 0xF400_0000 + tid ×
 * 0x4000: directory and table read-write in the EPT (provisional, D-205,
 * modification of R2), thread-local frame read-write; os2proc.thread_start hands the monitor pgdir and tlm
 * (0x1BC0_0000), so every thread runs with guest paging. The monitor writes
 * the directory and the table, enters with CR0.PG = 1, CR4.PSE = 1 and CR3 =
 * pgdir and logs the registers it reads back (test-s10p.sh checks them).
 *   1 paginacion  a VMCALL that is not in the map and DosWrite of a buffer
 *                 with paging; a load of DS (implicit access of the CPU to
 *                 the supervisor GDT, D-205) and a read of the TIB block
 *   2 pf          a read above the identity limit (D-16): #PF, exit 0 with
 *                 vector 14 and the linear address
 *   3 hilos       two threads on the same core with the same linear address
 *                 of the thread-local page: thread 1 writes it and sleeps
 *                 (DosSleep), thread 2 reads it (zero), writes its own value
 *                 and reads it back; thread 1 then reads its own value.
 *                 Then, invariant of D-205 (4): the directory and the table
 *                 of each thread, read through the load window, are
 *                 compared word by word with what the monitor wrote
 *                 (paginacion_llenar): «S10P bloque tid=<t> sin cambios», or
 *                 one «S10P bloque tid=<t> <directorio|tabla> entrada=<i>
 *                 escrito=<x> leido=<x>» line per differing entry
 * The guest never passes API pointers into the thread-local page (the
 * translation in gen_guest_* comes with R3). Prints «S10P caso <n> OK» per
 * case and «S10P OK B», or «S10P FALLA <caso> <motivo> <valor>».
 */

#include <sel4/sel4.h>

#include "flags.h"
#include "gen_cspace.h"
#include "gen_errors.h"
#include "gen_objects_client.h"
#include "gen_os2mem_demux.h"
#include "gen_os2proc_demux.h"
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

/* Per-thread block (D-205) and thread-local page (D-206). */
#define BLOQUE(tid) (0xF4000000u + (tid) * 0x4000u)
#define TLM 0x1BC00000u
#define GDT(tid) (0xF0000000u + (tid) * 0x2000u)
#define LIMITE 0x40000000u   /* identity limit of the monitor (D-16) */
#define PROT_R 0x1u
#define PROT_W 0x2u
#define EXACT 0x1u
#define COMMIT 0x2u

#define HILOS 3   /* tids 1 and 2 */

/* Exceptions received, per tid. */
static struct excepcion {
    int vista;
    uint32_t kind, vector, error, eip, addr, eax, ebx, esp;
} exc[HILOS];

static struct os2exec x;
static struct os2exec_proc *actual;
static os_procid_t proc_actual;
static unsigned caso_actual;
static const struct os2exec_config config = { IMAGEN, sizeof IMAGEN - 1, PRIO_MONITOR, 0 };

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

static int es_actual(const struct gen_caller *c)
{
    return c->kind == GEN_KIND_OS2 && c->pid == os_procid_index(proc_actual) && c->tid >= 1 && c->tid < HILOS;
}

/* --- os2proc service ------------------------------------------------------------------------ */

uint32_t os2proc_thread_start(const struct gen_caller *caller, uint32_t *eip, uint32_t *esp, uint32_t *tib,
                              uint32_t *pgdir, uint32_t *tlm)
{
    if (!es_actual(caller))
        falla("os2proc.thread_start de otro llamador", caller->pid);
    *eip = caller->tid == 1 ? DIR_CODIGO : DIR_CODIGO_2;
    *esp = caller->tid == 1 ? ESP_INICIAL : ESP_HILO_2;
    *tib = DIR_TIB;
    *pgdir = BLOQUE(caller->tid);
    *tlm = TLM;
    return 0;
}

uint32_t os2proc_exception(const struct gen_caller *caller, uint32_t kind, uint32_t vector, uint32_t error,
                           uint32_t eip, uint32_t addr, uint32_t eax, uint32_t ebx, uint32_t esp)
{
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

uint32_t os2mem_alloc(const struct gen_caller *caller, uint32_t size, uint32_t flags, uint32_t *addr)
{
    if (!es_actual(caller))
        return ERROR_INVALID_PARAMETER;
    return os2mem_dos_alloc(&actual->arena, &actual->vm, size, flags, addr);
}

uint32_t os2mem_free(const struct gen_caller *caller, uint32_t addr)
{
    if (!es_actual(caller))
        return ERROR_INVALID_ADDRESS;
    return os2mem_dos_free(&actual->arena, &actual->vm, addr);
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

/* --- Guest code ------------------------------------------------------------------------------- */

#define LE(v) (uint8_t)(v), (uint8_t)((v) >> 8), (uint8_t)((v) >> 16), (uint8_t)((v) >> 24)
/* mov eax, (1 << 16) | api · mov edx, DIR_ARGS + off · vmcall */
#define LLAMADA(api, off) 0xB8, LE(0x00010000u | (api)), 0xBA, LE(DIR_ARGS + (off)), 0x0F, 0x01, 0xC1
#define UD2 0x0F, 0x0B
#define DOS_SLEEP 229u
#define DOS_WRITE 282u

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
 * [TLM] · ud2. Thread 2 (at +0x800): mov eax, [TLM] · mov dword [TLM],
 * 0x22222222 · mov ebx, [TLM] · ud2.
 */
static const uint8_t codigo_3[] = {
    0xC7, 0x05, LE(TLM), LE(0x11111111u),
    LLAMADA(DOS_SLEEP, 0),
    0x8B, 0x1D, LE(TLM),
    UD2,
    [0x800] = 0xA1, LE(TLM),
    0xC7, 0x05, LE(TLM), LE(0x22222222u),
    0x8B, 0x1D, LE(TLM),
    UD2,
};
static const uint8_t args_3[] = { LE(100) };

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

/*
 * Per-thread block of D-205: directory, table and thread-local frame
 * read-write in the EPT. Directory and table read-write is provisional
 * (D-205, modification of R2): read-only, the first guest instruction gives an
 * EPT violation on the directory in B (out/s10-r2/solo-lectura.log); pending
 * configuration C.
 */
static void bloque(uint32_t tid)
{
    os_vaddr_t b = os_vaddr(0);

    exigir("bloque: directorio y tabla", gen_vmctl_reserve(proc_actual, os_vaddr(BLOQUE(tid)), os_size(0x2000),
                                                            os_size(0x1000), PROT_R | PROT_W, EXACT | COMMIT, &b),
           OS_OK);
    exigir("bloque: memoria local", gen_vmctl_reserve(proc_actual, os_vaddr(BLOQUE(tid) + 0x2000), os_size(0x1000),
                                                       os_size(0x1000), PROT_R | PROT_W, EXACT | COMMIT, &b),
           OS_OK);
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
    cargar(DIR_CODIGO, codigo, largo, 0x1000);
    cargar(DIR_TIB, tib, sizeof tib, 0x1000);
    if (datos != 0)
        cargar(DIR_ARGS, datos, n_datos, 0x1000);
    bloque(1);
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
    excepcion(1, 1, 6);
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
    excepcion(1, 1, 14);
    if (exc[1].addr != 0x40000000u || exc[1].eip != DIR_CODIGO)
        falla("dirección o eip del #PF", (uint64_t)exc[1].addr << 32 | exc[1].eip);
    terminar(2);
}

static void caso_3(void)
{
    os_vaddr_t b = os_vaddr(0);

    crear(3, codigo_3, sizeof codigo_3, args_3, sizeof args_3);
    /* Thread 2 of the same priority, on the same core, while thread 1 sleeps. */
    bloque(2);
    exigir("GDT del hilo 2", gen_vmctl_reserve(proc_actual, os_vaddr(GDT(2)), os_size(0x2000), os_size(0x1000), PROT_R,
                                               EXACT | COMMIT, &b),
           OS_OK);
    exigir("task.create_thread 2", gen_task_create_thread(proc_actual, 2, PRIO_MONITOR), OS_OK);
    exigir("task.start_thread 2", gen_task_start_thread(proc_actual, 2), OS_OK);
    atender(2);
    excepcion(1, 1, 6);
    excepcion(2, 1, 6);
    if (exc[2].eax != 0)
        falla("memoria local inicial del hilo 2", exc[2].eax);
    if (exc[2].ebx != 0x22222222u)
        falla("memoria local del hilo 2", exc[2].ebx);
    if (exc[1].ebx != 0x11111111u)
        falla("memoria local del hilo 1", exc[1].ebx);
    comprobar_bloque(1);
    comprobar_bloque(2);
    terminar(3);
}

int main(void)
{
    os2exec_init(&x, &os2exec_ops_sel4);
    gen_task_ready();
    caso_1();
    caso_2();
    caso_3();
    kal42_puts("S10P OK " OS2SEL4_CONFIG "\n");
    kal42_halt();
}
