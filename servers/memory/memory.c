/*
 * Servidor de memoria (Spec S5, R4; enmienda S8, R4; D-54, D-75, D-77, D-81
 * a D-86, D-131, D-132). Dueño de todos los frames de los espacios: atiende
 * vmctl (la personalidad, sobre el espacio de un proceso) y vm (un proceso
 * nativo, sobre su propio espacio). Sin política de ninguna personalidad: la
 * reserva acepta una dirección exacta o una cota, una alineación y derechos
 * neutros. Un solo hilo y un mensaje a la vez.
 *
 * Módulos: reservas.c (rangos de cada espacio), objetos.c (pool, ranuras y
 * listas libres) y mapeo.c (EPT, ventana host, VSpace nativo, ventana de
 * carga y mapa de páginas de D-86).
 * Los errores inesperados de seL4 se registran en COM2 con «memoria: ».
 */

#include <sel4/sel4.h>
#include <stddef.h>

#include "gen_cspace.h"
#include "gen_task_client.h"
#include "gen_vm_demux.h"
#include "gen_vmctl_demux.h"
#include "mapeo.h"
#include "objetos.h"
#include "os2sel4_boot.h"
#include "reservas.h"
#include "srvloop.h"

#define PAGINA RESERVAS_PAGINA

/* Derechos y flags de reserve (Spec S8, «Memoria»). */
#define PROT_R 0x1u
#define PROT_W 0x2u
#define PROT_X 0x4u
#define PROT_TODOS (PROT_R | PROT_W | PROT_X)
#define FLAG_EXACT 0x1u
#define FLAG_COMMIT 0x2u
#define FLAGS_TODAS (FLAG_EXACT | FLAG_COMMIT)

/* Rangos válidos por backend. */
#define INVITADO_INI 0x1000ull
#define INVITADO_FIN 0x100000000ull
#define NATIVO_INI MAPEO_NATIVO_BASE
#define NATIVO_FIN (MAPEO_NATIVO_BASE + 0x100000000ull)

/* Espacio de un proceso, por índice de PID. */
static struct espacio {
    int vivo;
    os_procid_t proc;        /* con su generación (D-132) */
    struct reservas rs;
    struct mapeo_proc m;
} espacios[GEN_MAX_TASKS];
static uint32_t n_espacios;

/* --- Permisos ----------------------------------------------------------------------- */

static int es_personalidad(const struct gen_caller *c)
{
    return c->kind == GEN_KIND_SERVER && c->tid == 0 && GEN_SERVER_PERSONALITY != 0 &&
           c->pid == GEN_SERVER_PERSONALITY;
}

/* Espacio vivo de proc con la misma generación, o NULL: NOT_FOUND. */
static struct espacio *espacio_de(os_procid_t proc)
{
    uint32_t i = os_procid_index(proc);

    if (i == 0 || i >= GEN_MAX_TASKS || !espacios[i].vivo || os_procid_v(espacios[i].proc) != os_procid_v(proc))
        return NULL;
    return &espacios[i];
}

/* Espacio nativo del proceso que llama a vm (el índice sale del badge). */
static struct espacio *espacio_propio(const struct gen_caller *c)
{
    if (c->pid == 0 || c->pid >= GEN_MAX_TASKS || !espacios[c->pid].vivo || espacios[c->pid].m.kind != MAPEO_NATIVO)
        return NULL;
    return &espacios[c->pid];
}

/* --- Compromiso ------------------------------------------------------------------------ */

/*
 * Llamada de compromiso que creó cada frame (por índice de objeto), para que
 * un compromiso que falla deshaga solo lo suyo (decisión 36 de S8).
 */
static uint32_t compromiso_de[OBJ_MAX];
static uint32_t compromisos;

/*
 * Compromete las páginas de [addr, addr + size) que aún no lo están, de forma
 * atómica: si falla a mitad, desmapea las que comprometió en esta llamada y
 * deja como estaban las que ya lo estaban.
 */
static enum os_status comprometer(struct espacio *e, uint64_t addr, uint64_t size, uint32_t prot)
{
    enum os_status st = OS_OK;
    uint32_t marca = ++compromisos, k;
    uint64_t off, hecho;

