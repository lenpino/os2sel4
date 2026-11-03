/*
 * Host test of the release and the limits of the memory of a space (Spec SQ,
 * R6; D-240): the real mapeo.c and memory.c over the simulated backend of
 * sim/, whose model of seL4 tells which caps are mapped where and which
 * objects are back in their free list. The checks are effects on the
 * resources: after any sequence, including the ones cut short by an error
 * injected in a seL4 invocation, destroying the space leaves the same
 * mappings, copies, frames and tables as before creating it, and a
 * released object is never still mapped nor copied (obj_soltar in sim.c).
 *
 * Also the limits that UBSan alone does not exercise: the 512 frames of a
 * region, the 512 regions of the table, and the load window with a hole of
 * exactly the size asked and without any hole.
 */

#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

#include "epoch.h"
#include "gen_cspace.h"
#include "gen_proclife_demux.h"
#include "gen_vm_demux.h"
#include "gen_vmctl_demux.h"
#include "kal42_boot.h"
#include "mapeo.h"
#include "objetos.h"
#include "presupuesto.h"
#include "sim.h"

#define PAGINA 0x1000ull
#define TABLE1_BYTES 0x200000ull
#define PROT_RW 0x3u
#define FLAG_EXACT 0x1u
#define FLAG_COMMIT 0x2u
#define KIND_INVITADO 1u
#define MAPA_MEMORIA 0x0000004000000000ull   /* the one of mapeo.c */
#define EPOCA_MEMORIA (MAPA_MEMORIA + (uint64_t)GEN_MAX_TASKS * KAL42_PAGE_MAP_SIZE)
#define EPOCA_BLOQUE 0x2000u
#define NINGUNO UINT32_MAX

/* --- Resources ------------------------------------------------------------------------- */

struct recursos {
    unsigned mapeos, copias;
    uint64_t frames;
    uint32_t uso[OBJ_NTIPOS];   /* objects of every type handed out and not returned */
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

/* The resources are the ones of base: everything the case took came back. */
static void igual(const char *caso, const struct recursos *base)
{
    struct recursos r = medir();
    uint32_t t;

    if (r.mapeos != base->mapeos)
        falla("%s: %u mapeos vivos, se esperaban %u", caso, r.mapeos, base->mapeos);
    if (r.copias != base->copias)
        falla("%s: %u copias vivas en la ventana de carga, se esperaban %u", caso, r.copias, base->copias);
    if (r.frames != base->frames)
        falla("%s: %llu frames en uso, se esperaban %llu", caso, (unsigned long long)r.frames,
              (unsigned long long)base->frames);
    for (t = 1; t < OBJ_NTIPOS; t++) {
        if (r.uso[t] != base->uso[t])
            falla("%s: %u objetos del tipo %u en uso, se esperaban %u", caso, r.uso[t], t, base->uso[t]);
    }
}

static uint32_t objeto_de(seL4_CPtr cap)
{
    return (uint32_t)((cap - RANURA_OBJETOS) / 2);
}

/* --- Spaces, directly over mapeo.h ------------------------------------------------------ */

static struct mapeo_proc m;

/* Creates the space of pid as memory.c does (with the sentinel if it is a guest one). */
static enum os_status crear(uint32_t pid, uint32_t kind)
{
    enum os_status st;

    pres_espacio_nuevo(pid);
    memset(&m, 0, sizeof m);
    if ((st = mapeo_crear(&m, pid, kind)) != OS_OK)
        return st;
    return kind == MAPEO_INVITADO ? mapeo_centinela(&m) : OS_OK;
}

/* As memory.c: the load window first, then the space. */
static void destruir(void)
{
    if (m.kind == MAPEO_INVITADO)
        ventana_quitar(m.pid);
    mapeo_destruir(&m);
}

/* Commits n pages of p from vaddr; returns the status of the first that fails. */
static enum os_status paginas_en(struct mapeo_proc *p, uint64_t vaddr, uint32_t n, int interna)
{
    enum os_status st = OS_OK;
    uint32_t i;

