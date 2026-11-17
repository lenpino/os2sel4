/*
 * Test personality of the S5 image (Spec S5, "Pruebas"; amendment S8, R4).
 * After task.ready it walks, with s5probe, the creation and termination
 * sequence of the personality over neutral memory (task and vmctl; D-131,
 * D-133) and ends with «S5 OK <config>» or «S5 FALLA <paso> <valor>» on COM2.
 *
 * - OS/2 facade (B only, with VT-x): reserves the s5probe object and the
 *   thread GDT with vmctl and serves os2mem with lib/os2mem/ while s5probe
 *   runs, as s4test and the OS/2 server will do (S8 decision 33).
 * - Native part (A and B): kind 2 space of a native process, reservations in
 *   the native range and release (D-101 for memory).
 * - A has no VT-x: task.create(1, …) and vmctl.space_create(…, 1) give
 *   NOT_SUPPORTED.
 * - Atomic commit and lower bound raised to the start of the range
 *   (decisions 35 and 36).
 * - No leaks: vmctl.stats and task.stats do not change between the first
 *   and the last round.
 */

#include <sel4/sel4.h>

#include "arch.h"
#include "flags.h"
#include "gen_cspace.h"
#include "gen_errors.h"
#include "gen_os2mem_demux.h"
#include "gen_proc_client.h"
#include "gen_task_client.h"
#include "gen_vmctl_client.h"
#include "os2mem.h"
#include "kal42_boot.h"
#include "s5.h"
#include "transport_sel4.h"

/* Reasons of proc.terminate (Spec S9, D-197). */
#define MOTIVO_EXIT 0u
#define MOTIVO_FAULT 1u

#define VUELTAS 10
#define PRIO_PROBE 100
#define IMAGEN "s5probe"

/* vmctl (Spec S8, «Memoria»). */
#define PROT_R 0x1u
#define PROT_W 0x2u
#define EXACT 0x1u
#define COMMIT 0x2u
#define KIND_INVITADO 1u
#define KIND_NATIVO 2u
#define NATIVO 0x0000005000000000ull

/* GDT of thread tid (D-76): the facade reserves it (D-131). */
#define GDT(tid) (0xF0000000ull + (uint64_t)(tid) * 0x2000u)

static void falla(const char *paso, uint64_t valor) __attribute__((noreturn));
static void falla(const char *paso, uint64_t valor)
{
    kal42_puts("S5 FALLA ");
    kal42_puts(paso);
    kal42_puts(" ");
    kal42_put_hex(valor);
    kal42_puts("\n");
    kal42_halt();
}

/* The call must return esperado. */
static void exigir(const char *paso, uint32_t st, uint32_t esperado)
{
    if (st != esperado)
        falla(paso, st);
}

struct contadores {
    uint64_t libres, usados;   /* vmctl.stats */
    uint8_t mem[60];           /* its tables, not compared */
    uint32_t n_mem;
    uint32_t espacios;
    uint64_t ut;               /* task.stats */
    uint32_t tareas;
};

static void contar(struct contadores *c)
{
    os_size_t ut = os_size(0);

    exigir("vmctl.stats", gen_vmctl_stats(&c->libres, &c->usados, &c->espacios, c->mem, sizeof c->mem, &c->n_mem), OS_OK);
    exigir("task.stats", gen_task_stats(&ut, &c->tareas), OS_OK);
    c->ut = os_size_v(ut);
}

static void iguales(const struct contadores *a, const struct contadores *b)
{
    if (a->libres != b->libres || a->usados != b->usados || a->espacios != b->espacios)
        falla("fuga en vmctl.stats", a->libres << 32 | b->libres);
    if (a->ut != b->ut || a->tareas != b->tareas)
        falla("fuga en task.stats", a->ut ^ b->ut);
}

/* procid with the next generation: the same index, another process (D-132). */
static os_procid_t otra_generacion(os_procid_t p)
{
    return os_procid_make(os_procid_index(p), os_procid_gen(p) + 1);
}