    if (marca == 0)
        marca = ++compromisos;   /* 0 no marca ningún compromiso */
    for (off = 0; off < size && st == OS_OK; off += PAGINA) {
        if (mapeo_frame(&e->m, addr + off) != 0)
            continue;
        st = mapeo_pagina(&e->m, addr + off, (prot & PROT_W) != 0);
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

/* Desmapea las páginas comprometidas de la reserva i y la quita. */
static void liberar(struct espacio *e, int i)
{
    struct reserva r = e->rs.r[i];
    uint64_t off;

    for (off = 0; off < r.size; off += PAGINA)
        mapeo_quitar(&e->m, r.base + off);
    reservas_quitar(&e->rs, i);
}

static enum os_status reservar(struct espacio *e, os_vaddr_t addr, os_size_t size, os_size_t align, uint32_t prot,
                               uint32_t flags, os_vaddr_t *base)
{
    enum os_status st;
    uint64_t b = 0;

    if ((prot & ~PROT_TODOS) != 0 || prot == 0 || (flags & ~FLAGS_TODAS) != 0)
        return OS_INVALID_ARGUMENT;
    st = reservas_reservar(&e->rs, os_vaddr_v(addr), os_size_v(size), os_size_v(align), (flags & FLAG_EXACT) != 0,
                           &b);
    if (st != OS_OK)
        return st;
    if (flags & FLAG_COMMIT) {
        int i = reservas_buscar(&e->rs, b);

        st = comprometer(e, b, e->rs.r[i].size, prot);
        if (st != OS_OK) {
            liberar(e, i);
            return st;
        }
    }
    *base = os_vaddr(b);
    return OS_OK;
}

static enum os_status comprometer_rango(struct espacio *e, os_vaddr_t addr, os_size_t size, uint32_t prot)
{
    uint64_t a = os_vaddr_v(addr), n = reservas_redondear(os_size_v(size));

    if ((prot & ~PROT_TODOS) != 0 || prot == 0 || a % PAGINA != 0 || os_size_v(size) == 0 || n == 0)
        return OS_INVALID_ARGUMENT;
    if (reservas_contiene(&e->rs, a, n) < 0)
        return OS_INVALID_ADDRESS;
    return comprometer(e, a, n, prot);
}

static enum os_status liberar_base(struct espacio *e, os_vaddr_t addr)
{
    int i = reservas_buscar(&e->rs, os_vaddr_v(addr));

    if (i < 0)
        return OS_INVALID_ADDRESS;
    liberar(e, i);
    return OS_OK;
}

/* --- Servicio vm (procesos nativos) ------------------------------------------------- */

enum os_status vm_reserve(const struct gen_caller *caller, os_vaddr_t addr, os_size_t size, os_size_t align,
                          uint32_t prot, uint32_t flags, os_vaddr_t *base)
{
    struct espacio *e;

    if (caller->kind != GEN_KIND_NATIVE)
        return OS_ACCESS_DENIED;
    if ((e = espacio_propio(caller)) == NULL)
        return OS_NOT_FOUND;
    return reservar(e, addr, size, align, prot, flags, base);
}

enum os_status vm_commit(const struct gen_caller *caller, os_vaddr_t addr, os_size_t size, uint32_t prot)
{
    struct espacio *e;

    if (caller->kind != GEN_KIND_NATIVE)
        return OS_ACCESS_DENIED;
    if ((e = espacio_propio(caller)) == NULL)
        return OS_NOT_FOUND;
    return comprometer_rango(e, addr, size, prot);
}

enum os_status vm_release(const struct gen_caller *caller, os_vaddr_t addr)
{
    struct espacio *e;

    if (caller->kind != GEN_KIND_NATIVE)
        return OS_ACCESS_DENIED;
    if ((e = espacio_propio(caller)) == NULL)
        return OS_NOT_FOUND;
    return liberar_base(e, addr);
}

/* --- Servicio vmctl (la personalidad) ------------------------------------------------- */

static void destruir(struct espacio *e)
{
    if (e->m.kind == MAPEO_INVITADO)
        ventana_quitar(e->m.pid);
    mapeo_destruir(&e->m);
    e->rs.n = 0;
    e->vivo = 0;
}

enum os_status vmctl_space_create(const struct gen_caller *caller, os_procid_t proc, uint32_t kind)
{
    uint32_t i = os_procid_index(proc);
    struct espacio *e;
    enum os_status st;

    if (!es_personalidad(caller))
        return OS_ACCESS_DENIED;
    if (i == 0 || i >= GEN_MAX_TASKS || (os_procid_v(proc) >> 24 & 0xFFu) != 0 ||
        (kind != MAPEO_INVITADO && kind != MAPEO_NATIVO))
        return OS_INVALID_ARGUMENT;
#ifndef CONFIG_VTX
    if (kind == MAPEO_INVITADO)
        return OS_NOT_SUPPORTED;   /* configuración A: sin EPT */
#endif
    e = &espacios[i];
    if (e->vivo)
        return OS_ALREADY_EXISTS;
    if (kind == MAPEO_INVITADO)
        reservas_init(&e->rs, INVITADO_INI, INVITADO_FIN);
    else
        reservas_init(&e->rs, NATIVO_INI, NATIVO_FIN);
    st = mapeo_crear(&e->m, i, kind);
    if (st != OS_OK) {
        destruir(e);
        return st;
    }
    e->proc = proc;
    e->vivo = 1;
    n_espacios++;
    return OS_OK;
}

enum os_status vmctl_space_destroy(const struct gen_caller *caller, os_procid_t proc)
{
    struct espacio *e;

    if (!es_personalidad(caller))
        return OS_ACCESS_DENIED;
    if ((e = espacio_de(proc)) == NULL)
        return OS_NOT_FOUND;
    destruir(e);
    n_espacios--;
    return OS_OK;
}

enum os_status vmctl_reserve(const struct gen_caller *caller, os_procid_t proc, os_vaddr_t addr, os_size_t size,
                             os_size_t align, uint32_t prot, uint32_t flags, os_vaddr_t *base)
{
    struct espacio *e;

    if (!es_personalidad(caller))
        return OS_ACCESS_DENIED;
    if ((e = espacio_de(proc)) == NULL)
        return OS_NOT_FOUND;
    return reservar(e, addr, size, align, prot, flags, base);
}

enum os_status vmctl_commit(const struct gen_caller *caller, os_procid_t proc, os_vaddr_t addr, os_size_t size,
                            uint32_t prot)
{
    struct espacio *e;

    if (!es_personalidad(caller))
        return OS_ACCESS_DENIED;
    if ((e = espacio_de(proc)) == NULL)
        return OS_NOT_FOUND;
    return comprometer_rango(e, addr, size, prot);
}

enum os_status vmctl_release(const struct gen_caller *caller, os_procid_t proc, os_vaddr_t addr)
{
    struct espacio *e;

    if (!es_personalidad(caller))
        return OS_ACCESS_DENIED;
    if ((e = espacio_de(proc)) == NULL)
        return OS_NOT_FOUND;
    return liberar_base(e, addr);
}

enum os_status vmctl_load_map(const struct gen_caller *caller, os_procid_t proc, os_vaddr_t addr, os_size_t size,
                              os_size_t *off)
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
            return OS_INVALID_ADDRESS;   /* página reservada sin comprometer */
    }
    st = ventana_mapear(&e->m, a, n, &o);
    if (st == OS_OK)
        *off = os_size(o);
    return st;
}

