/*
 * Servidor de memoria (Spec S5, R4; D-54, D-75 a D-84). Dueño de todos los
 * frames del invitado: atiende mem (hilos OS/2, D-79, D-80, D-81) y memctl
 * (la personalidad, D-79, D-82, D-84). Un solo hilo y un mensaje a la vez.
 *
 * Módulos: arena.c (reservas por PID), flags.c (D-81), objetos.c (pool,
 * ranuras y listas libres) y mapeo.c (EPT, ventana host, ventana de carga y
 * mapa de páginas de D-86).
 * Los errores inesperados de seL4 se registran en COM2 con «memoria: ».
 */

#include <sel4/sel4.h>
#include <stddef.h>

#include "arena.h"
#include "flags.h"
#include "gen_cspace.h"
#include "gen_errors.h"
#include "gen_mem_demux.h"
#include "gen_memctl_demux.h"
#include "gen_task_client.h"
#include "mapeo.h"
#include "objetos.h"
#include "os2sel4_boot.h"
#include "srvloop.h"

#define PAGINA ARENA_PAGINA

/* Región de sistema (D-76): GDT del hilo tid, dos páginas. */
#define GDT_BASE 0xF0000000u
#define GDT_PASO 0x2000u

static struct proc {
    int vivo;
    struct arena arena;
    struct mapeo_proc m;
} procs[GEN_MAX_TASKS];
static uint32_t n_procs;

/* --- Permisos (D-79) ------------------------------------------------------------- */

/* Proceso del hilo OS/2 que llama, o NULL. */
static struct proc *proc_de_hilo(const struct gen_caller *c)
{
    if (c->kind != GEN_KIND_OS2 || c->pid == 0 || c->pid >= GEN_MAX_TASKS || !procs[c->pid].vivo)
        return NULL;
    return &procs[c->pid];
}

static int es_personalidad(const struct gen_caller *c)
{
    return c->kind == GEN_KIND_SERVER && c->tid == 0 && GEN_SERVER_PERSONALITY != 0 &&
           c->pid == GEN_SERVER_PERSONALITY;
}

/* Proceso con estado, o NULL. */
static struct proc *proc_de(uint32_t pid)
{
    return pid != 0 && pid < GEN_MAX_TASKS && procs[pid].vivo ? &procs[pid] : NULL;
}

/* --- Compromiso ------------------------------------------------------------------------ */

/* Desmapea las páginas comprometidas de la reserva r. */
static void descomprometer(struct proc *p, const struct arena_reserva *r)
{
    uint32_t off;

    for (off = 0; off < r->committed; off += PAGINA)
        mapeo_quitar(&p->m, r->base + off);
}

/*
 * Crea y mapea las páginas comprometidas de la reserva i. Si falla, deshace
 * lo hecho y quita la reserva.
 */
static uint32_t comprometer(struct proc *p, uint32_t pid, int i)
{
    struct arena_reserva r = p->arena.r[i];
    struct flags_mem f;
    uint32_t off, st = 0;

    flags_alloc(r.flags, &f);
    for (off = 0; off < r.committed && st == 0; off += PAGINA)
        st = mapeo_pagina(&p->m, pid, r.base + off, f.escritura);
    if (st != 0) {
        descomprometer(p, &r);
        arena_quitar(&p->arena, i);
    }
    return st;
}

/* --- Servicio mem --------------------------------------------------------------------- */

uint32_t mem_alloc(const struct gen_caller *caller, uint32_t size, uint32_t flags, uint32_t *addr)
{
    struct proc *p = proc_de_hilo(caller);
    struct flags_mem f;
    uint32_t base = 0, st;

    if (p == NULL)
        return ERROR_ACCESS_DENIED;
    if ((st = flags_alloc(flags, &f)) != 0)
        return st;
    st = arena_reservar(&p->arena, ARENA_PRIVADA, size, f.compromiso ? size : 0, flags, ARENA_ORIGEN_ALLOC, &base);
    if (st == 0)
        st = comprometer(p, caller->pid, arena_buscar(&p->arena, base));
    if (st == 0)
        *addr = base;
    return st;
}

uint32_t mem_free(const struct gen_caller *caller, uint32_t addr)
{
    struct proc *p = proc_de_hilo(caller);
    int i;

    if (p == NULL)
        return ERROR_ACCESS_DENIED;
    i = arena_buscar(&p->arena, addr);
    if (i < 0 || p->arena.r[i].origen != ARENA_ORIGEN_ALLOC)
        return ERROR_INVALID_ADDRESS;
    descomprometer(p, &p->arena.r[i]);
    arena_quitar(&p->arena, i);
    return 0;
}

