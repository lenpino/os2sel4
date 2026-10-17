/*
 * Personalidad de prueba de la imagen S5 (Spec S5, "Pruebas"; enmienda S8,
 * R4). Tras task.ready recorre, con s5probe, la secuencia de creación y
 * terminación de la personalidad sobre memoria neutra (task y vmctl; D-131,
 * D-133) y termina con «S5 OK <config>» o «S5 FALLA <paso> <valor>» en COM2.
 *
 * - Fachada OS/2 (solo B, con VT-x): reserva el objeto de s5probe y la GDT
 *   del hilo con vmctl y atiende os2mem con lib/os2mem/ mientras s5probe
 *   corre, como harán s4test y el servidor OS/2 (decisión 33 de S8).
 * - Parte nativa (A y B): espacio de kind 2 de un proceso nativo, reservas en
 *   el rango nativo y liberación (D-101 para memoria).
 * - En A no hay VT-x: task.create(1, …) y vmctl.space_create(…, 1) dan
 *   NOT_SUPPORTED.
 * - commit atómico y cota elevada al inicio del rango (decisiones 35 y 36).
 * - Sin fugas: vmctl.stats y task.stats no cambian entre la primera vuelta y
 *   la última.
 */

#include <sel4/sel4.h>

#include "flags.h"
#include "gen_cspace.h"
#include "gen_errors.h"
#include "gen_os2mem_demux.h"
#include "gen_task_client.h"
#include "gen_vmctl_client.h"
#include "os2mem.h"
#include "os2sel4_boot.h"
#include "s5.h"
#include "transport_sel4.h"

#ifdef CONFIG_VTX
#define CON_VTX 1
#else
#define CON_VTX 0   /* configuración A */
#endif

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

/* GDT del hilo tid (D-76): la reserva la fachada (D-131). */
#define GDT(tid) (0xF0000000ull + (uint64_t)(tid) * 0x2000u)

static void falla(const char *paso, uint64_t valor) __attribute__((noreturn));
static void falla(const char *paso, uint64_t valor)
{
    os2sel4_puts("S5 FALLA ");
    os2sel4_puts(paso);
    os2sel4_puts(" ");
    os2sel4_put_hex(valor);
    os2sel4_puts("\n");
    os2sel4_halt();
}

/* La llamada debe devolver esperado. */
static void exigir(const char *paso, uint32_t st, uint32_t esperado)
{
    if (st != esperado)
        falla(paso, st);
}

struct contadores {
    uint64_t libres, usados;   /* vmctl.stats */
    uint32_t espacios;
    uint64_t ut;               /* task.stats */
    uint32_t tareas;
};

static void contar(struct contadores *c)
{
    os_size_t ut = os_size(0);

    exigir("vmctl.stats", gen_vmctl_stats(&c->libres, &c->usados, &c->espacios), OS_OK);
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

/* procid con la generación siguiente: el mismo índice, otro proceso (D-132). */
static os_procid_t otra_generacion(os_procid_t p)
{
    return os_procid_make(os_procid_index(p), os_procid_gen(p) + 1);
}

/* --- Fachada OS/2: os2mem con lib/os2mem/ ----------------------------------------- */

/* Proceso OS/2 de la vuelta y su tabla de reservas OS/2. */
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
    return gen_vmctl_commit(actual, os_vaddr(addr), os_size(size), prot);
}

static enum os_status vm_release(void *ctx, uint64_t addr)
{
    (void)ctx;
    return gen_vmctl_release(actual, os_vaddr(addr));
}

static const struct os2mem_vm vm = { 0, vm_reserve, vm_commit, vm_release };

/* Solo los hilos OS/2 del proceso de la vuelta. */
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

uint32_t os2mem_free(const struct gen_caller *caller, uint32_t addr)
{
    if (!es_actual(caller))
        return ERROR_INVALID_ADDRESS;
    return os2mem_dos_free(&arena_actual, &vm, addr);
}

/*
 * Atiende os2mem en el endpoint hasta el aviso de fallo de la root task (bit
 * 0 de la notificación ligada, D-58), como s4test (decisión 8 de S4).
 */
static void atender_hasta_fallo(void)
{
    for (;;) {
        seL4_Word badge;
        seL4_MessageInfo_t info = seL4_Recv(GEN_SLOT_ENDPOINT, &badge);
        uint32_t kind = OS2SEL4_BADGE_KIND(badge);
        struct gen_caller caller;
        struct gen_msg req, rep;

        if (kind == 0) {
            if (badge & OS2SEL4_NOTIFY_FAULT)
                return;
            continue;
        }
        caller.kind = kind;
        caller.pid = OS2SEL4_BADGE_PID(badge);
        caller.tid = OS2SEL4_BADGE_TID(badge);
        transport_decode(info, &req);
        if ((req.label >> 8) != 11)
            falla("servicio inesperado", req.label);
        if (gen_os2mem_demux(&caller, &req, &rep) == GEN_DEMUX_REPLY)
            seL4_Reply(transport_encode(&rep));
    }
}