/* --- OS/2 facade: os2mem with lib/os2mem/ ------------------------------------------ */

/* OS/2 process of the round and its OS/2 reservation table. */
static os_procid_t actual;
static struct arena arena_actual;

static enum os_status vm_reserve(void *ctx, uint64_t addr, uint64_t size, uint32_t prot)
{
    os_vaddr_t base;

    (void)ctx;
    return gen_vmctl_reserve(actual, os_vaddr(addr), os_size(size), os_size(ARENA_GRANO), prot, EXACT, &base);
}

static enum os_status vm_commit(void *ctx, uint64_t addr, uint64_t size, uint32_t prot)
{
    (void)ctx;
    return gen_vmctl_commit(actual, os_vaddr(addr), os_size(size), prot, 0);
}

static enum os_status vm_release(void *ctx, uint64_t addr)
{
    (void)ctx;
    return gen_vmctl_release(actual, os_vaddr(addr), 0);
}

static const struct os2mem_vm vm = { 0, vm_reserve, vm_commit, vm_release };

/* Only the OS/2 threads of the process of the round. */
static int es_actual(const struct gen_caller *c)
{
    return c->kind == GEN_KIND_OS2 && c->pid == os_procid_index(actual);
}

uint32_t os2mem_alloc(const struct gen_caller *caller, uint32_t size, uint32_t flags, uint32_t *addr)
{
    if (!es_actual(caller))
        return ERROR_INVALID_PARAMETER;
    return os2mem_dos_alloc(&arena_actual, &vm, size, flags, addr);
}

