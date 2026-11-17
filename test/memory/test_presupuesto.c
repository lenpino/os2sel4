/*
 * Host test of the budgets of the memory server (Spec S10, R4; D-211): the
 * real memory.c, mapeo.c, presupuesto.c and reservas.c over the simulated
 * backend of sim/. Every scenario runs in its own child process, so that it
 * starts with fresh budgets.
 *
 * - minimo: after the startup, one guest space with the internal regions of
 *   thread 1 (lib/os2exec/internas.h) and one page in the load window, the
 *   critical reserve in use is exactly pres_minimo(). If infrastructure is
 *   added without the minimum going up, this scenario fails. Since Spec S10
 *   (R7) it then reserves the internal regions of the other TCB indexes, as
 *   DosCreateThread does (os2exec_crear_hilo): every thread adds exactly its
 *   frames of internas.h (5) and no table, so the minimum, which is the
 *   infrastructure of a process with one thread (D-211, d), does not change.
 * - cuentas: the sum of the accounts of the spaces plus the global
 *   infrastructure equals the totals of vmctl.stats.
 * - calculo: effective values, the floor of the minimum and what does not fit.
 * - cuota, ranuras, resto, critica, capacidad: every cause of NO_MEMORY, the
 *   one of the quota and the one of the slots told apart by last_failure.
 * - centinela: with the quota of a space exhausted, a new process still gets
 *   its sentinel; and a critical reserve one object short fails exactly at the
 *   sentinel, with the COM2 warning.
 * - retenidas: the tables retained after a space destruction keep counting
 *   against the critical reserve, and a new space reuses them without charge.
 * - epocas (R5b, D-213): retirement with t after the increment, the frame
 *   RETIRED while a slot holds an older epoch, reclamation afterwards.
 */

#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#include "gen_cspace.h"
#include "gen_proclife_demux.h"
#include "gen_vm_demux.h"
#include "gen_vmctl_demux.h"
#include "epoch.h"
#include "internas.h"
#include "kal42_boot.h"
#include "mapeo.h"
#include "objetos.h"
#include "presupuesto.h"
#include "sim.h"

#define PAGINA 0x1000u
#define PROT_R 0x1u
#define PROT_RW 0x3u
#define FLAG_EXACT 0x1u
#define FLAG_COMMIT 0x2u
#define FLAG_INTERNAL 0x4u
#define KIND_INVITADO 1u
#define KIND_NATIVO 2u
#define MAPA_MEMORIA 0x0000004000000000ull   /* the one of mapeo.c */
#define SIN_TOPE 0xFFFFFFFFFFFFFFFFull
#define USUARIO 0x10000000u                  /* user commits, far from everything else */

static const struct pres_politica PRODUCCION = {
    { GEN_POLICY_CRITICAL_PERCENT, GEN_POLICY_CRITICAL_MIN, GEN_POLICY_CRITICAL_MAX },
    { GEN_POLICY_QUOTA_PERCENT, GEN_POLICY_QUOTA_MIN, GEN_POLICY_QUOTA_MAX },
    { GEN_POLICY_SLOTS_PERCENT, GEN_POLICY_SLOTS_MIN, GEN_POLICY_SLOTS_MAX },
};

/* Startup of memory with policy pol: obj_init, pres_init_con and mapeo_init. */
static void arrancar(const struct pres_politica *pol)
{
    exigir("obj_init", obj_init(), OS_OK);
    exigir("pres_init_con", pres_init_con(pol), OS_OK);
    exigir("mapeo_init", mapeo_init(), OS_OK);
}

static os_procid_t invitado(uint32_t pid)
{
    return os_procid_make(pid, 0);
}

static enum os_status crear(uint32_t pid)
{
    return kal42_ipc_vmctl_space_create(&PERSONALIDAD, invitado(pid), KIND_INVITADO);
}

/* The internal regions of thread tid, as os2exec_reservar_hilo. */
static enum os_status internas(uint32_t pid, uint32_t tid)
{
    enum os_status st = OS_OK;
    os_vaddr_t b = os_vaddr(0);

#define INTERNA(base, paso, tam, prot, nombre)                                                                   \
    if (st == OS_OK)                                                                                             \
        st = kal42_ipc_vmctl_reserve(&PERSONALIDAD, invitado(pid), os_vaddr((base) + tid * (paso)), os_size(tam), \
                                     os_size(PAGINA), prot, FLAG_INTERNAL | FLAG_EXACT | FLAG_COMMIT, &b);
    OS2EXEC_INTERNAS(INTERNA)
#undef INTERNA
    return st;
}

