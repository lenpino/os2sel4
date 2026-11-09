/*
 * Memory server (Spec S5, R4; amendment S8, R4; D-54, D-75, D-77, D-81 to
 * D-86, D-131, D-132). Owner of all the frames of the spaces: it serves vmctl
 * (the personality, on the space of a process) and vm (a native process, on
 * its own space). No policy of any personality: the reservation accepts an
 * exact address or a lower bound, an alignment and neutral rights. A single
 * thread and one message at a time.
 *
 * Modules: reservas.c (ranges of every space), objetos.c (pool, slots and
 * free lists) and mapeo.c (EPT, host window, native VSpace, load window and
 * D-86 page map).
 *
 * Internal regions (Spec S10, R3; D-205): vmctl.reserve, commit and release
 * accept the neutral flag INTERNAL. An internal reservation is mapped in the
 * EPT with the requested rights but is neither committed nor writable in the
 * page map, and only commit and release with the same flag reach it; a
 * mismatch either way is INVALID_ARGUMENT. load_map reaches it. Memory does
 * not know its contents; the personality decides which regions are internal.
 * vm (native processes) does not accept the flag.
 *
 * Budgets (Spec S10, R4; D-211): every object of a space goes through
 * presupuesto.c, which charges it to the critical reserve, to the quota of
 * its space or to the shared rest. Exceeding any of them is NO_MEMORY, with
 * the cause in vmctl.space_stats; an exhausted critical reserve is also
 * warned on COM2. If the budgets do not fit at startup, memory never answers
 * ready.
 * Epochs (Spec S10, R5b; D-213): mapeo.c retires the unmapped guest frames
 * and keeps them RETIRED until (E) holds. Memory evaluates (E) for every
 * space when an operation asks for frames, again before answering NO_MEMORY
 * (and retries once if that reclaimed something), and proclife.exit (after
 * quiesce) reclaims everything.
 * Unexpected seL4 errors are logged on COM2 with «memoria: ».
 */

#include <sel4/sel4.h>
#include <stddef.h>

#include "arch.h"
#include "gen_cspace.h"
#include "gen_task_client.h"
#include "gen_proclife_demux.h"
#include "gen_vm_demux.h"
#include "gen_vmctl_demux.h"
#include "mapeo.h"
#include "objetos.h"
#include "presupuesto.h"
#include "kal42_boot.h"
#include "reservas.h"
#include "srvloop.h"

#define PAGINA RESERVAS_PAGINA

/* reserve rights and flags (Spec S8, «Memoria»). */
#define PROT_R 0x1u
#define PROT_W 0x2u
#define PROT_X 0x4u
#define PROT_TODOS (PROT_R | PROT_W | PROT_X)
#define FLAG_EXACT 0x1u
#define FLAG_COMMIT 0x2u
#define FLAG_INTERNAL 0x4u   /* vmctl only (D-205) */
#define FLAGS_TODAS (FLAG_EXACT | FLAG_COMMIT)
#define FLAGS_VMCTL (FLAGS_TODAS | FLAG_INTERNAL)

/* Valid ranges per backend. */
#define INVITADO_INI 0x1000ull
#define INVITADO_FIN 0x100000000ull
#define NATIVO_INI MAPEO_NATIVO_BASE
#define NATIVO_FIN (MAPEO_NATIVO_BASE + 0x100000000ull)

/* Space of a process, per PID index. */
static struct espacio {
    int vivo;
    os_procid_t proc;        /* with its generation (D-132) */
    struct reservas rs;
    struct mapeo_proc m;
} espacios[GEN_MAX_TASKS];
static uint32_t n_espacios;

/* --- Permissions ---------------------------------------------------------------------- */

static int es_personalidad(const struct gen_caller *c)
{
    return c->kind == GEN_KIND_SERVER && c->tid == 0 && GEN_SERVER_PERSONALITY != 0 &&
           c->pid == GEN_SERVER_PERSONALITY;
}