/* Spec H6b, R3: size, the committed bytes; this image has no monitor nor LDT. */
uint32_t os2mem_free(const struct gen_caller *caller, uint32_t addr, uint32_t *size)
{
    uint32_t st;

    *size = 0;
    if (!es_actual(caller))
        return ERROR_INVALID_ADDRESS;
    *size = os2mem_comprometido(&arena_actual, addr);
    st = os2mem_dos_free(&arena_actual, &vm, addr);
    if (st != 0)
        *size = 0;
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

/*
 * Serves os2mem on the endpoint until the fault notice of the root task (bit
 * 0 of the bound notification, D-58), like s4test (S4 decision 8).
 */
static void atender_hasta_fallo(void)
{
    for (;;) {
        seL4_Word badge;
        seL4_MessageInfo_t info = seL4_Recv(GEN_SLOT_ENDPOINT, &badge);
        uint32_t kind = KAL42_BADGE_KIND(badge);
        struct gen_caller caller;
        struct gen_msg req, rep;

        if (kind == 0) {
            if (badge & KAL42_NOTIFY_FAULT)
                return;
            continue;
        }
        caller.kind = kind;
        caller.pid = KAL42_BADGE_PID(badge);
        caller.tid = KAL42_BADGE_TID(badge);
        transport_decode(info, &req);
        if ((req.label >> 8) != 11)
            falla("servicio inesperado", req.label);
        if (gen_os2mem_demux(&caller, &req, &rep) == GEN_DEMUX_REPLY)
            seL4_Reply(transport_encode(&rep));
    }
}

/* One round of the personality cycle with s5probe (B only). */
static void vuelta_os2(void)
{
    os_procid_t proc = os_procid(0), fproc = os_procid(0);
    os_vaddr_t base = os_vaddr(0), fdir = os_vaddr(0);
    os_size_t off = os_size(0);
    uint64_t ip = 0;
    uint32_t ftid = 0, ftipo = 0, i;
    volatile uint32_t *v;

    exigir("proc.create", gen_proc_create(KIND_INVITADO, IMAGEN, sizeof IMAGEN - 1, os_procid(0), &proc), OS_OK);
    exigir("vmctl.space_create", gen_vmctl_space_create(proc, KIND_INVITADO), OS_OK);
    exigir("vmctl.space_create repetido", gen_vmctl_space_create(proc, KIND_INVITADO), OS_ALREADY_EXISTS);
    exigir("vmctl de otra generación", gen_vmctl_load_unmap(otra_generacion(proc)), OS_NOT_FOUND);
    actual = proc;
    arena_init(&arena_actual);

    /* s5probe object and GDT of thread 1, reserved by the facade (D-131). */
    exigir("objeto de la fachada",
           os2mem_objeto(&arena_actual, &vm, S5_OBJ_DIR, S5_OBJ_SIZE, PAG_READ | PAG_WRITE), 0);
    exigir("vmctl.reserve de la GDT",
           gen_vmctl_reserve(proc, os_vaddr(GDT(1)), os_size(0x2000), os_size(0x1000), PROT_R, EXACT | COMMIT, &base),
           OS_OK);
    if (os_vaddr_v(base) != GDT(1))
        falla("base de la GDT", os_vaddr_v(base));

    /* vmctl statuses on the guest. */
    exigir("vmctl.reserve EXACT ocupado",
           gen_vmctl_reserve(proc, os_vaddr(GDT(1)), os_size(0x1000), os_size(0x1000), PROT_R, EXACT, &base),
           OS_ALREADY_EXISTS);
    exigir("vmctl.reserve fuera del rango",
           gen_vmctl_reserve(proc, os_vaddr(0x100000000ull), os_size(0x1000), os_size(0x1000), PROT_R, EXACT, &base),
           OS_INVALID_ADDRESS);
    exigir("vmctl.release de no base", gen_vmctl_release(proc, os_vaddr(S5_OBJ_DIR + 0x1000), 0), OS_INVALID_ADDRESS);
    exigir("vmctl.load_map sin comprometer",
           gen_vmctl_load_map(proc, os_vaddr(S5_OBJ_DIR + S5_OBJ_SIZE), os_size(0x1000), &off), OS_INVALID_ADDRESS);

    /* Initial contents through the load window (D-82). */
    exigir("vmctl.load_map", gen_vmctl_load_map(proc, os_vaddr(S5_OBJ_DIR), os_size(S5_OBJ_SIZE), &off), OS_OK);
    if (os_size_v(off) % 0x1000 != 0 || os_size_v(off) + S5_OBJ_SIZE > (1ull << GEN_LOAD_WINDOW_BITS))
        falla("offset de load_map", os_size_v(off));
    v = (volatile uint32_t *)(KAL42_LOAD_WINDOW + os_size_v(off));
    for (i = 0; i < S5_OBJ_SIZE / 4; i++) {
        if (v[i] != 0)
            falla("objeto en cero", i);
        v[i] = S5_PATRON(i);
    }
    exigir("vmctl.load_unmap", gen_vmctl_load_unmap(proc), OS_OK);

    exigir("proc.create_thread", gen_task_create_thread(proc, 1, PRIO_PROBE), OS_OK);
    exigir("task.start_thread", gen_task_start_thread(proc, 1), OS_OK);
    atender_hasta_fallo();
    exigir("task.fault_info", gen_task_fault_info(&fproc, &ftid, &ftipo, &ip, &fdir), OS_OK);
    if (os_procid_v(fproc) != os_procid_v(proc) || ftid != 1 || ftipo != seL4_Fault_VMFault)
        falla("fallo de s5probe", (uint64_t)ftid << 32 | ftipo);
    if (os_vaddr_v(fdir) != KAL42_GUEST_WINDOW)
        falla("dirección del fallo", os_vaddr_v(fdir));

    /* Termination through proc (Spec S9): quiesce, proclife and destroy. */
    exigir("proc.terminate", gen_proc_terminate(proc, MOTIVO_FAULT, ftipo), OS_OK);
    exigir("vmctl.load_unmap sin espacio", gen_vmctl_load_unmap(proc), OS_NOT_FOUND);
}

/* --- Native part (A and B; D-101) ------------------------------------------------------ */

static void vuelta_nativa(void)
{
    os_procid_t proc = os_procid(0);
    os_vaddr_t base = os_vaddr(0), base2 = os_vaddr(0);
    os_size_t off = os_size(0);
    struct contadores antes, durante;

    exigir("proc.create nativo", gen_proc_create(KIND_NATIVO, IMAGEN, sizeof IMAGEN - 1, os_procid(0), &proc), OS_OK);
    exigir("vmctl.space_create nativo", gen_vmctl_space_create(proc, KIND_NATIVO), OS_OK);
    exigir("vmctl nativo de otra generación", gen_vmctl_load_unmap(otra_generacion(proc)), OS_NOT_FOUND);
    contar(&antes);
    exigir("vmctl.reserve nativo",
           gen_vmctl_reserve(proc, os_vaddr(NATIVO), os_size(0x3000), os_size(0x1000), PROT_R | PROT_W,
                             EXACT | COMMIT, &base),
           OS_OK);
    if (os_vaddr_v(base) != NATIVO)
        falla("base nativa", os_vaddr_v(base));
    contar(&durante);
    if (durante.usados != antes.usados + 3)
        falla("frames del compromiso nativo", durante.usados - antes.usados);
    exigir("vmctl.reserve nativo con cota",
           gen_vmctl_reserve(proc, os_vaddr(NATIVO), os_size(0x1000), os_size(0x10000), PROT_R, 0, &base2), OS_OK);
    if (os_vaddr_v(base2) != NATIVO + 0x10000)
        falla("primer hueco nativo", os_vaddr_v(base2));
    exigir("vmctl.reserve fuera del rango nativo",
           gen_vmctl_reserve(proc, os_vaddr(0x10000), os_size(0x1000), os_size(0x1000), PROT_R, EXACT, &base2),
           OS_INVALID_ADDRESS);
    exigir("vmctl.commit nativo", gen_vmctl_commit(proc, os_vaddr(NATIVO + 0x10000), os_size(0x1000), PROT_R, 0),
           OS_OK);
    exigir("vmctl.load_map nativo", gen_vmctl_load_map(proc, os_vaddr(NATIVO), os_size(0x1000), &off),
           OS_INVALID_ARGUMENT);
    exigir("vmctl.release nativo", gen_vmctl_release(proc, base, 0), OS_OK);
    exigir("vmctl.release nativo repetido", gen_vmctl_release(proc, base, 0), OS_INVALID_ADDRESS);
    /* Termination through proc (Spec S9); proclife.exit of memory frees the second reservation. */
    exigir("proc.terminate nativo", gen_proc_terminate(proc, MOTIVO_EXIT, 0), OS_OK);
}

/*
 * Atomic commit (decision 36): committing the 4 GB of the native range
 * exhausts the slots of the shared rest halfway (Spec S10, R4; D-211:
 * NO_MEMORY; the quota of this image is 100 %), after crossing from one pool
 * Untyped to the next;
 * the call fails and undoes its own work, without touching the page that was
 * already committed.
 * It goes last: the created frames take the free slots and, since objects do
 * not change type (D-83), EPT tables cannot be created afterwards.
 */
static void commit_atomico(void)
{
    os_procid_t proc = os_procid(0);
    os_vaddr_t base = os_vaddr(0);
    struct contadores antes, despues;
    uint32_t st, ut_antes = 0, ut_despues = 0, ut_total = 0;
    uint64_t ut_bytes = 0, ut_usado = 0, ut_bytes2 = 0, ut_usado2 = 0;

    exigir("proc.create (commit atómico)", gen_proc_create(KIND_NATIVO, IMAGEN, sizeof IMAGEN - 1, os_procid(0), &proc), OS_OK);
    exigir("vmctl.space_create (commit atómico)", gen_vmctl_space_create(proc, KIND_NATIVO), OS_OK);
    exigir("vmctl.reserve de 4 GB",
           gen_vmctl_reserve(proc, os_vaddr(0), os_size(0x100000000ull), os_size(0x1000), PROT_R | PROT_W, 0, &base),
           OS_OK);
    if (os_vaddr_v(base) != NATIVO)
        falla("cota elevada al inicio del rango nativo", os_vaddr_v(base));   /* decision 35 */
    exigir("vmctl.commit de una página",
           gen_vmctl_commit(proc, os_vaddr(NATIVO + 0x200000), os_size(0x1000), PROT_R, 0), OS_OK);
    contar(&antes);
    exigir("vmctl.pool_stats antes", gen_vmctl_pool_stats(&ut_antes, &ut_total, &ut_bytes, &ut_usado), OS_OK);
    /* Since Spec S10 (R4; D-211) the quota of the space, the rest and the slots give NO_MEMORY. */
    st = gen_vmctl_commit(proc, base, os_size(0x100000000ull), PROT_R | PROT_W, 0);
    if (st != OS_NO_MEMORY)
        falla("vmctl.commit de 4 GB", st);
    kal42_puts("S5 commit de 4 GB: NO_MEMORY, deshecho\n");
    /*
     * The commit crossed from one pool Untyped to the next (Spec S10, R4):
     * the quota of 100 % of servers.toml lets it run until the slots of the
     * shared rest.
     */
    exigir("vmctl.pool_stats después", gen_vmctl_pool_stats(&ut_despues, &ut_total, &ut_bytes2, &ut_usado2), OS_OK);
    kal42_puts("S5 pool untyped=");
    kal42_put_dec(ut_antes);
    kal42_puts("/");
    kal42_put_dec(ut_total);
    kal42_puts(" bytes=");
    kal42_put_dec(ut_bytes);
    kal42_puts(" usados=");
    kal42_put_dec(ut_usado);
    kal42_puts(" -> untyped=");
    kal42_put_dec(ut_despues);
    kal42_puts(" bytes=");
    kal42_put_dec(ut_bytes2);
    kal42_puts(" usados=");
    kal42_put_dec(ut_usado2);
    kal42_puts("\n");
    if (ut_despues <= ut_antes)
        falla("el commit de 4 GB no cruzó a otro Untyped del pool", ut_despues);
    contar(&despues);
    if (despues.usados != antes.usados)
        falla("commit no atómico", despues.usados - antes.usados);
    /* The previous page is still committed: a commit including it creates no frames. */
    exigir("vmctl.commit de la página previa",
           gen_vmctl_commit(proc, os_vaddr(NATIVO + 0x200000), os_size(0x1000), PROT_R, 0), OS_OK);
    contar(&despues);
    if (despues.usados != antes.usados)
        falla("página previa", despues.usados - antes.usados);
    exigir("proc.terminate (commit atómico)", gen_proc_terminate(proc, MOTIVO_EXIT, 0), OS_OK);
}

int main(void)
{
    struct contadores inicio, primera, ultima;
    os_procid_t proc = os_procid(0);
    uint32_t i;

    gen_task_ready();
    contar(&inicio);
    if (inicio.usados != 0 || inicio.espacios != 0 || inicio.libres == 0)
        falla("vmctl.stats al arrancar", inicio.usados << 32 | inicio.espacios);
    /* Without guests (configuration A), the guest space of memory (Spec SP, R6). */
    if (!arch_guest_supported()) {
        exigir("proc.create en A", gen_proc_create(KIND_INVITADO, IMAGEN, sizeof IMAGEN - 1, os_procid(0), &proc), OS_NOT_SUPPORTED);
        exigir("vmctl.space_create en A", gen_vmctl_space_create(os_procid_make(1, 0), KIND_INVITADO),
               OS_NOT_SUPPORTED);
    }
    for (i = 0; i < VUELTAS; i++) {
        if (arch_guest_supported())
            vuelta_os2();
        vuelta_nativa();
        if (i == 0)
            contar(&primera);
    }
    contar(&ultima);
    iguales(&primera, &ultima);
    if (ultima.usados != 0 || ultima.espacios != 0)
        falla("vmctl.stats al terminar", ultima.usados << 32 | ultima.espacios);
    /* At the end: exhausts the memory slots with frames (see commit_atomico). */
    commit_atomico();
    kal42_puts("S5 OK " OS2SEL4_CONFIG "\n");
    kal42_halt();
}