/* One user page committed at dir (reservation with COMMIT). */
static enum os_status pagina(uint32_t pid, uint32_t dir)
{
    os_vaddr_t b = os_vaddr(0);

    return kal42_ipc_vmctl_reserve(&PERSONALIDAD, invitado(pid), os_vaddr(dir), os_size(PAGINA), os_size(PAGINA),
                                   PROT_RW, FLAG_EXACT | FLAG_COMMIT, &b);
}

static uint32_t causa(uint32_t pid)
{
    uint32_t u = 0, i = 0, t = 0, c = 0, r = 0, q = 0;

    exigir("space_stats", kal42_ipc_vmctl_space_stats(&PERSONALIDAD, invitado(pid), &u, &i, &t, &c, &r, &q), OS_OK);
    return c;
}

/* --- Scenarios ---------------------------------------------------------------------------- */

/* Frames of the internal regions of one thread (internas.h). */
#define INTERNA_FRAMES(base, paso, tam, prot, nombre) +((tam) / PAGINA)
#define FRAMES_HILO (0 OS2EXEC_INTERNAS(INTERNA_FRAMES))

static void minimo(void)
{
    os_size_t off = os_size(0);
    uint32_t tid;

    arrancar(&PRODUCCION);
    exigir("space_create", crear(1), OS_OK);
    exigir("internas del hilo 1", internas(1, 1), OS_OK);
    /* Spec H6b, R3: the LDT region of the process and its page 0, as lib/os2exec reserves them. */
    {
        os_vaddr_t b = os_vaddr(0);

        exigir("reserva de la LDT", kal42_ipc_vmctl_reserve(&PERSONALIDAD, invitado(1), os_vaddr(OS2EXEC_LDT_BASE),
                                                            os_size(OS2EXEC_LDT_TAM), os_size(PAGINA), PROT_R,
                                                            FLAG_INTERNAL | FLAG_EXACT, &b),
               OS_OK);
        exigir("página 0 de la LDT", kal42_ipc_vmctl_commit(&PERSONALIDAD, invitado(1), os_vaddr(OS2EXEC_LDT_BASE),
                                                            os_size(PAGINA), PROT_R, FLAG_INTERNAL),
               OS_OK);
    }
    /* Spec S11 (D-221): the tables of the transfer window of thread 1. */
    {
        uint32_t creada = 0;

        exigir("window_create del hilo 1", kal42_ipc_vmctl_window_create(&PERSONALIDAD, invitado(1), 1, &creada), OS_OK);
    }
    exigir("load_map", kal42_ipc_vmctl_load_map(&PERSONALIDAD, invitado(1), os_vaddr(OS2EXEC_GDT(1)),
                                                os_size(PAGINA), &off),
           OS_OK);
    exigir("load_unmap", kal42_ipc_vmctl_load_unmap(&PERSONALIDAD, invitado(1)), OS_OK);
    if (pres_critica_usada() != pres_minimo())
        falla("minimo: reserva crítica en uso %llu, pres_minimo() %llu (¿infraestructura nueva sin subir el mínimo?)",
              (unsigned long long)pres_critica_usada(), (unsigned long long)pres_minimo());
    /* The threads of DosCreateThread: TCB indexes 2 to max_threads - 1, same tables as thread 1. */
    for (tid = 2; tid < GEN_MAX_THREADS; tid++) {
        exigir("internas de un hilo nuevo", internas(1, tid), OS_OK);
        if (pres_critica_usada() != pres_minimo() + (tid - 1) * FRAMES_HILO)
            falla("minimo: el hilo %u usa %llu objetos de la reserva crítica en total, se esperaban %llu", tid,
                  (unsigned long long)(pres_critica_usada() - pres_minimo()),
                  (unsigned long long)((tid - 1) * FRAMES_HILO));
    }
}

