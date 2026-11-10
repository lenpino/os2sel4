/*
 * Host test of the transfer windows of the memory server (Spec S11, R1; D-221,
 * D-222): the real memory.c and mapeo.c over the simulated backend of sim/.
 * Idempotent creation per slot, mapping in the task and in every server with
 * window = true, charge to the quota of the space, full undo on any failure,
 * window_destroy and the unmapping when the space is destroyed. It is run for
 * the generated code of idl/servers.toml (one server with window) and of
 * test/s11/servers.toml (two: test/memory/Makefile), and with 8 thread slots,
 * where the windows of two PIDs share a 2 MB region of a server (BUG-007).
 */

#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

#include "gen_cspace.h"
#include "gen_proclife_demux.h"
#include "gen_vm_demux.h"
#include "gen_vmctl_demux.h"
#include "kal42_boot.h"
#include "mapeo.h"
#include "objetos.h"
#include "presupuesto.h"
#include "sim.h"

#define MAPA_MEMORIA 0x0000004000000000ull
#define EPOCA_BLOQUE 0x2000u
#define PAGINA 0x1000u

static const uint32_t servidores[GEN_WINDOW_N + 1] = GEN_WINDOW_SERVERS;

struct recursos {
    unsigned mapeos, copias;
    uint64_t frames;
    uint32_t uso[OBJ_NTIPOS];
};

static struct recursos medir(void)
{
    struct recursos r = { sim_mapeos_vivos(), sim_copias_vivas(), obj_frames_usados(), { 0 } };
    uint32_t t, creados, libres;

    for (t = 1; t < OBJ_NTIPOS; t++) {
        obj_conteo((enum obj_tipo)t, &creados, &libres);
        r.uso[t] = creados - libres;
    }
    return r;
}

static void igual(const char *caso, const struct recursos *base)
{
    struct recursos r = medir();
    uint32_t t;

    if (r.mapeos != base->mapeos || r.copias != base->copias || r.frames != base->frames)
        falla("%s: mapeos %u/%u, copias %u/%u, frames %llu/%llu", caso, r.mapeos, base->mapeos, r.copias, base->copias,
              (unsigned long long)r.frames, (unsigned long long)base->frames);
    for (t = 1; t < OBJ_NTIPOS; t++) {
        if (r.uso[t] != base->uso[t])
            falla("%s: %u objetos del tipo %u en uso, se esperaban %u", caso, r.uso[t], t, base->uso[t]);
    }
}

static const uint32_t kinds[] = { MAPEO_NATIVO, MAPEO_INVITADO };

/* Every page of window k of proc is mapped in the task and in every server. */
static void mapeada(const char *caso, os_procid_t proc, uint32_t k, int si)
{
    uint32_t pid = os_procid_index(proc), p, s;

    for (p = 0; p < GEN_WINDOW_PAGES; p++) {
        uint64_t d = (uint64_t)p * PAGINA;
        seL4_CPtr tarea = sim_mapeado_en(GEN_SLOT_PROC_VSPACE(pid), GEN_WINDOW_TASK(k) + d);

        if ((tarea != 0) != si)
            falla("%s: página %u en la tarea: %llu", caso, p, (unsigned long long)tarea);
        for (s = 0; s < GEN_WINDOW_N; s++) {
            seL4_CPtr c = sim_mapeado_en(GEN_SLOT_WINDOW_VSPACE(servidores[s]), GEN_WINDOW_SERVER(pid, k) + d);

            if ((c != 0) != si)
                falla("%s: página %u en el servidor %u: %llu", caso, p, servidores[s], (unsigned long long)c);
        }
    }
}

static os_procid_t nuevo(uint32_t pid, uint32_t kind)
{
    os_procid_t proc = os_procid_make(pid, 1);

    exigir("space_create", kal42_ipc_vmctl_space_create(&PERSONALIDAD, proc, kind), OS_OK);
    return proc;
}