/* Live space of proc with the same generation, or NULL: NOT_FOUND. */
static struct espacio *espacio_de(os_procid_t proc)
{
    uint32_t i = os_procid_index(proc);

    if (i == 0 || i >= GEN_MAX_TASKS || !espacios[i].vivo || os_procid_v(espacios[i].proc) != os_procid_v(proc))
        return NULL;
    return &espacios[i];
}

/* Native space of the process calling vm (the index comes from the badge). */
static struct espacio *espacio_propio(const struct gen_caller *c)
{
    if (c->pid == 0 || c->pid >= GEN_MAX_TASKS || !espacios[c->pid].vivo || espacios[c->pid].m.kind != MAPEO_NATIVO)
        return NULL;
    return &espacios[c->pid];
}

/* --- Epochs (D-213) ----------------------------------------------------------------------- */

/* (E) for every guest space; returns how many frames it reclaimed. */
static uint32_t recuperar_todo(void)
{
    uint32_t i, n = 0;

    for (i = 1; i < GEN_MAX_TASKS; i++) {
        if (espacios[i].vivo && espacios[i].m.kind == MAPEO_INVITADO)
            n += mapeo_recuperar(&espacios[i].m);
    }
    return n;
}

/* --- Commit ----------------------------------------------------------------------------- */

/*
 * Commit call that created every frame (per object index), so that a failing
 * commit undoes only its own (S8 decision 36).
 */
static uint32_t compromiso_de[OBJ_MAX];
static uint32_t compromisos;

/*
 * Commits the pages of [addr, addr + size) that are not committed yet,
 * atomically: if it fails halfway, it unmaps those committed in this call and
 * leaves the already committed ones as they were.
 */
static enum os_status comprometer(struct espacio *e, uint64_t addr, uint64_t size, uint32_t prot, int interna)
{
    enum os_status st = OS_OK;
    uint32_t marca = ++compromisos, k;
    uint64_t off, hecho;

    if (marca == 0)
        marca = ++compromisos;   /* 0 marks no commit */
    for (off = 0; off < size && st == OS_OK; off += PAGINA) {
        if (mapeo_frame(&e->m, addr + off) != 0)
            continue;
        st = mapeo_pagina(&e->m, addr + off, (prot & PROT_W) != 0, interna);
        if (st == OS_OK && (k = mapeo_frame(&e->m, addr + off)) != 0)
            compromiso_de[k] = marca;
    }
    if (st == OS_OK)
        return st;
    for (hecho = 0; hecho < off; hecho += PAGINA) {
        k = mapeo_frame(&e->m, addr + hecho);
        if (k != 0 && compromiso_de[k] == marca) {
            compromiso_de[k] = 0;
            mapeo_quitar(&e->m, addr + hecho);
        }
    }
    return st;
}

/* Unmaps the committed pages of reservation i and removes it. */
static void liberar(struct espacio *e, int i)
{
    struct reserva r = e->rs.r[i];
    uint64_t off;

    for (off = 0; off < r.size; off += PAGINA)
        mapeo_quitar(&e->m, r.base + off);
    reservas_quitar(&e->rs, i);
}

/* flags already checked against the flags of the service. */
static enum os_status reservar(struct espacio *e, os_vaddr_t addr, os_size_t size, os_size_t align, uint32_t prot,
                               uint32_t flags, os_vaddr_t *base)
{
    enum os_status st;
    uint64_t b = 0;
    int i;

    if ((prot & ~PROT_TODOS) != 0 || prot == 0)
        return OS_INVALID_ARGUMENT;
    st = reservas_reservar(&e->rs, os_vaddr_v(addr), os_size_v(size), os_size_v(align), (flags & FLAG_EXACT) != 0,
                           &b);
    if (st != OS_OK)
        return st;
    i = reservas_buscar(&e->rs, b);
    e->rs.r[i].attr = flags & FLAG_INTERNAL;
    if (flags & FLAG_COMMIT) {
        st = comprometer(e, b, e->rs.r[i].size, prot, (flags & FLAG_INTERNAL) != 0);
        if (st != OS_OK) {
            liberar(e, i);
            return st;
        }
    }
    *base = os_vaddr(b);
    return OS_OK;
}