/* Sum of the accounts of the live spaces and of the global infrastructure against vmctl.stats. */
static void comparar_totales(const char *caso, const uint32_t *pids, unsigned n)
{
    uint64_t libres = 0, usados = 0, frames = 0, tablas = 0, activas = 0;
    uint8_t t[60];
    uint32_t espacios = 0, largo = 0, i;

    exigir("stats", kal42_ipc_vmctl_stats(&PERSONALIDAD, &libres, &usados, &espacios, t, sizeof t, &largo), OS_OK);
    for (i = 0; i < n; i++) {
        const struct pres_cuenta *c = pres_cuenta(pids[i]);

        frames += c->usuario + c->interno;
        tablas += c->tablas;
    }
    frames += pres_cuenta(0)->usuario + pres_cuenta(0)->interno;
    tablas += pres_cuenta(0)->tablas;
    for (i = 0; i < largo; i += 12)
        activas += (uint32_t)t[i] | (uint32_t)t[i + 1] << 8 | (uint32_t)t[i + 2] << 16 | (uint32_t)t[i + 3] << 24;
    if (frames != usados)
        falla("%s: frames por espacio y globales %llu, used_frames %llu", caso, (unsigned long long)frames,
              (unsigned long long)usados);
    if (tablas != activas)
        falla("%s: tablas por espacio y globales %llu, activas %llu", caso, (unsigned long long)tablas,
              (unsigned long long)activas);
}

static void cuentas(void)
{
    const struct gen_caller nativo = { GEN_KIND_NATIVE, 3, 1 };
    static const uint32_t pids[] = { 1, 2, 3 };
    os_vaddr_t b = os_vaddr(0);
    uint32_t i;

    arrancar(&PRODUCCION);
    comparar_totales("arranque", pids, 0);
    exigir("space_create 1", crear(1), OS_OK);
    exigir("space_create 2", crear(2), OS_OK);
    exigir("space_create nativo", kal42_ipc_vmctl_space_create(&PERSONALIDAD, invitado(3), KIND_NATIVO), OS_OK);
    exigir("internas 1", internas(1, 1), OS_OK);
    exigir("internas 1, hilo 2", internas(1, 2), OS_OK);
    exigir("internas 2", internas(2, 1), OS_OK);
    for (i = 0; i < 6; i++)
        exigir("página de usuario", pagina(1 + i % 2, USUARIO + i * 0x200000u), OS_OK);
    exigir("vm.reserve", kal42_ipc_vm_reserve(&nativo, os_vaddr(MAPEO_NATIVO_BASE), os_size(0x5000), os_size(PAGINA),
                                              PROT_RW, FLAG_EXACT | FLAG_COMMIT, &b),
           OS_OK);
    comparar_totales("tres espacios", pids, 3);
    if (pres_cuenta(1)->usuario != 3 || pres_cuenta(3)->usuario != 5)
        falla("cuentas: frames de usuario %u y %u, se esperaban 3 y 5", pres_cuenta(1)->usuario,
              pres_cuenta(3)->usuario);
    /* Page map, sentinel and the internal pages of two threads. */
    if (pres_cuenta(1)->interno != MAPEO_MAPA_FRAMES + MAPEO_EPOCA_FRAMES + 1 + 2 * 5)
        falla("cuentas: frames internos del espacio 1 %u", pres_cuenta(1)->interno);
    exigir("proclife.exit 2", kal42_ipc_proclife_exit(&PROC, invitado(2)), OS_OK);
    comparar_totales("tras destruir el 2", pids, 3);
    if (pres_cuenta(2)->usuario != 0 || pres_cuenta(2)->interno != 0 || pres_cuenta(2)->tablas != 0)
        falla("cuentas: el espacio destruido conserva cargos");
}