static void acabar(os_procid_t proc)
{
    exigir("proclife.exit", kal42_ipc_proclife_exit(&PROC, proc), OS_OK);
}

static void crear(const char *caso, os_procid_t proc, uint32_t k, uint32_t creada)
{
    uint32_t c = 99;

    exigir(caso, kal42_ipc_vmctl_window_create(&PERSONALIDAD, proc, k, &c), OS_OK);
    if (c != creada)
        falla("%s: created = %u, se esperaba %u", caso, c, creada);
}

/* Creation, idempotency, accounting, window_destroy and the end of the space. */
static void ciclo(uint32_t kind, const struct recursos *base)
{
    os_procid_t proc = nuevo(1, kind);
    const struct pres_cuenta *c = pres_cuenta(1);
    uint32_t antes = c->usuario, k = 3;

    crear("creación", proc, k, 1);
    crear("repetida", proc, k, 0);
    mapeada("creada", proc, k, 1);
    if (c->usuario != antes + GEN_WINDOW_PAGES)
        falla("cuota: %u frames, se esperaban %u", c->usuario, antes + GEN_WINDOW_PAGES);
    crear("ranura 1", proc, 1, 1);
    exigir("window_destroy", kal42_ipc_vmctl_window_destroy(&PERSONALIDAD, proc, 1), OS_OK);
    mapeada("destruida", proc, 1, 0);
    if (c->usuario != antes + GEN_WINDOW_PAGES)
        falla("cuota tras destruir: %u", c->usuario);
    exigir("window_destroy sin ventana", kal42_ipc_vmctl_window_destroy(&PERSONALIDAD, proc, 2), OS_OK);
    acabar(proc);
    mapeada("fin", proc, k, 0);
    igual("fin del espacio", base);
}

static void rechazos(const struct recursos *base)
{
    os_procid_t proc = nuevo(1, MAPEO_NATIVO);
    uint32_t c;

    exigir("sin espacio", kal42_ipc_vmctl_window_create(&PERSONALIDAD, os_procid_make(2, 1), 1, &c), OS_NOT_FOUND);
    exigir("k = 0", kal42_ipc_vmctl_window_create(&PERSONALIDAD, proc, 0, &c), OS_INVALID_ARGUMENT);
    exigir("k fuera", kal42_ipc_vmctl_window_create(&PERSONALIDAD, proc, GEN_MAX_THREADS, &c), OS_INVALID_ARGUMENT);
    exigir("destruir k fuera", kal42_ipc_vmctl_window_destroy(&PERSONALIDAD, proc, GEN_MAX_THREADS), OS_INVALID_ARGUMENT);
    acabar(proc);
    igual("rechazos", base);
}

/*
 * Two spaces with a window each, ended in both orders (BUG-007). With 8 slots
 * their windows share a level 1 table of every server: it stays while either
 * space uses it and goes when the last one ends.
 */
static void dos_espacios(const struct recursos *base)
{
    unsigned orden;

    for (orden = 0; orden < 2; orden++) {
        os_procid_t a = nuevo(2, MAPEO_NATIVO), b = nuevo(3, MAPEO_INVITADO);

        crear("espacio 2", a, 1, 1);
        crear("espacio 3", b, 1, 1);
        mapeada("espacio 2", a, 1, 1);
        mapeada("espacio 3", b, 1, 1);
        acabar(orden == 0 ? a : b);
        mapeada("el otro sigue", orden == 0 ? b : a, 1, 1);
        crear("el otro, ranura 2", orden == 0 ? b : a, 2, 1);
        acabar(orden == 0 ? b : a);
        igual("dos espacios", base);
    }
}