/* 1 if [a, a + n) holds the sentinel page of a guest space (D-212). */
static int toca_centinela(const struct espacio *e, uint64_t a, uint64_t n)
{
    return e->m.kind == MAPEO_INVITADO && a <= MAPEO_CENTINELA && MAPEO_CENTINELA - a < n;
}

/* flags: 0 or FLAG_INTERNAL, which must match the reservation (D-205). */
static enum os_status comprometer_rango(struct espacio *e, os_vaddr_t addr, os_size_t size, uint32_t prot,
                                        uint32_t flags)
{
    uint64_t a = os_vaddr_v(addr), n = reservas_redondear(os_size_v(size));
    int i;

    if ((prot & ~PROT_TODOS) != 0 || prot == 0 || (flags & ~FLAG_INTERNAL) != 0 || a % PAGINA != 0 ||
        os_size_v(size) == 0 || n == 0 || toca_centinela(e, a, n))
        return OS_INVALID_ARGUMENT;
    if ((i = reservas_contiene(&e->rs, a, n)) < 0)
        return OS_INVALID_ADDRESS;
    if (e->rs.r[i].attr != flags)
        return OS_INVALID_ARGUMENT;
    return comprometer(e, a, n, prot, flags != 0);
}

/* flags: 0 or FLAG_INTERNAL, which must match the reservation (D-205). */
static enum os_status liberar_base(struct espacio *e, os_vaddr_t addr, uint32_t flags)
{
    int i = reservas_buscar(&e->rs, os_vaddr_v(addr));

    if ((flags & ~FLAG_INTERNAL) != 0)
        return OS_INVALID_ARGUMENT;
    if (i < 0 || toca_centinela(e, os_vaddr_v(addr), PAGINA))
        return OS_INVALID_ADDRESS;
    if (e->rs.r[i].attr != flags)
        return OS_INVALID_ARGUMENT;
    liberar(e, i);
    return OS_OK;
}

/* --- vm service (native processes) ------------------------------------------------- */

enum os_status kal42_ipc_vm_reserve(const struct gen_caller *caller, os_vaddr_t addr, os_size_t size, os_size_t align,
                                    uint32_t prot, uint32_t flags, os_vaddr_t *base)
{
    struct espacio *e;

    if (caller->kind != GEN_KIND_NATIVE)
        return OS_ACCESS_DENIED;
    if ((e = espacio_propio(caller)) == NULL)
        return OS_NOT_FOUND;
    if ((flags & ~FLAGS_TODAS) != 0)
        return OS_INVALID_ARGUMENT;
    return reservar(e, addr, size, align, prot, flags, base);
}

enum os_status kal42_ipc_vm_commit(const struct gen_caller *caller, os_vaddr_t addr, os_size_t size, uint32_t prot)
{
    struct espacio *e;

    if (caller->kind != GEN_KIND_NATIVE)
        return OS_ACCESS_DENIED;
    if ((e = espacio_propio(caller)) == NULL)
        return OS_NOT_FOUND;
    return comprometer_rango(e, addr, size, prot, 0);
}

enum os_status kal42_ipc_vm_release(const struct gen_caller *caller, os_vaddr_t addr)
{
    struct espacio *e;

    if (caller->kind != GEN_KIND_NATIVE)
        return OS_ACCESS_DENIED;
    if ((e = espacio_propio(caller)) == NULL)
        return OS_NOT_FOUND;
    return liberar_base(e, addr, 0);
}

/* --- vmctl service (the personality) ---------------------------------------------------- */

static void destruir(struct espacio *e)
{
    if (e->m.kind == MAPEO_INVITADO)
        ventana_quitar(e->m.pid);
    mapeo_destruir(&e->m);
    e->rs.n = 0;
    e->vivo = 0;
}

enum os_status kal42_ipc_vmctl_space_create(const struct gen_caller *caller, os_procid_t proc, uint32_t kind)
{
    uint32_t i = os_procid_index(proc);
    struct espacio *e;
    enum os_status st;