static void calculo(void)
{
    struct pres_politica pol = PRODUCCION;
    struct pres_valores v;
    const char *e;

    e = pres_calcular(&pol, 130540, 96255, &v);
    if (e != 0 || v.capacidad != 96255 || v.critica != 96255 * 12 / 100 || v.cuota != 96255 / 4 ||
        v.resto != 96255 - v.critica || v.critica_ranuras != 2 * 96255 * 12 / 100)
        falla("calculo: producción %s capacidad=%llu critica=%llu cuota=%llu", e ? e : "",
              (unsigned long long)v.capacidad, (unsigned long long)v.critica, (unsigned long long)v.cuota);
    /* The pool limits when it is smaller than the slots. */
    e = pres_calcular(&pol, 50000, 96255, &v);
    if (e != 0 || v.capacidad != 50000)
        falla("calculo: el pool menor no limita");
    /* A configuration below the minimum is raised to it; a min above it raises it. */
    pol.critica = (struct pres_regla){ 1, 0, PAGINA };
    pol.ranuras = (struct pres_regla){ 1, 0, 1 };
    e = pres_calcular(&pol, 130540, 96255, &v);
    if (e != 0 || v.critica != pres_minimo() || v.critica_ranuras != 2 * pres_minimo())
        falla("calculo: el mínimo no es el piso (critica=%llu)", (unsigned long long)v.critica);
    pol.critica = (struct pres_regla){ 1, (pres_minimo() + 10) * PAGINA, SIN_TOPE };
    e = pres_calcular(&pol, 5000, 96255, &v);   /* 1 % of 5000 is below the minimum */
    if (e != 0 || v.critica != pres_minimo() + 10)
        falla("calculo: min no sube el mínimo");
    /* What does not fit. */
    pol.critica = (struct pres_regla){ 100, 0, SIN_TOPE };
    if (pres_calcular(&pol, 130540, 96255, &v) == 0)
        falla("calculo: una reserva crítica del 100 %% cabe");
    pol = PRODUCCION;
    pol.ranuras = (struct pres_regla){ 100, 0, SIN_TOPE };
    if (pres_calcular(&pol, 130540, 96255, &v) == 0)
        falla("calculo: todas las ranuras críticas caben");
    pol = PRODUCCION;
    pol.cuota = (struct pres_regla){ 0, 0, 0 };
    if (pres_calcular(&pol, 130540, 96255, &v) == 0)
        falla("calculo: una cuota de 0 frames cabe");
    if (pres_calcular(&PRODUCCION, pres_minimo(), 96255, &v) == 0)
        falla("calculo: un pool del tamaño del mínimo cabe");
}

static void cuota(void)
{
    struct pres_politica pol = PRODUCCION;
    uint32_t i;

    pol.cuota = (struct pres_regla){ 0, 8 * PAGINA, 8 * PAGINA };
    arrancar(&pol);
    exigir("space_create 1", crear(1), OS_OK);
    for (i = 0; i < 8; i++)
        exigir("página dentro de la cuota", pagina(1, USUARIO + i * PAGINA), OS_OK);
    exigir("novena página", pagina(1, USUARIO + 8 * PAGINA), OS_NO_MEMORY);
    if (causa(1) != PRES_CUOTA)
        falla("cuota: causa %u", causa(1));
    /* The infrastructure of the same space does not depend on its quota. */
    exigir("internas con la cuota agotada", internas(1, 1), OS_OK);
}

static void ranuras(void)
{
    struct pres_politica pol = PRODUCCION;
    uint64_t libres = 0, usados = 0;
    uint32_t espacios = 0, largo = 0, i;
    uint8_t t[60];

    /* Slots of the shared rest for 5 frames; the frames of the pool are plenty. */
    pol.ranuras = (struct pres_regla){ 0, 2 * (OBJ_MAX - 1) - 10, 2 * (OBJ_MAX - 1) - 10 };
    arrancar(&pol);
    exigir("space_create 1", crear(1), OS_OK);
    for (i = 0; i < 5; i++)
        exigir("página con ranuras", pagina(1, USUARIO + i * PAGINA), OS_OK);
    exigir("sexta página", pagina(1, USUARIO + 5 * PAGINA), OS_NO_MEMORY);
    if (causa(1) != PRES_RANURAS)
        falla("ranuras: causa %u", causa(1));
    exigir("stats", kal42_ipc_vmctl_stats(&PERSONALIDAD, &libres, &usados, &espacios, t, sizeof t, &largo), OS_OK);
    if (libres < 1000)
        falla("ranuras: solo %llu frames libres en el pool", (unsigned long long)libres);
    if (pres_cuenta(1)->usuario >= pres_valores()->cuota)
        falla("ranuras: la cuota también está agotada");
}

static void resto(void)
{
    struct pres_politica pol = PRODUCCION;
    uint32_t i, n;

    /* A small pool: the critical reserve is the minimum and the rest, 20 objects. */
    sim_pool_paginas = pres_minimo() + 20;
    pol.critica = (struct pres_regla){ 1, 0, PAGINA };
    pol.cuota = (struct pres_regla){ 100, 0, SIN_TOPE };
    arrancar(&pol);
    exigir("space_create 1", crear(1), OS_OK);
    for (i = 0, n = 0; i < 40 && pagina(1, USUARIO + i * PAGINA) == OS_OK; i++)
        n++;
    if (n != 20 || causa(1) != PRES_RESTO)
        falla("resto: %u páginas, causa %u", n, causa(1));
}