/* Failure at the n-th seL4 operation of op; returns 0 when the injection no longer fires. */
static int con_error(enum sim_op op, unsigned n, const struct recursos *base)
{
    os_procid_t proc = nuevo(1, MAPEO_NATIVO);
    struct recursos antes;
    uint32_t c = 0;
    enum os_status st;

    antes = medir();
    sim_inyectar(op, n, seL4_FailedLookup);
    sim_errores_esperados = 1;
    st = kal42_ipc_vmctl_window_create(&PERSONALIDAD, proc, 2, &c);
    sim_errores_esperados = 0;
    sim_inyectar_limpiar();
    if (st == OS_OK) {
        acabar(proc);
        igual("error sin efecto", base);
        return 0;
    }
    if (st != OS_INTERNAL)
        falla("error inyectado (%d, %u): estado %d", op, n, st);
    mapeada("tras el error", proc, 2, 0);
    igual("tras el error", &antes);
    acabar(proc);
    igual("error y fin", base);
    return 1;
}

static void errores(const struct recursos *base)
{
    static const enum sim_op ops[] = { SIM_MAPA_HOST, SIM_TABLA, SIM_COPIA };
    unsigned i, n;

    for (i = 0; i < sizeof ops / sizeof ops[0]; i++) {
        for (n = 0; n < 2000 && con_error(ops[i], n, base); n++)
            ;
        if (n == 2000)
            falla("la inyección del error %d no terminó", ops[i]);
    }
}

/* No frame left for page n: NO_MEMORY and nothing created. */
static int sin_frames(int n, const struct recursos *base)
{
    os_procid_t proc = nuevo(1, MAPEO_INVITADO);
    struct recursos antes = medir();
    uint32_t c = 0;
    enum os_status st;

    fallar_frames = n;
    st = kal42_ipc_vmctl_window_create(&PERSONALIDAD, proc, 2, &c);
    fallar_frames = -1;
    if (st == OS_OK) {
        acabar(proc);
        return 0;
    }
    exigir("sin frames", st, OS_NO_MEMORY);
    mapeada("sin frames", proc, 2, 0);
    igual("sin frames", &antes);
    acabar(proc);
    igual("sin frames y fin", base);
    return 1;
}

int main(void)
{
    const struct pres_politica pol = { { 12, 0, UINT64_MAX }, { 80, 0, UINT64_MAX }, { 12, 0, UINT64_MAX } };
    const void *mapa = mmap((void *)MAPA_MEMORIA, (size_t)GEN_MAX_TASKS * (KAL42_PAGE_MAP_SIZE + EPOCA_BLOQUE),
                      PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    struct recursos base;
    uint32_t i;
    int n;

    if (mapa != (void *)MAPA_MEMORIA) {
        perror("test_ventana: mmap del mapa de páginas");
        return 2;
    }
    fallar_frames = -1;
    exigir("obj_init", obj_init(), OS_OK);
    exigir("pres_init_con", pres_init_con(&pol), OS_OK);
    exigir("mapeo_init", mapeo_init(), OS_OK);
    /*
     * Warm-up: the level 2 table of every server is permanent once created. It
     * uses a PID that no case uses, so the tables of a process that are not
     * returned to their lists stay visible in the cases.
     */
    {
        os_procid_t p = nuevo(GEN_MAX_TASKS - 1, MAPEO_NATIVO);

        crear("calentamiento", p, 1, 1);
        acabar(p);
    }
    base = medir();
    /* The account of an index out of range is the one of space 0 (a guard). */
    if (pres_cuenta(GEN_MAX_TASKS) != pres_cuenta(0))
        falla("pres_cuenta(%u) no es la cuenta del espacio 0", GEN_MAX_TASKS);
    for (i = 0; i < sizeof kinds / sizeof kinds[0]; i++)
        ciclo(kinds[i], &base);
    rechazos(&base);
    dos_espacios(&base);
    errores(&base);
    for (n = 0; n < 200 && sin_frames(n, &base); n++)
        ;
    if (fallos != 0) {
        fprintf(stderr, "test_ventana: %d fallos\n", fallos);
        return 1;
    }
    printf("test_ventana: ventanas por ranura con %d servidores, reversión y fin, OK\n", GEN_WINDOW_N);
    return 0;
}