    if (!es_personalidad(caller))
        return OS_ACCESS_DENIED;
    if (i == 0 || i >= GEN_MAX_TASKS || (os_procid_v(proc) >> 24 & 0xFFu) != 0 ||
        (kind != MAPEO_INVITADO && kind != MAPEO_NATIVO))
        return OS_INVALID_ARGUMENT;
    if (kind == MAPEO_INVITADO && !arch_guest_supported())
        return OS_NOT_SUPPORTED;   /* no guest space (configuration A: no EPT) */
    e = &espacios[i];
    if (e->vivo)
        return OS_ALREADY_EXISTS;
    pres_espacio_nuevo(i);
    recuperar_todo();
    if (kind == MAPEO_INVITADO)
        reservas_init(&e->rs, INVITADO_INI, INVITADO_FIN);
    else
        reservas_init(&e->rs, NATIVO_INI, NATIVO_FIN);
    st = mapeo_crear(&e->m, i, kind);
    if (st == OS_OK && kind == MAPEO_INVITADO) {
        uint64_t b = 0;

        /* Sentinel of D-212: its page is reserved so that no one else takes it. */
        st = reservas_reservar(&e->rs, MAPEO_CENTINELA, PAGINA, PAGINA, 1, &b);
        if (st == OS_OK)
            st = mapeo_centinela(&e->m);
    }
    if (st != OS_OK) {
        destruir(e);
        return st;
    }
    e->proc = proc;
    e->vivo = 1;
    n_espacios++;
    return OS_OK;
}

/* Unmaps everything and deletes the space of proc (D-84). NOT_FOUND: no space. */
static enum os_status salida(os_procid_t proc)
{
    struct espacio *e;

    if ((e = espacio_de(proc)) == NULL)
        return OS_NOT_FOUND;
    destruir(e);
    n_espacios--;
    return OS_OK;
}

/* proclife.exit (Spec S9; D-198): only proc (checked by the demultiplexer); idempotent. */
enum os_status kal42_ipc_proclife_exit(const struct gen_caller *caller, os_procid_t proc)
{
    (void)caller;
    salida(proc);
    return OS_OK;
}

enum os_status kal42_ipc_vmctl_reserve(const struct gen_caller *caller, os_procid_t proc, os_vaddr_t addr,
                                       os_size_t size, os_size_t align, uint32_t prot, uint32_t flags, os_vaddr_t *base)
{
    struct espacio *e;
    enum os_status st;

    if (!es_personalidad(caller))
        return OS_ACCESS_DENIED;
    if ((e = espacio_de(proc)) == NULL)
        return OS_NOT_FOUND;
    if ((flags & ~FLAGS_VMCTL) != 0)
        return OS_INVALID_ARGUMENT;
    recuperar_todo();
    st = reservar(e, addr, size, align, prot, flags, base);
    mapeo_invalidar(&e->m);   /* a failed COMMIT unmaps what it committed */
    if (st == OS_NO_MEMORY && recuperar_todo() > 0) {
        st = reservar(e, addr, size, align, prot, flags, base);
        mapeo_invalidar(&e->m);
    }
    return st;
}

enum os_status kal42_ipc_vmctl_commit(const struct gen_caller *caller, os_procid_t proc, os_vaddr_t addr,
                                      os_size_t size, uint32_t prot, uint32_t flags)
{
    struct espacio *e;
    enum os_status st;

    if (!es_personalidad(caller))
        return OS_ACCESS_DENIED;
    if ((e = espacio_de(proc)) == NULL)
        return OS_NOT_FOUND;
    recuperar_todo();
    st = comprometer_rango(e, addr, size, prot, flags);
    mapeo_invalidar(&e->m);   /* a failed commit unmaps what it committed */
    if (st == OS_NO_MEMORY && recuperar_todo() > 0) {
        st = comprometer_rango(e, addr, size, prot, flags);
        mapeo_invalidar(&e->m);
    }
    return st;
}