static void capacidad(void)
{
    arrancar(&PRODUCCION);
    exigir("space_create 1", crear(1), OS_OK);
    fallar_frames = 0;
    exigir("página sin pool", pagina(1, USUARIO), OS_NO_MEMORY);
    fallar_frames = -1;
    if (causa(1) != PRES_CAPACIDAD)
        falla("capacidad: causa %u", causa(1));
}

static void critica(void)
{
    struct pres_politica pol = PRODUCCION;
    uint32_t dir = OS2EXEC_GDT(100);
    os_vaddr_t b = os_vaddr(0);
    unsigned n = 0;

    pol.critica = (struct pres_regla){ 1, 0, PAGINA };   /* the minimum */
    arrancar(&pol);
    exigir("space_create 1", crear(1), OS_OK);
    /* Internal pages until the critical reserve runs out. */
    while (kal42_ipc_vmctl_reserve(&PERSONALIDAD, invitado(1), os_vaddr(dir + n * PAGINA), os_size(PAGINA),
                                   os_size(PAGINA), PROT_R, FLAG_INTERNAL | FLAG_EXACT | FLAG_COMMIT, &b) == OS_OK)
        n++;
    if (causa(1) != PRES_CRITICA || strstr(sim_salida(), "memoria: reserva crítica agotada pid=1") == 0)
        falla("critica: causa %u, sin aviso en COM2", causa(1));
    if (pres_critica_usada() != pres_valores()->critica)
        falla("critica: en uso %llu de %llu", (unsigned long long)pres_critica_usada(),
              (unsigned long long)pres_valores()->critica);
}

static void centinela(void)
{
    struct pres_politica pol = PRODUCCION;
    uint32_t dir = OS2EXEC_GDT(100), i, n = 0;
    os_vaddr_t b = os_vaddr(0);
    enum os_status st = OS_NO_MEMORY;

    /* Room for the minimum and one more space with its sentinel. */
    pol.cuota = (struct pres_regla){ 0, 2 * PAGINA, 2 * PAGINA };
    pol.critica = (struct pres_regla){ 0, (pres_minimo() + 80) * PAGINA, (pres_minimo() + 80) * PAGINA };
    arrancar(&pol);
    /* Quota of space 1 exhausted: space 2 is still created, with its sentinel. */
    exigir("space_create 1", crear(1), OS_OK);
    exigir("página 1", pagina(1, USUARIO), OS_OK);
    exigir("página 2", pagina(1, USUARIO + PAGINA), OS_OK);
    exigir("tercera página", pagina(1, USUARIO + 2 * PAGINA), OS_NO_MEMORY);
    exigir("space_create 2 con la cuota del 1 agotada", crear(2), OS_OK);
    if (pres_cuenta(2)->interno != MAPEO_MAPA_FRAMES + MAPEO_EPOCA_FRAMES + 1)
        falla("centinela: frames internos del espacio 2 %u (mapa y centinela)", pres_cuenta(2)->interno);
    exigir("proclife.exit 2", kal42_ipc_proclife_exit(&PROC, invitado(2)), OS_OK);
    /* Critical reserve exhausted with internal pages of space 1. */
    while (kal42_ipc_vmctl_reserve(&PERSONALIDAD, invitado(1), os_vaddr(dir + n * PAGINA), os_size(PAGINA),
                                   os_size(PAGINA), PROT_R, FLAG_INTERNAL | FLAG_EXACT | FLAG_COMMIT, &b) == OS_OK)
        n++;
    /*
     * One page back at a time until space 3 fits. A failed attempt leaves its
     * tables retained (charged), so the first success is tight: it takes
     * exactly what was free.
     */
    for (i = n; st != OS_OK && i > 0;) {
        i--;
        exigir("release interno",
               kal42_ipc_vmctl_release(&PERSONALIDAD, invitado(1), os_vaddr(dir + i * PAGINA), FLAG_INTERNAL), OS_OK);
        if ((st = crear(3)) != OS_OK)
            exigir("space_create 3 sin reserva", st, OS_NO_MEMORY);
    }
    if (st != OS_OK || i + 1 == n) {
        falla("centinela: el espacio 3 cupo al primer intento o no cupo nunca");
        return;
    }
    /*
     * Destroyed, space 3 leaves its tables retained and gives back its frames;
     * with one object less, a new space reuses every table and fails exactly
     * at the sentinel, its last object.
     */
    exigir("proclife.exit 3", kal42_ipc_proclife_exit(&PROC, invitado(3)), OS_OK);
    exigir("reserva de una página", kal42_ipc_vmctl_reserve(&PERSONALIDAD, invitado(1), os_vaddr(dir + i * PAGINA),
                                                           os_size(PAGINA), os_size(PAGINA), PROT_R,
                                                           FLAG_INTERNAL | FLAG_EXACT | FLAG_COMMIT, &b),
           OS_OK);
    sim_salida_borrar();
    exigir("space_create 3 un objeto corto", crear(3), OS_NO_MEMORY);
    if (strstr(sim_salida(), "para=centinela") == 0)
        falla("centinela: la creación no falló en el centinela: %s", sim_salida());
    if (pres_cuenta(3)->causa != PRES_CRITICA)
        falla("centinela: causa %u", pres_cuenta(3)->causa);
}