enum os_status vmctl_load_unmap(const struct gen_caller *caller, os_procid_t proc)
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

enum os_status vmctl_stats(const struct gen_caller *caller, uint64_t *free_frames, uint64_t *used_frames,
                           uint32_t *spaces)
{
    if (!es_personalidad(caller))
        return OS_ACCESS_DENIED;
    *free_frames = obj_frames_libres();
    *used_frames = obj_frames_usados();
    *spaces = n_espacios;
    return OS_OK;
}

/* --- Arranque ------------------------------------------------------------------------- */

#ifdef GEN_CHECK_STATUS
/* Un estado no declarado en vm.toml o vmctl.toml es un fallo de la prueba (D-128). */
void gen_status_undeclared(uint32_t label, uint32_t status)
{
    os2sel4_puts("memoria: estado no declarado etiqueta=");
    os2sel4_put_hex(label);
    os2sel4_puts(" estado=");
    os2sel4_put_dec(status);
    os2sel4_puts("\n");
}
#endif

static const struct srv_service servicios[] = {
    { 4, gen_vm_demux },
    { 7, gen_vmctl_demux },
};

int main(void)
{
    enum os_status st = obj_init();

    if (st == OS_OK)
        st = mapeo_init();
    if (st != OS_OK) {
        os2sel4_puts("memoria: no se pudieron crear las tablas permanentes, estado ");
        os2sel4_put_dec(st);
        os2sel4_puts("\n");
    }
    gen_task_ready();
    srv_loop(servicios, sizeof servicios / sizeof servicios[0]);
}