enum os_status kal42_ipc_vmctl_release(const struct gen_caller *caller, os_procid_t proc, os_vaddr_t addr,
                                       uint32_t flags)
{
    struct espacio *e;
    enum os_status st;

    if (!es_personalidad(caller))
        return OS_ACCESS_DENIED;
    if ((e = espacio_de(proc)) == NULL)
        return OS_NOT_FOUND;
    st = liberar_base(e, addr, flags);
    mapeo_invalidar(&e->m);   /* the reply goes only after the invept (D-212) */
    return st;
}

enum os_status kal42_ipc_vmctl_load_map(const struct gen_caller *caller, os_procid_t proc, os_vaddr_t addr,
                                        os_size_t size, os_size_t *off)
{
    uint64_t a = os_vaddr_v(addr), n = os_size_v(size), o = 0, p;
    struct espacio *e;
    enum os_status st;

    if (!es_personalidad(caller))
        return OS_ACCESS_DENIED;
    if ((e = espacio_de(proc)) == NULL)
        return OS_NOT_FOUND;
    if (e->m.kind != MAPEO_INVITADO || a % PAGINA != 0 || n % PAGINA != 0 || n == 0)
        return OS_INVALID_ARGUMENT;
    if (reservas_contiene(&e->rs, a, n) < 0)
        return OS_INVALID_ADDRESS;
    for (p = 0; p < n; p += PAGINA) {
        if (mapeo_frame(&e->m, a + p) == 0)
            return OS_INVALID_ADDRESS;   /* page reserved but not committed */
    }
    st = ventana_mapear(&e->m, a, n, &o);
    if (st == OS_OK)
        *off = os_size(o);
    return st;
}

enum os_status kal42_ipc_vmctl_load_unmap(const struct gen_caller *caller, os_procid_t proc)
{
    struct espacio *e;

    if (!es_personalidad(caller))
        return OS_ACCESS_DENIED;
    if ((e = espacio_de(proc)) == NULL)
        return OS_NOT_FOUND;
    if (e->m.kind == MAPEO_INVITADO)
        ventana_quitar(e->m.pid);
    return OS_OK;
}

/* Little-endian u32 at p. */
static void poner32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

enum os_status kal42_ipc_vmctl_stats(const struct gen_caller *caller, uint64_t *free_frames, uint64_t *used_frames,
                                     uint32_t *spaces, uint8_t *tables, uint32_t tables_cap, uint32_t *tables_len)
{
    static const enum obj_tipo tipos[] = { OBJ_GUEST_TABLE_3, OBJ_GUEST_TABLE_2, OBJ_GUEST_TABLE_1,
                                           OBJ_HOST_TABLE_2, OBJ_HOST_TABLE_1 };
    uint32_t i, creados, retenidos;

    if (!es_personalidad(caller))
        return OS_ACCESS_DENIED;
    *free_frames = obj_frames_libres();
    *used_frames = obj_frames_usados();
    *spaces = n_espacios;
    *tables_len = 0;
    if (tables_cap < sizeof tipos / sizeof tipos[0] * 12)
        return OS_OK;
    for (i = 0; i < sizeof tipos / sizeof tipos[0]; i++) {
        obj_conteo(tipos[i], &creados, &retenidos);
        poner32(tables + 12 * i, creados - retenidos);
        poner32(tables + 12 * i + 4, retenidos);
        poner32(tables + 12 * i + 8, creados);
    }
    *tables_len = 12 * i;
    return OS_OK;
}

enum os_status kal42_ipc_vmctl_space_stats(const struct gen_caller *caller, os_procid_t proc, uint32_t *user_frames,
                                           uint32_t *internal_frames, uint32_t *tables, uint32_t *last_failure,
                                           uint32_t *retired_frames, uint32_t *reclaimed_frames)
{
    const struct pres_cuenta *c;
    struct espacio *e;

    if (!es_personalidad(caller))
        return OS_ACCESS_DENIED;
    if ((e = espacio_de(proc)) == NULL)
        return OS_NOT_FOUND;
    c = pres_cuenta(os_procid_index(proc));
    *user_frames = c->usuario;
    *internal_frames = c->interno;
    *tables = c->tablas;
    *last_failure = c->causa;
    *retired_frames = e->m.n_retirados;
    *reclaimed_frames = e->m.recuperados;
    return OS_OK;
}