static void retenidas(void)
{
    uint64_t antes, tras_crear, tras_destruir;
    uint32_t i;

    arrancar(&PRODUCCION);
    antes = pres_critica_usada();
    exigir("space_create 1", crear(1), OS_OK);
    for (i = 0; i < 4; i++)
        exigir("una página cada 2 MB", pagina(1, USUARIO + i * 0x200000u), OS_OK);
    tras_crear = pres_critica_usada();
    exigir("proclife.exit 1", kal42_ipc_proclife_exit(&PROC, invitado(1)), OS_OK);
    tras_destruir = pres_critica_usada();
    /* Only the tables stay: the 64 frames of the map, the epoch pages and the sentinel go back. */
    if (tras_crear - tras_destruir != MAPEO_MAPA_FRAMES + MAPEO_EPOCA_FRAMES + 1 || tras_destruir <= antes)
        falla("retenidas: antes %llu, con el espacio %llu, después %llu", (unsigned long long)antes,
              (unsigned long long)tras_crear, (unsigned long long)tras_destruir);
    exigir("space_create 2", crear(2), OS_OK);
    for (i = 0; i < 4; i++)
        exigir("las mismas regiones", pagina(2, USUARIO + i * 0x200000u), OS_OK);
    if (pres_critica_usada() != tras_crear)
        falla("retenidas: el espacio 2 no reutilizó las tablas (%llu, %llu)",
              (unsigned long long)pres_critica_usada(), (unsigned long long)tras_crear);
}

/*
 * Epochs (Spec S10, R5b; D-213): a released guest frame becomes RETIRED(t)
 * with t = G after the increment, stays in the host window and charged to its
 * space while a slot holds an older epoch, and is reclaimed by the next
 * operation that asks for frames once the slot is clear.
 */
#define EPOCA_MEMORIA (MAPA_MEMORIA + (uint64_t)GEN_MAX_TASKS * KAL42_PAGE_MAP_SIZE)