/* --- Servicio memctl ------------------------------------------------------------------- */

static void destruir(struct proc *p, uint32_t pid)
{
    ventana_quitar(pid);
    mapeo_destruir(&p->m);
    arena_init(&p->arena);
    p->vivo = 0;
}

uint32_t memctl_proc_create(const struct gen_caller *caller, uint32_t pid)
{
    struct proc *p;
    uint32_t tid, st;

    if (!es_personalidad(caller))
        return ERROR_ACCESS_DENIED;
    if (pid == 0 || pid >= GEN_MAX_TASKS || procs[pid].vivo)
        return ERROR_INVALID_PARAMETER;
    p = &procs[pid];
    st = mapeo_crear(&p->m, pid);
    /* GDT de cada hilo, en solo lectura en la EPT (D-76); el monitor la escribe por la ventana host. */
    for (tid = 1; tid < GEN_MAX_THREADS && st == 0; tid++) {
        st = mapeo_pagina(&p->m, pid, GDT_BASE + tid * GDT_PASO, 0);
        if (st == 0)
            st = mapeo_pagina(&p->m, pid, GDT_BASE + tid * GDT_PASO + PAGINA, 0);
    }
    if (st != 0) {
        destruir(p, pid);
        return st;
    }
    arena_init(&p->arena);
    p->vivo = 1;
    n_procs++;
    return 0;
}

uint32_t memctl_proc_destroy(const struct gen_caller *caller, uint32_t pid)
{
    struct proc *p;

    if (!es_personalidad(caller))
        return ERROR_ACCESS_DENIED;
    if ((p = proc_de(pid)) == NULL)
        return ERROR_INVALID_PARAMETER;
    destruir(p, pid);
    n_procs--;
    return 0;
}

uint32_t memctl_map(const struct gen_caller *caller, uint32_t pid, uint32_t addr, uint32_t size, uint32_t flags)
{
    struct proc *p;
    struct flags_mem f;
    uint32_t st;

    if (!es_personalidad(caller))
        return ERROR_ACCESS_DENIED;
    if ((p = proc_de(pid)) == NULL)
        return ERROR_INVALID_PARAMETER;
    if ((st = flags_map(flags, &f)) != 0)
        return st;
    if ((st = arena_reservar_en(&p->arena, addr, size, size, flags, ARENA_ORIGEN_MAP)) != 0)
        return st;
    return comprometer(p, pid, arena_buscar(&p->arena, addr));
}

uint32_t memctl_load_map(const struct gen_caller *caller, uint32_t pid, uint32_t addr, uint32_t size, uint32_t *off)
{
    struct proc *p;

    if (!es_personalidad(caller))
        return ERROR_ACCESS_DENIED;
    if ((p = proc_de(pid)) == NULL)
        return ERROR_INVALID_PARAMETER;
    if (addr % PAGINA != 0 || size % PAGINA != 0 || arena_comprometido(&p->arena, addr, size) < 0)
        return ERROR_INVALID_PARAMETER;
    return ventana_mapear(&p->m, pid, addr, size, off);
}

uint32_t memctl_load_unmap(const struct gen_caller *caller, uint32_t pid)
{
    if (!es_personalidad(caller))
        return ERROR_ACCESS_DENIED;
    if (proc_de(pid) == NULL)
        return ERROR_INVALID_PARAMETER;
    ventana_quitar(pid);
    return 0;
}

uint32_t memctl_stats(const struct gen_caller *caller, uint32_t *free_frames, uint32_t *used_frames, uint32_t *procs_vivos)
{
    if (!es_personalidad(caller))
        return ERROR_ACCESS_DENIED;
    *free_frames = obj_frames_libres();
    *used_frames = obj_frames_usados();
    *procs_vivos = n_procs;
    return 0;
}

/* --- Arranque ------------------------------------------------------------------------- */

static const struct srv_service servicios[] = {
    { 4, gen_mem_demux },
    { 7, gen_memctl_demux },
};

int main(void)
{
    uint32_t st = obj_init();

    if (st == 0)
        st = mapeo_init();

    if (st != 0) {
        os2sel4_puts("memoria: no se pudieron crear las tablas permanentes, APIRET ");
        os2sel4_put_dec(st);
        os2sel4_puts("\n");
    }
    gen_task_ready();
    srv_loop(servicios, sizeof servicios / sizeof servicios[0]);
}