/* Una vuelta del ciclo de la personalidad con s5probe (solo B). */
static void vuelta_os2(void)
{
    os_procid_t proc = os_procid(0), fproc = os_procid(0);
    os_vaddr_t base = os_vaddr(0), fdir = os_vaddr(0);
    os_size_t off = os_size(0);
    uint64_t ip = 0;
    uint32_t ftid = 0, ftipo = 0, i;
    volatile uint32_t *v;

    exigir("task.create", gen_task_create(KIND_INVITADO, IMAGEN, sizeof IMAGEN - 1, &proc), OS_OK);
    exigir("vmctl.space_create", gen_vmctl_space_create(proc, KIND_INVITADO), OS_OK);
    exigir("vmctl.space_create repetido", gen_vmctl_space_create(proc, KIND_INVITADO), OS_ALREADY_EXISTS);
    exigir("vmctl de otra generación", gen_vmctl_load_unmap(otra_generacion(proc)), OS_NOT_FOUND);
    actual = proc;
    arena_init(&arena_actual);

    /* Objeto de s5probe y GDT del hilo 1, reservados por la fachada (D-131). */
    exigir("objeto de la fachada",
           os2mem_objeto(&arena_actual, &vm, S5_OBJ_DIR, S5_OBJ_SIZE, PAG_READ | PAG_WRITE), 0);
    exigir("vmctl.reserve de la GDT",
           gen_vmctl_reserve(proc, os_vaddr(GDT(1)), os_size(0x2000), os_size(0x1000), PROT_R, EXACT | COMMIT, &base),
           OS_OK);
    if (os_vaddr_v(base) != GDT(1))
        falla("base de la GDT", os_vaddr_v(base));

    /* Estados de vmctl sobre el invitado. */
    exigir("vmctl.reserve EXACT ocupado",
           gen_vmctl_reserve(proc, os_vaddr(GDT(1)), os_size(0x1000), os_size(0x1000), PROT_R, EXACT, &base),
           OS_ALREADY_EXISTS);
    exigir("vmctl.reserve fuera del rango",
           gen_vmctl_reserve(proc, os_vaddr(0x100000000ull), os_size(0x1000), os_size(0x1000), PROT_R, EXACT, &base),
           OS_INVALID_ADDRESS);
    exigir("vmctl.release de no base", gen_vmctl_release(proc, os_vaddr(S5_OBJ_DIR + 0x1000)), OS_INVALID_ADDRESS);
    exigir("vmctl.load_map sin comprometer",
           gen_vmctl_load_map(proc, os_vaddr(S5_OBJ_DIR + S5_OBJ_SIZE), os_size(0x1000), &off), OS_INVALID_ADDRESS);

    /* Contenido inicial por la ventana de carga (D-82). */
    exigir("vmctl.load_map", gen_vmctl_load_map(proc, os_vaddr(S5_OBJ_DIR), os_size(S5_OBJ_SIZE), &off), OS_OK);
    if (os_size_v(off) % 0x1000 != 0 || os_size_v(off) + S5_OBJ_SIZE > (1ull << GEN_LOAD_WINDOW_BITS))
        falla("offset de load_map", os_size_v(off));
    v = (volatile uint32_t *)(OS2SEL4_LOAD_WINDOW + os_size_v(off));
    for (i = 0; i < S5_OBJ_SIZE / 4; i++) {
        if (v[i] != 0)
            falla("objeto en cero", i);
        v[i] = S5_PATRON(i);
    }
    exigir("vmctl.load_unmap", gen_vmctl_load_unmap(proc), OS_OK);

    exigir("task.create_thread", gen_task_create_thread(proc, 1, PRIO_PROBE), OS_OK);
    exigir("task.start_thread", gen_task_start_thread(proc, 1), OS_OK);
    atender_hasta_fallo();
    exigir("task.fault_info", gen_task_fault_info(&fproc, &ftid, &ftipo, &ip, &fdir), OS_OK);
    if (os_procid_v(fproc) != os_procid_v(proc) || ftid != 1 || ftipo != seL4_Fault_VMFault)
        falla("fallo de s5probe", (uint64_t)ftid << 32 | ftipo);
    if (os_vaddr_v(fdir) != OS2SEL4_GUEST_WINDOW)
        falla("dirección del fallo", os_vaddr_v(fdir));

    /* Terminación (D-133, sin objects hasta R6). */
    exigir("task.quiesce", gen_task_quiesce(proc), OS_OK);
    exigir("vmctl.space_destroy", gen_vmctl_space_destroy(proc), OS_OK);
    exigir("task.destroy", gen_task_destroy(proc), OS_OK);
    exigir("vmctl.load_unmap sin espacio", gen_vmctl_load_unmap(proc), OS_NOT_FOUND);
}

/* --- Parte nativa (A y B; D-101) ------------------------------------------------------- */