    for (i = 0; i < n && st == OS_OK; i++)
        st = mapeo_pagina(p, vaddr + i * PAGINA, 1, interna);
    return st;
}

static enum os_status paginas(uint64_t vaddr, uint32_t n, int interna)
{
    return paginas_en(&m, vaddr, n, interna);
}

/* Cap of the guest frame at gpa, or 0 if the EPT has none. */
static seL4_CPtr en_guest(uint64_t gpa)
{
    return sim_mapeado_en(GEN_SLOT_GUEST_SPACE(m.pid), gpa);
}

static seL4_CPtr en_ventana_host(uint64_t gpa)
{
    return sim_mapeado_en(GEN_SLOT_PROC_VSPACE(m.pid), KAL42_GUEST_WINDOW + gpa);
}

/* A committed guest page: the same frame in the EPT and in the host window (cap and cap + 1), the one of mapeo_frame. */
static void revisar_pagina(const char *caso, uint64_t gpa)
{
    seL4_CPtr c = en_guest(gpa);

    if (c == 0) {
        falla("%s: la página 0x%llx no está en la EPT", caso, (unsigned long long)gpa);
        return;
    }
    if (en_ventana_host(gpa) != c + 1)
        falla("%s: la página 0x%llx no está en la ventana del host", caso, (unsigned long long)gpa);
    if (mapeo_frame(&m, gpa) != objeto_de(c))
        falla("%s: mapeo_frame no es el frame de la EPT en 0x%llx", caso, (unsigned long long)gpa);
}

/* A page that is not mapped anywhere (neither the EPT nor the host window). */
static void revisar_sin_pagina(const char *caso, uint64_t gpa)
{
    if (en_guest(gpa) != 0 || en_ventana_host(gpa) != 0 || mapeo_frame(&m, gpa) != 0)
        falla("%s: la página 0x%llx sigue mapeada o registrada", caso, (unsigned long long)gpa);
}

/* The 64 frames of the page map and the 2 of the epochs of a guest space, in memory and in the task. */
static void revisar_mapa_y_epocas(const char *caso)
{
    uint64_t mem = MAPA_MEMORIA + (uint64_t)m.pid * KAL42_PAGE_MAP_SIZE, ep = EPOCA_MEMORIA + (uint64_t)m.pid * EPOCA_BLOQUE;
    uint32_t i;

    for (i = 0; i < MAPEO_MAPA_FRAMES; i++) {
        seL4_CPtr c = sim_mapeado_en(GEN_SLOT_VSPACE, mem + i * PAGINA);

        if (c == 0 || sim_mapeado_en(GEN_SLOT_PROC_VSPACE(m.pid), KAL42_PAGE_MAP + i * PAGINA) != c + 1)
            falla("%s: la página %u del mapa de páginas no está en memoria y en la tarea", caso, i);
    }
    for (i = 0; i < MAPEO_EPOCA_FRAMES; i++) {
        seL4_CPtr c = sim_mapeado_en(GEN_SLOT_VSPACE, ep + i * PAGINA);

        if (c == 0 || sim_mapeado_en(GEN_SLOT_PROC_VSPACE(m.pid), KAL42_EPOCH_GLOBAL + i * PAGINA) != c + 1)
            falla("%s: la página %u de las épocas no está en memoria y en la tarea", caso, i);
    }
    if (sim_mapeado_en(GEN_SLOT_GUEST_SPACE(m.pid), MAPEO_CENTINELA) == 0)
        falla("%s: el centinela no está en la EPT", caso);
}

/* --- Cases ---------------------------------------------------------------------------- */

/*
 * The permanent tables of mapeo_init are exactly the ones of the memory VSpace (mapeo.c:203): the level 2 table of
 * the page maps, one level 1 table per 2 MB of them, in their addresses, and the one of the epochs right after.
 * A loop that went one table too far would map a second table at the address of the epochs.
 */
static void tablas_permanentes(void)
{
    const unsigned n = (unsigned)((GEN_MAX_TASKS * KAL42_PAGE_MAP_SIZE + TABLE1_BYTES - 1) / TABLE1_BYTES);
    unsigned i;

    if (sim_mapeos_vivos() != mapeo_tablas_permanentes() || mapeo_tablas_permanentes() != 1 + n + 1)
        falla("mapeo_init mapeó %u tablas y mapeo_tablas_permanentes dice %u (se esperaban %u)", sim_mapeos_vivos(),
              mapeo_tablas_permanentes(), 1 + n + 1);
    if (sim_tablas_en(OBJ_HOST_TABLE_2, GEN_SLOT_VSPACE, MAPA_MEMORIA) != 1)
        falla("mapeo_init no mapeó la tabla de nivel 2 del mapa de páginas, una sola vez");
    for (i = 0; i < n; i++) {
        if (sim_tablas_en(OBJ_HOST_TABLE_1, GEN_SLOT_VSPACE, MAPA_MEMORIA + (uint64_t)i * TABLE1_BYTES) != 1)
            falla("mapeo_init no mapeó exactamente una tabla de nivel 1 del mapa en el bloque %u", i);
    }
    if (EPOCA_MEMORIA != MAPA_MEMORIA + (uint64_t)n * TABLE1_BYTES)
        falla("las épocas no empiezan justo después de las tablas del mapa");
    if (sim_tablas_en(OBJ_HOST_TABLE_1, GEN_SLOT_VSPACE, EPOCA_MEMORIA) != 1)
        falla("mapeo_init no mapeó exactamente una tabla de nivel 1 de las épocas");
}

/*
 * A guest space with pages in two regions of the first GB, one in the second GB, an internal one and the load
 * window, with frames pending, retired and reclaimed (D-213), is destroyed: all comes back.
 */
static void destruccion_invitado(const struct recursos *base)
{
    uint64_t off = 0;
    seL4_CPtr c11, c12;
    uint32_t k11;
    struct epoch_global *g;
    struct epoch_slots *ranuras;
    uint32_t i;

    exigir("invitado: crear", crear(30, MAPEO_INVITADO), OS_OK);
    revisar_mapa_y_epocas("invitado: crear");
    exigir("invitado: páginas", paginas(0x10000, 3, 0), OS_OK);
    exigir("invitado: dos regiones", paginas(0x1FF000, 2, 0), OS_OK);
    exigir("invitado: segundo GB", paginas(0x40001000ull, 1, 0), OS_OK);
    exigir("invitado: interna", paginas(0xF4004000u, 1, 1), OS_OK);
    for (i = 0; i < 3; i++)
        revisar_pagina("invitado: región 0", 0x10000 + i * PAGINA);
    revisar_pagina("invitado: región 0 al final", 0x1FF000);
    revisar_pagina("invitado: región 1", 0x200000);
    revisar_pagina("invitado: segundo GB", 0x40001000ull);
    revisar_pagina("invitado: interna", 0xF4004000u);
    exigir("invitado: ventana", ventana_mapear(&m, 0x10000, 0x3000, &off), OS_OK);
    for (i = 0; i < 3; i++) {
        uint64_t pag = off / PAGINA + i;

        if (sim_mapeado_en(GEN_SLOT_PERSONALITY_VSPACE, KAL42_LOAD_WINDOW + pag * PAGINA) != RANURA_VENTANA + pag)
            falla("invitado: la página %u de la ventana de carga no está mapeada", i);
    }
    if (sim_copias_vivas() != base->copias + 3)
        falla("invitado: %u copias en la ventana de carga, se esperaban 3", sim_copias_vivas() - base->copias);

    /* One frame retired and reclaimed by (E); another pending when the space is destroyed. */
    c11 = en_guest(0x11000);
    c12 = en_guest(0x12000);
    k11 = objeto_de(c11);
    g = (struct epoch_global *)(EPOCA_MEMORIA + (uint64_t)m.pid * EPOCA_BLOQUE);
    ranuras = (struct epoch_slots *)(EPOCA_MEMORIA + (uint64_t)m.pid * EPOCA_BLOQUE + PAGINA);
    epoch_enter(g, ranuras, 0);   /* a monitor of the space enters before the unmap: (E) fails until it leaves */
    mapeo_quitar(&m, 0x11000);
    if (en_guest(0x11000) != 0 || mapeo_frame(&m, 0x11000) != 0)
        falla("invitado: el frame quitado sigue en la EPT o registrado");
    mapeo_invalidar(&m);
    if (sim_mapeado(c11) || !sim_mapeado(c11 + 1))
        falla("invitado: el frame retirado no sale de la EPT y sigue en la ventana del host");
    if (mapeo_recuperar(&m) != 0 || sim_en_lista(k11))
        falla("invitado: se recuperó un frame con (E) falsa");
    epoch_exit(ranuras, 0);
    if (mapeo_recuperar(&m) != 1 || !sim_en_lista(k11))
        falla("invitado: no se recuperó el frame con (E) verdadera");
    if (sim_mapeado(c11 + 1) || sim_copias_vivas() != base->copias + 2)
        falla("invitado: el frame recuperado sigue en la ventana del host o con su copia (%u copias)",
              sim_copias_vivas() - base->copias);
    mapeo_quitar(&m, 0x12000);   /* pending: out of the EPT, no t yet */
    if (sim_mapeado(c12) || !sim_mapeado(c12 + 1))
        falla("invitado: el frame pendiente no sale de la EPT y sigue en la ventana del host");
    destruir();
    igual("invitado: destruir", base);
}

/* The same for a native space: a frame unmapped goes straight back. */
static void destruccion_nativo(const struct recursos *base)
{
    seL4_CPtr c;

    exigir("nativo: crear", crear(31, MAPEO_NATIVO), OS_OK);
    exigir("nativo: páginas", paginas(MAPEO_NATIVO_BASE + 0x10000, 2, 0), OS_OK);
    exigir("nativo: otro GB", paginas(MAPEO_NATIVO_BASE + 0x40000000ull, 1, 0), OS_OK);
    c = sim_mapeado_en(GEN_SLOT_PROC_VSPACE(31), MAPEO_NATIVO_BASE + 0x10000);
    if (c == 0)
        falla("nativo: la página no está en el VSpace de la tarea");
    mapeo_quitar(&m, MAPEO_NATIVO_BASE + 0x10000);
    if (sim_mapeado(c) || !sim_en_lista(objeto_de(c)))
        falla("nativo: el frame quitado sigue mapeado o no volvió a su lista");
    destruir();
    igual("nativo: destruir", base);
}

/* An error in any seL4 invocation of the creation: what was built comes back (D-84, mapeo_destruir). */
static void creacion_con_error(const struct recursos *base)
{
    static const enum sim_op OPS[] = { SIM_TABLA, SIM_MAPA_INVITADO, SIM_MAPA_HOST };
    static const seL4_Error ERRORES[] = { seL4_InvalidArgument, seL4_NotEnoughMemory };
    unsigned o, e, d, vistos;

    sim_errores_esperados = 1;
    for (o = 0; o < sizeof OPS / sizeof OPS[0]; o++) {
        for (e = 0; e < sizeof ERRORES / sizeof ERRORES[0]; e++) {
            for (d = 0;; d++) {
                enum os_status st;
                char caso[64];

                snprintf(caso, sizeof caso, "creación con error op=%u err=%u tras %u", o, e, d);
                vistos = sim_errores_vistos;
                sim_inyectar(OPS[o], d, ERRORES[e]);
                st = crear(32, MAPEO_INVITADO);
                sim_inyectar_limpiar();
                if (st == OS_OK) {
                    destruir();
                    igual(caso, base);
                    break;
                }
                if (st != (ERRORES[e] == seL4_NotEnoughMemory ? OS_NO_MEMORY : OS_INTERNAL))
                    falla("%s: estado %d", caso, st);
                if (ERRORES[e] == seL4_InvalidArgument && sim_errores_vistos - vistos != 1)
                    falla("%s: %u errores informados en COM2, se esperaba 1", caso, sim_errores_vistos - vistos);
                destruir();
                igual(caso, base);
                if (d > 300) {
                    falla("%s: la creación nunca terminó", caso);
                    break;
                }
            }
        }
    }
    sim_errores_esperados = 0;
}

/* An error mapping a page: neither the page nor its frame stay (the guest side is unmapped when the host side fails). */
static void pagina_con_error(const struct recursos *base, uint32_t kind)
{
    static const enum sim_op OPS[] = { SIM_TABLA, SIM_MAPA_INVITADO, SIM_MAPA_HOST };
    const uint64_t ini = kind == MAPEO_INVITADO ? 0x1FF000 : MAPEO_NATIVO_BASE + 0x1FF000;
    unsigned o, d;

    sim_errores_esperados = 1;
    for (o = 0; o < sizeof OPS / sizeof OPS[0]; o++) {
        if (kind == MAPEO_NATIVO && OPS[o] == SIM_MAPA_INVITADO)
            continue;
        for (d = 0; d < 40; d++) {
            enum os_status st;
            uint32_t i;
            char caso[64];

            snprintf(caso, sizeof caso, "página con error kind=%u op=%u tras %u", kind, o, d);
            exigir(caso, crear(33, kind), OS_OK);
            sim_inyectar(OPS[o], d, seL4_InvalidArgument);
            st = OS_OK;
            for (i = 0; i < 3 && st == OS_OK; i++)
                st = mapeo_pagina(&m, ini + i * 0x1000 + (i == 2 ? 0x40000000ull : 0), 1, 0);
            sim_inyectar_limpiar();
            if (st != OS_OK) {
                uint64_t fallida = ini + (i - 1) * 0x1000 + (i - 1 == 2 ? 0x40000000ull : 0);

                if (st != OS_INTERNAL)
                    falla("%s: estado %d", caso, st);
                if (mapeo_frame(&m, fallida) != 0 ||
                    (kind == MAPEO_INVITADO && (en_guest(fallida) != 0 || en_ventana_host(fallida) != 0)))
                    falla("%s: la página fallida quedó registrada o mapeada", caso);
                /* The same page maps afterwards: nothing of the failed one was left behind. */
                exigir(caso, mapeo_pagina(&m, fallida, 1, 0), OS_OK);
            }
            destruir();
            igual(caso, base);
        }
    }
    sim_errores_esperados = 0;
}

/* A region with its 512 frames, and the 512 regions of the table (mapeo.c MAX_REGIONES), one of them the sentinel's. */
static void limites_de_regiones(const struct recursos *base)
{
    uint32_t i;
    enum os_status st = OS_OK;

    exigir("región llena: crear", crear(34, MAPEO_INVITADO), OS_OK);
    exigir("región llena: 512 frames", paginas(0x400000, 512, 0), OS_OK);
    revisar_pagina("región llena: primera", 0x400000);
    revisar_pagina("región llena: última", 0x400000 + 511 * PAGINA);
    destruir();
    igual("región llena: destruir", base);

    for (i = 0; i < 2; i++) {
        uint32_t j;
        char caso[48];

        snprintf(caso, sizeof caso, "512 regiones, vuelta %u", i);
        exigir(caso, crear(35, MAPEO_INVITADO), OS_OK);
        /* The sentinel takes one region of the 512: 511 are left for pages. */
        for (j = 0; j < 511 && st == OS_OK; j++)
            st = mapeo_pagina(&m, 0x400000 + (uint64_t)j * TABLE1_BYTES, 1, 0);
        exigir(caso, st, OS_OK);
        exigir("la región 512", mapeo_pagina(&m, 0x400000 + 511 * TABLE1_BYTES, 1, 0), OS_QUOTA_EXCEEDED);
        revisar_sin_pagina("la región 512", 0x400000 + 511 * TABLE1_BYTES);
        revisar_pagina("la región 511", 0x400000 + 510 * TABLE1_BYTES);
        destruir();
        igual(caso, base);   /* the second turn fails if a region did not come back to the table */
        st = OS_OK;
    }
}

/* --- The load window -------------------------------------------------------------------- */

#define ESPACIOS_V 6
static struct mapeo_proc ev[ESPACIOS_V];

/* Space i of the window cases: its pid is 40 + i, with n committed pages from 0x100000. */
static void espacio_v(unsigned i, uint32_t n)
{
    pres_espacio_nuevo(40 + i);
    memset(&ev[i], 0, sizeof ev[i]);
    exigir("ventana: crear", mapeo_crear(&ev[i], 40 + i, MAPEO_INVITADO), OS_OK);
    exigir("ventana: centinela", mapeo_centinela(&ev[i]), OS_OK);
    exigir("ventana: páginas", paginas_en(&ev[i], 0x100000, n, 0), OS_OK);
}

static void destruir_v(unsigned i)
{
    ventana_quitar(40 + i);
    mapeo_destruir(&ev[i]);
}

static uint64_t cargar(unsigned i, uint32_t n)
{
    uint64_t off = ~0ull;

    exigir("ventana: cargar", ventana_mapear(&ev[i], 0x100000, n * PAGINA, &off), OS_OK);
    return off;
}

/* Holes of the window: first fit, a hole of exactly the size asked is taken and one that is smaller is not. */
static void ventana_huecos(const struct recursos *base)
{
    uint64_t a, b, c, off = 0;
    unsigned copias = base->copias, i;

    espacio_v(0, 2);
    espacio_v(1, 3);
    espacio_v(2, 2);
    espacio_v(3, 4);
    espacio_v(4, 3);
    espacio_v(5, 2);
    a = cargar(0, 2);
    b = cargar(1, 3);
    c = cargar(2, 2);
    if (b != a + 2 * PAGINA || c != b + 3 * PAGINA)
        falla("ventana: las cargas no son contiguas (0x%llx, 0x%llx, 0x%llx)", (unsigned long long)a,
              (unsigned long long)b, (unsigned long long)c);
    if (sim_copias_vivas() != copias + 7)
        falla("ventana: %u copias, se esperaban 7", sim_copias_vivas() - copias);
    ventana_quitar(41);   /* a hole of 3 pages between a and c */
    if (sim_copias_vivas() != copias + 4 || sim_mapeado_en(GEN_SLOT_PERSONALITY_VSPACE, KAL42_LOAD_WINDOW + b) != 0)
        falla("ventana: quitar no deshizo las copias ni los mapeos de la tarea");
    /* 4 pages do not fit in the hole of 3: after c. */
    if (cargar(3, 4) != c + 2 * PAGINA)
        falla("ventana: 4 páginas no deberían caber en un hueco de 3");
    /* 3 pages fit exactly. */
    if (cargar(4, 3) != b)
        falla("ventana: 3 páginas deberían ir en el hueco de 3");
    /* The hole is full: 2 pages go after the 4 that are loaded. */
    if (cargar(5, 2) != c + 6 * PAGINA)
        falla("ventana: no hay hueco, deberían ir al final de lo cargado");
    exigir("ventana: tamaño 0", ventana_mapear(&ev[0], 0x100000, 0, &off), OS_QUOTA_EXCEEDED);
    exigir("ventana: más que la ventana",
           ventana_mapear(&ev[0], 0x100000, ((uint64_t)VENTANA_PAGINAS + 1) * PAGINA, &off), OS_QUOTA_EXCEEDED);
    for (i = 0; i < ESPACIOS_V; i++)
        destruir_v(i);
    igual("ventana: huecos", base);
}

/* The load fails halfway: the pages loaded so far are unloaded and the window is as before. */
static void ventana_con_error(const struct recursos *base)
{
    uint64_t off = ~0ull, antes;
    unsigned p;

    espacio_v(0, 2);
    espacio_v(1, 5);
    antes = cargar(1, 5);
    ventana_quitar(41);
    sim_errores_esperados = 1;
    sim_inyectar(SIM_COPIA, 2, seL4_InvalidArgument);   /* the third copy fails */
    exigir("ventana: copia con error", ventana_mapear(&ev[1], 0x100000, 5 * PAGINA, &off), OS_INTERNAL);
    sim_inyectar_limpiar();
    if (sim_copias_vivas() != base->copias)
        falla("ventana: tras el error quedan %u copias", sim_copias_vivas() - base->copias);
    sim_inyectar(SIM_MAPA_HOST, 1, seL4_NotEnoughMemory);   /* the second page map fails: its copy goes too */
    exigir("ventana: mapeo con error", ventana_mapear(&ev[1], 0x100000, 5 * PAGINA, &off), OS_NO_MEMORY);
    sim_inyectar_limpiar();
    sim_errores_esperados = 0;
    if (sim_copias_vivas() != base->copias)
        falla("ventana: tras el error del mapeo quedan %u copias", sim_copias_vivas() - base->copias);
    for (p = 0; p < 8; p++) {
        if (sim_mapeado(RANURA_VENTANA + p) != 0)
            falla("ventana: la página %u de la ventana sigue mapeada tras el error", p);
    }
    if (cargar(1, 5) != antes)
        falla("ventana: tras el error, la carga no vuelve al mismo hueco (los dueños de las páginas no se liberaron)");
    ventana_quitar(41);
    /* A page that is not committed: the two before it are unloaded. */
    exigir("ventana: página sin comprometer", ventana_mapear(&ev[0], 0x100000, 3 * PAGINA, &off), OS_INVALID_ADDRESS);
    if (sim_copias_vivas() != base->copias)
        falla("ventana: tras la página sin comprometer quedan %u copias", sim_copias_vivas() - base->copias);
    if (cargar(0, 2) != antes)
        falla("ventana: tras la página sin comprometer, la carga no vuelve al mismo hueco");
    destruir_v(0);
    destruir_v(1);
    igual("ventana: errores", base);
}

/* The whole window loaded: there is no hole, and the search ends with the last page (mapeo.c:634). */
static void ventana_llena(struct recursos *base)
{
    /* The 128 level 1 tables of the window are permanent once created: 127 more than the warm-up made. */
    struct recursos esperado = *base;

    uint64_t off = ~0ull;

    espacio_v(0, 1);
    espacio_v(1, 0);
    exigir("ventana llena: páginas", paginas_en(&ev[1], 0x10000000ull, VENTANA_PAGINAS, 0), OS_OK);
    exigir("ventana llena: carga", ventana_mapear(&ev[1], 0x10000000ull, (uint64_t)VENTANA_PAGINAS * PAGINA, &off),
           OS_OK);
    if (off != 0)
        falla("ventana llena: la carga empezó en 0x%llx", (unsigned long long)off);
    exigir("ventana llena: sin hueco", ventana_mapear(&ev[0], 0x100000, PAGINA, &off), OS_QUOTA_EXCEEDED);
    if (sim_copias_vivas() != base->copias + VENTANA_PAGINAS)
        falla("ventana llena: %u copias, se esperaban %u", sim_copias_vivas() - base->copias, VENTANA_PAGINAS);
    destruir_v(0);
    destruir_v(1);
    esperado.mapeos += VENTANA_PAGINAS / 512 - 1;
    esperado.uso[OBJ_HOST_TABLE_1] += VENTANA_PAGINAS / 512 - 1;
    igual("ventana llena", &esperado);
    *base = esperado;
}

/* --- memory.c: reclamation before an operation ------------------------------------------- */

static unsigned desmapeos_de(unsigned desde, seL4_CPtr cap)
{
    unsigned i, n = 0;

    for (i = desde; i < n_eventos; i++)
        n += eventos[i].tipo == EV_DESMAPA && eventos[i].cap == cap;
    return n;
}

/*
 * A frame released is RETIRED (D-213) and the next operation reclaims it before doing its own work, with no need
 * for the pool to run out: memory.c calls recuperar_todo first. And proclife.exit gives everything back.
 */
static void recuperacion_antes_de_operar(const struct recursos *base)
{
    const os_procid_t proc = os_procid_make(1, 0);
    os_vaddr_t b = os_vaddr(0), c = os_vaddr(0);
    seL4_CPtr cap;
    unsigned desde;

    exigir("memory: space_create", kal42_ipc_vmctl_space_create(&PERSONALIDAD, proc, KIND_INVITADO), OS_OK);
    exigir("memory: reserve sin comprometer", kal42_ipc_vmctl_reserve(&PERSONALIDAD, proc, os_vaddr(0x20000),
                                                                       os_size(0x1000), os_size(0x1000), PROT_RW,
                                                                       FLAG_EXACT, &c),
           OS_OK);
    exigir("memory: reserve", kal42_ipc_vmctl_reserve(&PERSONALIDAD, proc, os_vaddr(0x10000), os_size(0x2000),
                                                       os_size(0x1000), PROT_RW, FLAG_EXACT | FLAG_COMMIT, &b),
           OS_OK);
    cap = sim_mapeado_en(GEN_SLOT_GUEST_SPACE(1), 0x10000);
    if (cap == 0) {
        falla("memory: la página comprometida no está en la EPT");
        return;
    }
    exigir("memory: release", kal42_ipc_vmctl_release(&PERSONALIDAD, proc, b, 0), OS_OK);
    if (sim_en_lista(objeto_de(cap)) || !sim_mapeado(cap + 1))
        falla("memory: un frame liberado debe quedar retirado, en la ventana del host, hasta que (E) valga");
    desde = n_eventos;
    exigir("memory: commit", kal42_ipc_vmctl_commit(&PERSONALIDAD, proc, c, os_size(0x1000), PROT_RW, 0), OS_OK);
    if (desmapeos_de(desde, cap + 1) == 0)
        falla("memory: commit no recuperó antes de operar el frame retirado");
    exigir("memory: proclife.exit", kal42_ipc_proclife_exit(&PROC, proc), OS_OK);
    igual("memory: proclife.exit", base);
    exigir("memory: proclife.exit repetido", kal42_ipc_proclife_exit(&PROC, proc), OS_OK);
}

/* --- Main ----------------------------------------------------------------------------- */

int main(void)
{
    /* Generous quota: the window case commits the 65536 pages of the whole load window in one space. */
    const struct pres_politica pol = { { 12, 0, UINT64_MAX }, { 80, 0, UINT64_MAX }, { 12, 0, UINT64_MAX } };
    void *mapa = mmap((void *)MAPA_MEMORIA, (size_t)GEN_MAX_TASKS * (KAL42_PAGE_MAP_SIZE + EPOCA_BLOQUE), PROT_READ | PROT_WRITE,
                      MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    struct recursos base;

    if (mapa != (void *)MAPA_MEMORIA) {
        perror("test_liberacion: mmap del mapa de páginas");
        return 2;
    }
    exigir("obj_init", obj_init(), OS_OK);
    exigir("pres_init_con", pres_init_con(&pol), OS_OK);
    exigir("mapeo_init", mapeo_init(), OS_OK);
    tablas_permanentes();
    /* Warm-up: the tables of the load window are permanent once created. */
    espacio_v(0, 1);
    cargar(0, 1);
    destruir_v(0);
    base = medir();
    destruccion_invitado(&base);
    destruccion_nativo(&base);
    creacion_con_error(&base);
    pagina_con_error(&base, MAPEO_INVITADO);
    pagina_con_error(&base, MAPEO_NATIVO);
    limites_de_regiones(&base);
    ventana_huecos(&base);
    ventana_con_error(&base);
    ventana_llena(&base);   /* the last of the window cases: it changes the base */
    recuperacion_antes_de_operar(&base);
    if (fallos != 0) {
        fprintf(stderr, "test_liberacion: %d fallos\n", fallos);
        return 1;
    }
    printf("test_liberacion: liberación, errores inyectados y límites de regiones y de la ventana, OK\n");
    return 0;
}
