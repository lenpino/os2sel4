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
#define KIND_EXCEPCION 1u
#define KIND_INTERNO 5u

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
static uint64_t t_inicio, t_fin;   /* case 7: thread_start and exception of thread 1 */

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
                              uint32_t *pgdir, uint32_t *tlm)
{
    if (!es_actual(caller))
        falla("os2proc.thread_start de otro llamador", caller->pid);
    *eip = caller->tid == 1 ? DIR_CODIGO : DIR_CODIGO_2;
    *esp = caller->tid == 1 ? ESP_INICIAL : ESP_HILO_2;
    *tib = DIR_TIB;
    /* Case 6: no per-thread block; since R3 the monitor rejects it. */
    *pgdir = caso_actual == 6 ? 0 : BLOQUE(caller->tid);
    *tlm = TLM;
    t_inicio = ahora();
    return 0;
}

uint32_t os2proc_exception(const struct gen_caller *caller, uint32_t kind, uint32_t vector, uint32_t error,
                           uint32_t eip, uint32_t addr, uint32_t eax, uint32_t ebx, uint32_t esp)
{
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
    kal42_puts("S10P OK " OS2SEL4_CONFIG "\n");
    kal42_halt();
}