static void vuelta_nativa(void)
{
    os_procid_t proc = os_procid(0);
    os_vaddr_t base = os_vaddr(0), base2 = os_vaddr(0);
    os_size_t off = os_size(0);
    struct contadores antes, durante;

    exigir("task.create nativo", gen_task_create(KIND_NATIVO, IMAGEN, sizeof IMAGEN - 1, &proc), OS_OK);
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
    exigir("vmctl.commit nativo", gen_vmctl_commit(proc, os_vaddr(NATIVO + 0x10000), os_size(0x1000), PROT_R), OS_OK);
    exigir("vmctl.load_map nativo", gen_vmctl_load_map(proc, os_vaddr(NATIVO), os_size(0x1000), &off),
           OS_INVALID_ARGUMENT);
    exigir("vmctl.release nativo", gen_vmctl_release(proc, base), OS_OK);
    exigir("vmctl.release nativo repetido", gen_vmctl_release(proc, base), OS_INVALID_ADDRESS);
    /* Terminación (D-133); la segunda reserva la libera space_destroy. */
    exigir("task.quiesce nativo", gen_task_quiesce(proc), OS_OK);
    exigir("vmctl.space_destroy nativo", gen_vmctl_space_destroy(proc), OS_OK);
    exigir("task.destroy nativo", gen_task_destroy(proc), OS_OK);
}

/*
 * commit atómico (decisión 36): comprometer los 4 GB del rango nativo agota
 * las regiones, las ranuras o el pool a mitad de camino; la llamada falla y
 * deshace lo suyo, sin tocar la página que ya estaba comprometida. Va al
 * final: los frames creados ocupan las ranuras libres y, como los objetos no
 * cambian de tipo (D-83), después no se pueden crear tablas de la EPT.
 */
static void commit_atomico(void)
{
    os_procid_t proc = os_procid(0);
    os_vaddr_t base = os_vaddr(0);
    struct contadores antes, despues;
    uint32_t st;

    exigir("task.create (commit atómico)", gen_task_create(KIND_NATIVO, IMAGEN, sizeof IMAGEN - 1, &proc), OS_OK);
    exigir("vmctl.space_create (commit atómico)", gen_vmctl_space_create(proc, KIND_NATIVO), OS_OK);
    exigir("vmctl.reserve de 4 GB",
           gen_vmctl_reserve(proc, os_vaddr(0), os_size(0x100000000ull), os_size(0x1000), PROT_R | PROT_W, 0, &base),
           OS_OK);
    if (os_vaddr_v(base) != NATIVO)
        falla("cota elevada al inicio del rango nativo", os_vaddr_v(base));   /* decisión 35 */
    exigir("vmctl.commit de una página", gen_vmctl_commit(proc, os_vaddr(NATIVO + 0x200000), os_size(0x1000), PROT_R),
           OS_OK);
    contar(&antes);
    st = gen_vmctl_commit(proc, base, os_size(0x100000000ull), PROT_R | PROT_W);
    if (st != OS_QUOTA_EXCEEDED && st != OS_NO_MEMORY)
        falla("vmctl.commit de 4 GB", st);
    os2sel4_puts(st == OS_QUOTA_EXCEEDED ? "S5 commit de 4 GB: QUOTA_EXCEEDED, deshecho\n"
                                         : "S5 commit de 4 GB: NO_MEMORY, deshecho\n");
    contar(&despues);
    if (despues.usados != antes.usados)
        falla("commit no atómico", despues.usados - antes.usados);
    /* La página previa sigue comprometida: un commit que la incluye no crea frames. */
    exigir("vmctl.commit de la página previa",
           gen_vmctl_commit(proc, os_vaddr(NATIVO + 0x200000), os_size(0x1000), PROT_R), OS_OK);
    contar(&despues);
    if (despues.usados != antes.usados)
        falla("página previa", despues.usados - antes.usados);
    exigir("task.quiesce (commit atómico)", gen_task_quiesce(proc), OS_OK);
    exigir("vmctl.space_destroy (commit atómico)", gen_vmctl_space_destroy(proc), OS_OK);
    exigir("task.destroy (commit atómico)", gen_task_destroy(proc), OS_OK);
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
    if (!CON_VTX) {
        exigir("task.create en A", gen_task_create(KIND_INVITADO, IMAGEN, sizeof IMAGEN - 1, &proc), OS_NOT_SUPPORTED);
        exigir("vmctl.space_create en A", gen_vmctl_space_create(os_procid_make(1, 0), KIND_INVITADO),
               OS_NOT_SUPPORTED);
    }
    for (i = 0; i < VUELTAS; i++) {
        if (CON_VTX)
            vuelta_os2();
        vuelta_nativa();
        if (i == 0)
            contar(&primera);
    }
    contar(&ultima);
    iguales(&primera, &ultima);
    if (ultima.usados != 0 || ultima.espacios != 0)
        falla("vmctl.stats al terminar", ultima.usados << 32 | ultima.espacios);
    /* Al final: agota las ranuras de memoria con frames (ver commit_atomico). */
    commit_atomico();
    os2sel4_puts("S5 OK " OS2SEL4_CONFIG "\n");
    os2sel4_halt();
}