static void epocas(void)
{
    struct epoch_global *g = (struct epoch_global *)(EPOCA_MEMORIA + 1 * 0x2000u);
    struct epoch_slots *s = (struct epoch_slots *)(EPOCA_MEMORIA + 1 * 0x2000u + PAGINA);
    uint32_t u = 0, in = 0, t = 0, c = 0, r = 0, q = 0, i;
    uint64_t usados_antes;
    unsigned desde;

    arrancar(&PRODUCCION);
    exigir("space_create 1", crear(1), OS_OK);
    if (atomic_load(&g->g) != EPOCH_INITIAL)
        falla("epocas: G inicial %llu", (unsigned long long)atomic_load(&g->g));
    exigir("página", pagina(1, USUARIO), OS_OK);
    usados_antes = pres_cuenta(1)->usuario;
    /* A reader inside a span with the current epoch (1). */
    epoch_enter(g, s, 3);
    desde = n_eventos;
    exigir("release", kal42_ipc_vmctl_release(&PERSONALIDAD, invitado(1), os_vaddr(USUARIO), 0), OS_OK);
    exigir("space_stats", kal42_ipc_vmctl_space_stats(&PERSONALIDAD, invitado(1), &u, &in, &t, &c, &r, &q), OS_OK);
    if (atomic_load(&g->g) != 2 || r != 1 || q != 0 || pres_cuenta(1)->usuario != usados_antes)
        falla("epocas: G=%llu retirados=%u recuperados=%u usuario=%u", (unsigned long long)atomic_load(&g->g), r, q,
              pres_cuenta(1)->usuario);
    /* Out of the EPT only: no second unmap (the copy of the host window) until the reclamation. */
    for (i = desde, c = 0; i < n_eventos; i++)
        c += eventos[i].tipo == EV_DESMAPA;
    if (c != 2)   /* the EPT unmap of the frame and the unmap of the sentinel (then mapped again) */
        falla("epocas: %u desmapeos en el retiro", c);
    /* The slot still holds 1 < t = 2: an operation that asks for frames does not reclaim it. */
    exigir("otra página", pagina(1, USUARIO + 0x200000u), OS_OK);
    exigir("space_stats", kal42_ipc_vmctl_space_stats(&PERSONALIDAD, invitado(1), &u, &in, &t, &c, &r, &q), OS_OK);
    if (r != 1 || q != 0)
        falla("epocas: recuperado con el lector dentro del tramo (retirados=%u recuperados=%u)", r, q);
    epoch_exit(s, 3);
    exigir("tercera página", pagina(1, USUARIO + 0x400000u), OS_OK);
    exigir("space_stats", kal42_ipc_vmctl_space_stats(&PERSONALIDAD, invitado(1), &u, &in, &t, &c, &r, &q), OS_OK);
    if (r != 0 || q != 1 || pres_cuenta(1)->usuario != usados_antes + 1)
        falla("epocas: tras salir del tramo, retirados=%u recuperados=%u usuario=%u", r, q, pres_cuenta(1)->usuario);
    /* A frame retired again and the destruction: everything comes back. */
    exigir("release 2", kal42_ipc_vmctl_release(&PERSONALIDAD, invitado(1), os_vaddr(USUARIO + 0x200000u), 0), OS_OK);
    if (atomic_load(&g->g) != 3)
        falla("epocas: t del segundo retiro %llu", (unsigned long long)atomic_load(&g->g));
    exigir("proclife.exit", kal42_ipc_proclife_exit(&PROC, invitado(1)), OS_OK);
    if (pres_cuenta(1)->usuario != 0 || pres_cuenta(1)->interno != 0)
        falla("epocas: el espacio destruido conserva cargos");
}

static const struct {
    const char *nombre;
    void (*correr)(void);
} ESCENARIOS[] = {
    { "epocas", epocas },
    { "minimo", minimo },     { "cuentas", cuentas },   { "calculo", calculo },     { "cuota", cuota },
    { "ranuras", ranuras },   { "resto", resto },       { "capacidad", capacidad }, { "critica", critica },
    { "centinela", centinela }, { "retenidas", retenidas },
};

int main(void)
{
    unsigned i, malos = 0;

    for (i = 0; i < sizeof ESCENARIOS / sizeof ESCENARIOS[0]; i++) {
        pid_t h = fork();
        int estado = 0;

        if (h == 0) {
            /* The page maps and, right after them, the epoch pages (8 KB per PID, mapeo.c). */
            void *mapa = mmap((void *)MAPA_MEMORIA, (size_t)GEN_MAX_TASKS * (KAL42_PAGE_MAP_SIZE + 0x2000),
                              PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);

            if (mapa != (void *)MAPA_MEMORIA) {
                perror("test_presupuesto: mmap del mapa de páginas");
                _exit(2);
            }
            ESCENARIOS[i].correr();
            _exit(fallos != 0);
        }
        if (h < 0 || waitpid(h, &estado, 0) != h || !WIFEXITED(estado) || WEXITSTATUS(estado) != 0) {
            fprintf(stderr, "test_presupuesto: FALLA el escenario %s\n", ESCENARIOS[i].nombre);
            malos++;
        }
    }
    if (malos != 0)
        return 1;
    printf("test_presupuesto: %zu escenarios OK (mínimo %llu objetos)\n", sizeof ESCENARIOS / sizeof ESCENARIOS[0],
           (unsigned long long)pres_minimo());
    return 0;
}