/*
 * B2 of D-213 (Spec S13, R1; D-251, 3): S[k] = 0 for a TCB of proc that the
 * personality stopped for good. Memory cannot check the suspension: it is the
 * precondition of the caller (task.stop_thread answered).
 */
enum os_status kal42_ipc_vmctl_epoch_clear(const struct gen_caller *caller, os_procid_t proc, uint32_t k)
{
    struct espacio *e;

    if (!es_personalidad(caller))
        return OS_ACCESS_DENIED;
    if ((e = espacio_de(proc)) == NULL)
        return OS_NOT_FOUND;
    return mapeo_epoca_limpiar(&e->m, k);
}

/*
 * Transfer windows (Spec S11, R1; D-221, D-222). callers (personality and proc)
 * is checked by the demultiplexer.
 */
enum os_status kal42_ipc_vmctl_window_create(const struct gen_caller *caller, os_procid_t proc, uint32_t k,
                                             uint32_t *created)
{
    struct espacio *e;
    enum os_status st;

    (void)caller;
    if ((e = espacio_de(proc)) == NULL)
        return OS_NOT_FOUND;
    if (k == 0 || k >= GEN_MAX_THREADS)
        return OS_INVALID_ARGUMENT;
    recuperar_todo();
    st = mapeo_ventana_crear(&e->m, k, created);
    if (st == OS_NO_MEMORY && recuperar_todo() > 0)
        st = mapeo_ventana_crear(&e->m, k, created);
    return st;
}

enum os_status kal42_ipc_vmctl_window_destroy(const struct gen_caller *caller, os_procid_t proc, uint32_t k)
{
    struct espacio *e;

    (void)caller;
    if ((e = espacio_de(proc)) == NULL)
        return OS_NOT_FOUND;
    if (k == 0 || k >= GEN_MAX_THREADS)
        return OS_INVALID_ARGUMENT;
    mapeo_ventana_quitar(&e->m, k);
    return OS_OK;
}

/* Diagnostics of the pool (Spec S10, R4): the Untyped in use and how much of it was handed out. */
enum os_status kal42_ipc_vmctl_pool_stats(const struct gen_caller *caller, uint32_t *untyped_actual,
                                          uint32_t *untyped_total, uint64_t *untyped_bytes, uint64_t *untyped_used)
{
    if (!es_personalidad(caller))
        return OS_ACCESS_DENIED;
    obj_pool(untyped_actual, untyped_total, untyped_bytes, untyped_used);
    return OS_OK;
}

/* --- Startup --------------------------------------------------------------------------- */

#ifdef GEN_CHECK_STATUS
/* A status not declared in vm.toml or vmctl.toml is a test failure (D-128). */
void gen_status_undeclared(uint32_t label, uint32_t status)
{
    kal42_puts("memoria: estado no declarado etiqueta=");
    kal42_put_hex(label);
    kal42_puts(" estado=");
    kal42_put_dec(status);
    kal42_puts("\n");
}
#endif

static const struct srv_service servicios[] = {
    { 4, gen_vm_demux },
    { 7, gen_vmctl_demux },
    { 13, gen_proclife_demux },
};

int main(void)
{
    enum os_status st = obj_init();

    /* Budgets that do not fit: no ready, the boot stops here (D-211). */
    if (st == OS_OK && pres_init() != OS_OK)
        kal42_halt();
    if (st == OS_OK)
        st = mapeo_init();
    if (st != OS_OK) {
        kal42_puts("memoria: no se pudieron crear las tablas permanentes, estado ");
        kal42_put_dec(st);
        kal42_puts("\n");
    }
    gen_task_ready();
    srv_loop(servicios, sizeof servicios / sizeof servicios[0]);
}
