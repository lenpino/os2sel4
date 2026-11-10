/*
 * Mappings of the memory spaces (Spec S5; D-18, D-81, D-82, D-84; amendment
 * S4, D-86; amendment S8, D-131). See mapeo.h.
 *
 * A 2 MB region of a space has one level 1 table of the guest space (guest
 * only), one level 1 table of the host window or of the native VSpace and the
 * object of each of its 512 frames.
 * Regions are taken from a fixed table with a free list. When unmapping,
 * frames go first and then the tables, from the bottom up; the kernel clears
 * every table when unmapping it, so it is reused empty.
 *
 * The page map of every PID (D-86) is 64 frames that memory maps read-write
 * at MAPA_MEMORIA + pid × 256 KB of its own VSpace (permanent tables, created
 * at startup so that the consumption does not depend on the PID) and
 * read-only at KAL42_PAGE_MAP of the task.
 *
 * Epochs (Spec S10, R5b; D-213 and its modification): every guest space has
 * two pages, G (read-only in the task, KAL42_EPOCH_GLOBAL) and the slots
 * (read-write, KAL42_EPOCH_SLOTS), both read-write at EPOCA_MEMORIA + pid ×
 * 8 KB of the memory VSpace. Neither has a guest address, so neither is in
 * the host window nor reachable by the load window. A guest frame that is
 * unmapped goes through D-213: invalid in the map (atomic seq_cst), out of
 * the EPT, sentinel (mapeo_invalidar), t = epoch_retire(G); it stays in the
 * host window as RETIRED(t), charged to its space, until (E) holds.
 */

#include <sel4/sel4.h>
#include <stddef.h>

#include "arch.h"
#include "epoch.h"
#include "gen_cspace.h"
#include "mapeo.h"
#include "objetos.h"
#include "presupuesto.h"
#include "kal42_boot.h"
#include "sel4arch.h"

#define PAGINA 0x1000u
/* Bytes mapped by a table of level n: 2^(12 + 9 n) (objetos.h). */
#define TABLE1_BYTES 0x200000u      /* 2 MB */
#define TABLE2_BYTES 0x40000000u    /* 1 GB */
#define MAX_REGIONES 512u

static struct region {
    uint32_t guest_table_1, host_table_1;   /* level 1 tables */
    uint32_t n;                   /* mapped frames */
    uint32_t frame[512];
} regiones[MAX_REGIONES];
static uint16_t regiones_libres[MAX_REGIONES];
static uint32_t n_regiones_libres, regiones_usadas;

/* Spec S11 (D-222): level 2 table of each server with window, global, created on first use. */
static uint32_t xfer_srv_table_2[GEN_WINDOW_N + 1];
/*
 * Level 1 tables of each server with window, one per 2 MB region of
 * GEN_WINDOW_SERVER (D-221), with the number of spaces that use it. With
 * fewer than 16 thread slots the windows of several PIDs share a region, so
 * the table belongs to the region, not to the space (BUG-007): it is created
 * by the first space and unmapped by the last one. A region holds the
 * windows of one PID only when the block of a PID is a whole number of
 * regions; then the table is charged to that space, otherwise to space 0.
 */
#define XFER_SRV_BASE (GEN_WINDOW_SERVER_BASE & ~(uint64_t)(TABLE1_BYTES - 1))
#define XFER_SRV_REGIONES \
    ((GEN_WINDOW_SERVER(GEN_MAX_TASKS, 0) - XFER_SRV_BASE + TABLE1_BYTES - 1) / TABLE1_BYTES)
#define XFER_REGION_PROPIA ((GEN_MAX_THREADS * GEN_WINDOW_STEP) % TABLE1_BYTES == 0)
static struct {
    uint32_t tabla, usos;
} xfer_srv_reg[GEN_WINDOW_N + 1][XFER_SRV_REGIONES];
static const uint32_t xfer_servidores[GEN_WINDOW_N + 1] = GEN_WINDOW_SERVERS;
/* A variable, not the constant: a loop up to GEN_WINDOW_N = 0 trips -Wtype-limits. */
static const uint32_t xfer_n = GEN_WINDOW_N;

/* Page map in the memory VSpace (D-86): one 256 KB block per PID. */
#define MAPA_MEMORIA 0x0000004000000000ull
static uint32_t mapa_table_2;
static uint32_t mapa_table_1[(GEN_MAX_TASKS * KAL42_PAGE_MAP_SIZE + TABLE1_BYTES - 1) / TABLE1_BYTES];

/*
 * Epoch pages in the memory VSpace (Spec S10, R5b): 8 KB per PID right after
 * the page maps, with the same maximum PID (GEN_MAX_TASKS), in one permanent
 * level 1 table of its own.
 */
#define EPOCA_MEMORIA (MAPA_MEMORIA + (uint64_t)GEN_MAX_TASKS * KAL42_PAGE_MAP_SIZE)
#define EPOCA_BLOQUE 0x2000u
static uint32_t epoca_table_1;

_Static_assert(EPOCA_MEMORIA % TABLE1_BYTES == 0, "las épocas empiezan una región de 2 MB");
_Static_assert((uint64_t)GEN_MAX_TASKS * EPOCA_BLOQUE <= TABLE1_BYTES, "las épocas caben en una tabla de nivel 1");
_Static_assert(EPOCA_MEMORIA + (uint64_t)GEN_MAX_TASKS * EPOCA_BLOQUE <= MAPA_MEMORIA + TABLE2_BYTES,
               "las épocas caben bajo la tabla de nivel 2 del mapa");
_Static_assert(KAL42_EPOCH_SLOTS / TABLE1_BYTES == KAL42_PAGE_MAP / TABLE1_BYTES,
               "en la tarea, las épocas usan la tabla de nivel 1 del mapa de páginas");
_Static_assert(sizeof(struct epoch_slots) == PAGINA, "una página de ranuras");

/* Epochs: next frame in the pending or retired list of its space, and its t. */
static uint32_t siguiente_ret[OBJ_MAX];
static uint64_t t_de[OBJ_MAX];

#ifdef OS2_PRUEBA_EPOCA
/*
 * Probe of the epoch integration test (Spec S10, R5b; only the s10p image):
 * the PID + 1 of the space that reclaimed frame k through (E), and per PID the
 * frames it reclaimed that were committed afterwards to another space.
 * mapeo_destruir logs them on COM2 («memoria: prueba de épocas ...»).
 */
static uint32_t recuperado_de[OBJ_MAX];
static uint32_t entregados[GEN_MAX_TASKS];
/* Per PID, the evaluations of mapeo_recuperar in which (E) kept a retired frame. */
static uint32_t retenciones[GEN_MAX_TASKS];
#endif

_Static_assert(MAPEO_MAPA_FRAMES * PAGINA == KAL42_PAGE_MAP_SIZE, "mapa de 2 bits por página de 4 GB");

/* Load window: owner PID of every page (0 = free) and its tables. */
static uint8_t ventana_pid[VENTANA_PAGINAS];
static uint32_t ventana_table_2;
static uint32_t ventana_table_1[(VENTANA_PAGINAS + 511) / 512];

_Static_assert(GEN_MAX_TASKS <= 256, "ventana_pid guarda el PID en un byte");
_Static_assert(GEN_LOAD_WINDOW_BITS <= 30, "la ventana de carga cabe en una tabla de nivel 2");

/* --- Regions -------------------------------------------------------------------- */

/* Offset of vaddr from the start of the space of m. */
static uint64_t desplazamiento(const struct mapeo_proc *m, uint64_t vaddr)
{
    return m->kind == MAPEO_NATIVO ? vaddr - MAPEO_NATIVO_BASE : vaddr;
}

static struct region *region_de(const struct mapeo_proc *m, uint64_t vaddr)
{
    uint16_t r = m->region[desplazamiento(m, vaddr) / TABLE1_BYTES];

    return r != 0 ? &regiones[r - 1] : NULL;
}

static int region_tomar(uint16_t *indice)
{
    if (n_regiones_libres > 0) {
        *indice = regiones_libres[--n_regiones_libres];
        return 1;
    }
    if (regiones_usadas == MAX_REGIONES)
        return 0;
    *indice = (uint16_t)regiones_usadas++;
    return 1;
}

/* --- Tables ---------------------------------------------------------------------- */

/* Guest tables and frames only exist with arch_guest_supported(). */
static void desmapear_tabla(enum obj_tipo t, uint32_t k)
{
    if (k == 0)
        return;
    arch_table_unmap(t, obj_cap(k));
    pres_soltar(k);
}

/*
 * Ensures table *k of type t is mapped in raiz/dir, charged to space espacio
 * (0 = global). A seL4 error other than lack of memory is logged.
 */
static enum os_status tabla(uint32_t *k, enum obj_tipo t, uint32_t espacio, seL4_CPtr raiz, seL4_Word dir,
                            const char *donde)
{
    enum os_status st;
    uint32_t nuevo;
    seL4_Error err;

    if (*k != 0)
        return OS_OK;
    if ((st = pres_nuevo(t, espacio, PRES_TABLA, "tabla", &nuevo)) != OS_OK)
        return st;
    err = arch_table_map(t, obj_cap(nuevo), raiz, dir);
    if (err != seL4_NoError) {
        pres_soltar(nuevo);
        if (err != seL4_NotEnoughMemory)
            memoria_error(donde, err);
        return estado_de(err);
    }
    *k = nuevo;
    return OS_OK;
}

/* --- Process ------------------------------------------------------------------------ */

/* Every word of the map is accessed with C11 atomics, seq_cst (D-213). */
static _Atomic uint8_t *mapa_de(uint32_t pid)
{
    return (_Atomic uint8_t *)(MAPA_MEMORIA + (uint64_t)pid * KAL42_PAGE_MAP_SIZE);
}

/* Sets the 2 bits of the page of gpa in the PID map (guest only; memory is its only writer). */
static void mapa_poner(const struct mapeo_proc *m, uint64_t gpa, uint32_t bits)
{
    _Atomic uint8_t *b;
    uint32_t sh = (uint32_t)(gpa / PAGINA % 4) * 2;

    if (m->kind != MAPEO_INVITADO)
        return;
    b = &mapa_de(m->pid)[gpa / PAGINA / 4];
    atomic_store(b, (uint8_t)((atomic_load(b) & ~(3u << sh)) | (bits << sh)));
}

static struct epoch_global *epoca_global(uint32_t pid)
{
    return (struct epoch_global *)(EPOCA_MEMORIA + (uint64_t)pid * EPOCA_BLOQUE);
}

static struct epoch_slots *epoca_ranuras(uint32_t pid)
{
    return (struct epoch_slots *)(EPOCA_MEMORIA + (uint64_t)pid * EPOCA_BLOQUE + PAGINA);
}

enum os_status mapeo_init(void)
{
    enum os_status st;
    uint32_t i;

    if ((st = tabla(&mapa_table_2, OBJ_HOST_TABLE_2, 0, GEN_SLOT_VSPACE, MAPA_MEMORIA, "PD del mapa en memoria")) != OS_OK)
        return st;
    for (i = 0; i < sizeof mapa_table_1 / sizeof mapa_table_1[0]; i++) {
        if ((st = tabla(&mapa_table_1[i], OBJ_HOST_TABLE_1, 0, GEN_SLOT_VSPACE, MAPA_MEMORIA + (uint64_t)i * TABLE1_BYTES,
                        "PT del mapa en memoria")) != OS_OK)
            return st;
    }
    return tabla(&epoca_table_1, OBJ_HOST_TABLE_1, 0, GEN_SLOT_VSPACE, EPOCA_MEMORIA, "PT de las épocas en memoria");
}

uint32_t mapeo_tablas_permanentes(void)
{
    return 1 + sizeof mapa_table_1 / sizeof mapa_table_1[0] + 1;   /* PD and PT of the maps, PT of the epochs */
}

/* Creates the 64 frames of the map and maps them in memory and in the task. */
static enum os_status crear_mapa(struct mapeo_proc *m, uint32_t pid)
{
    uint64_t mem = MAPA_MEMORIA + (uint64_t)pid * KAL42_PAGE_MAP_SIZE;
    enum os_status st;
    uint32_t i;
    seL4_Error err;

    if ((st = tabla(&m->mapa_table_2, OBJ_HOST_TABLE_2, pid, GEN_SLOT_PROC_VSPACE(pid), KAL42_PAGE_MAP,
                    "PD del mapa en la tarea")) != OS_OK ||
        (st = tabla(&m->mapa_table_1, OBJ_HOST_TABLE_1, pid, GEN_SLOT_PROC_VSPACE(pid), KAL42_PAGE_MAP,
                    "PT del mapa en la tarea")) != OS_OK)
        return st;
    for (i = 0; i < MAPEO_MAPA_FRAMES; i++) {
        uint32_t k;

        if ((st = pres_nuevo(OBJ_FRAME, pid, PRES_INTERNO, "mapa de páginas", &k)) != OS_OK)
            return st;
        err = sel4arch_page_map(obj_cap(k), GEN_SLOT_VSPACE, mem + i * PAGINA, seL4_ReadWrite);
        if (err == seL4_NoError)
            err = sel4arch_page_map(obj_cap_host(k), GEN_SLOT_PROC_VSPACE(pid), KAL42_PAGE_MAP + i * PAGINA,
                                    seL4_CanRead);
        m->mapa[i] = k;   /* mapeo_destruir returns it even if the mapping failed */
        if (err != seL4_NoError) {
            memoria_error("mapa de páginas", err);
            return estado_de(err);
        }
    }
    return OS_OK;
}

/*
 * The two epoch pages (Spec S10, R5b): internal frames of the space, in the
 * memory VSpace read-write and in the task, G read-only and the slots
 * read-write, never in the host window (they have no guest address).
 */
static enum os_status crear_epocas(struct mapeo_proc *m, uint32_t pid)
{
    uint64_t mem = EPOCA_MEMORIA + (uint64_t)pid * EPOCA_BLOQUE;
    enum os_status st;
    uint32_t i, k;
    seL4_Error err;

    for (i = 0; i < MAPEO_EPOCA_FRAMES; i++) {
        if ((st = pres_nuevo(OBJ_FRAME, pid, PRES_INTERNO, "épocas", &k)) != OS_OK)
            return st;
        if (i == 0)
            m->epoca_g = k;   /* mapeo_destruir returns it even if the mapping failed */
        else
            m->epoca_s = k;
        err = sel4arch_page_map(obj_cap(k), GEN_SLOT_VSPACE, mem + i * PAGINA, seL4_ReadWrite);
        if (err == seL4_NoError)
            err = sel4arch_page_map(obj_cap_host(k), GEN_SLOT_PROC_VSPACE(pid), KAL42_EPOCH_GLOBAL + i * PAGINA,
                                    i == 0 ? seL4_CanRead : seL4_ReadWrite);
        if (err != seL4_NoError) {
            memoria_error("páginas de épocas", err);
            return estado_de(err);
        }
    }
    epoch_init(epoca_global(pid), epoca_ranuras(pid));
    return OS_OK;
}

enum os_status mapeo_epoca_limpiar(struct mapeo_proc *m, uint32_t k)
{
    if (m->kind != MAPEO_INVITADO || m->epoca_s == 0)
        return OS_INVALID_ARGUMENT;
    return epoch_clear(epoca_ranuras(m->pid), k) ? OS_OK : OS_INVALID_ARGUMENT;
}

enum os_status mapeo_crear(struct mapeo_proc *m, uint32_t pid, uint32_t kind)
{
    enum os_status st;
    uint32_t k;
    seL4_Error err;

    m->pid = pid;
    m->kind = kind;
    m->pendientes = m->retirados = m->retirados_fin = 0;
    m->n_retirados = m->recuperados = 0;
#ifdef OS2_PRUEBA_EPOCA
    entregados[pid] = retenciones[pid] = 0;
#endif
    if (kind == MAPEO_NATIVO)
        return OS_OK;   /* the VSpace tables are created on first use */
    if (!arch_guest_supported())
        return OS_INTERNAL;   /* no guest space (memory.c answers NOT_SUPPORTED earlier) */
    if ((st = pres_nuevo(OBJ_GUEST_TABLE_3, pid, PRES_TABLA, "tabla", &k)) != OS_OK)
        return st;
    /* An empty slot or one that is not an assigned guest space gives an error other than lack of memory. */
    err = arch_table_map(OBJ_GUEST_TABLE_3, obj_cap(k), GEN_SLOT_GUEST_SPACE(pid), 0);
    if (err != seL4_NoError) {
        pres_soltar(k);
        memoria_error("PDPT de la EPT", err);
        return estado_de(err);
    }
    m->guest_table_3 = k;
    if ((st = crear_mapa(m, pid)) != OS_OK)
        return st;
    return crear_epocas(m, pid);
}

/* Maps frame k at vaddr: guest space and host window (guest) or VSpace of the task (native). */
static seL4_Error mapear_frame(const struct mapeo_proc *m, uint32_t k, uint64_t vaddr, int escritura)
{
    seL4_Error err;

    if (m->kind == MAPEO_NATIVO)
        return sel4arch_page_map(obj_cap(k), GEN_SLOT_PROC_VSPACE(m->pid), vaddr,
                                 escritura ? seL4_ReadWrite : seL4_CanRead);
    err = arch_guest_page_map(obj_cap(k), GEN_SLOT_GUEST_SPACE(m->pid), (uint32_t)vaddr, escritura);
    if (err == seL4_NoError) {
        err = sel4arch_page_map(obj_cap_host(k), GEN_SLOT_PROC_VSPACE(m->pid), KAL42_GUEST_WINDOW + vaddr,
                                seL4_ReadWrite);
        if (err != seL4_NoError)
            sel4arch_page_unmap(obj_cap(k));
    }
    return err;
}

enum os_status mapeo_pagina(struct mapeo_proc *m, uint64_t vaddr, int escritura, int interna)
{
    uint64_t off = desplazamiento(m, vaddr), table1_ini = vaddr & ~(uint64_t)(TABLE1_BYTES - 1);
    uint32_t g = (uint32_t)(off / TABLE2_BYTES), pid = m->pid, k;
    uint16_t *r = &m->region[off / TABLE1_BYTES];
    struct region *reg;
    enum os_status st;
    seL4_Error err;

    if (m->kind == MAPEO_NATIVO) {
        /* Tables of levels 2 and 1 in the VSpace of the task, at the process address. */
        if ((st = tabla(&m->host_table_2[g], OBJ_HOST_TABLE_2, pid, GEN_SLOT_PROC_VSPACE(pid),
                        vaddr & ~(uint64_t)(TABLE2_BYTES - 1), "PD del VSpace nativo")) != OS_OK)
            return st;
    } else if ((st = tabla(&m->guest_table_2[g], OBJ_GUEST_TABLE_2, pid, GEN_SLOT_GUEST_SPACE(pid),
                           (seL4_Word)g * TABLE2_BYTES, "PD de la EPT")) != OS_OK ||
               (st = tabla(&m->host_table_2[g], OBJ_HOST_TABLE_2, pid, GEN_SLOT_PROC_VSPACE(pid),
                           KAL42_GUEST_WINDOW + (seL4_Word)g * TABLE2_BYTES, "PD de la ventana host")) != OS_OK) {
        return st;
    }
    if (*r == 0) {
        uint16_t i;

        if (!region_tomar(&i))
            return OS_QUOTA_EXCEEDED;
        regiones[i].guest_table_1 = regiones[i].host_table_1 = regiones[i].n = 0;
        *r = i + 1;
    }
    reg = &regiones[*r - 1];
    if (m->kind == MAPEO_NATIVO) {
        if ((st = tabla(&reg->host_table_1, OBJ_HOST_TABLE_1, pid, GEN_SLOT_PROC_VSPACE(pid), table1_ini,
                        "PT del VSpace nativo")) != OS_OK)
            return st;
    } else if ((st = tabla(&reg->guest_table_1, OBJ_GUEST_TABLE_1, pid, GEN_SLOT_GUEST_SPACE(pid), table1_ini,
                           "PT de la EPT")) != OS_OK ||
               (st = tabla(&reg->host_table_1, OBJ_HOST_TABLE_1, pid, GEN_SLOT_PROC_VSPACE(pid),
                           KAL42_GUEST_WINDOW + table1_ini, "PT de la ventana host")) != OS_OK) {
        return st;
    }
    if (reg->frame[(vaddr / PAGINA) % 512] != 0)
        return OS_INTERNAL;   /* the caller never maps the same page twice */
    if ((st = pres_nuevo(OBJ_FRAME, pid, interna ? PRES_INTERNO : PRES_USUARIO, "región interna", &k)) != OS_OK)
        return st;
    err = mapear_frame(m, k, vaddr, escritura);
    if (err != seL4_NoError) {
        pres_soltar(k);
        memoria_error("mapear frame", err);
        return estado_de(err);
    }
    reg->frame[(vaddr / PAGINA) % 512] = k;
    reg->n++;
#ifdef OS2_PRUEBA_EPOCA
    if (recuperado_de[k] != 0 && recuperado_de[k] != pid + 1 && !interna)
        entregados[recuperado_de[k] - 1]++;
    recuperado_de[k] = 0;
#endif
    if (!interna)
        mapa_poner(m, vaddr, KAL42_PAGE_COMMITTED | (escritura ? KAL42_PAGE_WRITABLE : 0));
    return OS_OK;
}

/*
 * Returns a retired frame k, already out of the EPT (D-213): out of the host
 * window, its copies in the load window revoked, back to its list.
 */
static void soltar_retirado(uint32_t k)
{
    sel4arch_page_unmap(obj_cap_host(k));
    seL4_CNode_Revoke(GEN_SLOT_CNODE, obj_cap_host(k), seL4_WordBits);
    pres_soltar(k);
}

uint32_t mapeo_frame(const struct mapeo_proc *m, uint64_t vaddr)
{
    const struct region *reg = region_de(m, vaddr);

    return reg != NULL ? reg->frame[(vaddr / PAGINA) % 512] : 0;
}

/* Unmaps and returns frame k; Revoke deletes its copies in the load window. */
static void soltar_frame(uint32_t k)
{
    sel4arch_page_unmap(obj_cap(k));
    sel4arch_page_unmap(obj_cap_host(k));
    seL4_CNode_Revoke(GEN_SLOT_CNODE, obj_cap_host(k), seL4_WordBits);
    pres_soltar(k);
}

void mapeo_quitar(struct mapeo_proc *m, uint64_t vaddr)
{
    struct region *reg = region_de(m, vaddr);
    uint32_t *f, k;

    if (reg == NULL || (k = *(f = &reg->frame[(vaddr / PAGINA) % 512])) == 0)
        return;
    *f = 0;
    reg->n--;
    if (m->kind != MAPEO_INVITADO) {
        soltar_frame(k);   /* native: no host window nor monitor */
        return;
    }
    /* D-213: invalid in the map, out of the EPT; the sentinel and t come with mapeo_invalidar. */
    mapa_poner(m, vaddr, 0);
    sel4arch_page_unmap(obj_cap(k));
    siguiente_ret[k] = m->pendientes;
    m->pendientes = k;
    m->invalidar = 1;
}

/* --- Transfer windows (Spec S11, R1; D-220 to D-222) --------------------------------------- */

/* Slot of the copy of a window page for server number s >= 1 (objetos.h). */
static seL4_CPtr xfer_copia(uint32_t pid, uint32_t k, uint32_t pag, uint32_t s)
{
    uint64_t v = ((uint64_t)pid * GEN_MAX_THREADS + k) * GEN_WINDOW_PAGES + pag;

    return RANURA_XFER + (seL4_CPtr)(v * XFER_EXTRA + (s - 1));
}

/* Tables of the task (once) and of the server number s for the windows of m->pid. */
static enum os_status xfer_tablas(struct mapeo_proc *m, uint32_t k)
{
    uint32_t pid = m->pid, s;
    enum os_status st;

    if ((st = tabla(&m->xfer_table_2, OBJ_HOST_TABLE_2, pid, GEN_SLOT_PROC_VSPACE(pid),
                    GEN_WINDOW_TASK_BASE & ~(uint64_t)(TABLE2_BYTES - 1), "PD de las ventanas en la tarea")) != OS_OK ||
        (st = tabla(&m->xfer_table_1, OBJ_HOST_TABLE_1, pid, GEN_SLOT_PROC_VSPACE(pid),
                    GEN_WINDOW_TASK_BASE & ~(uint64_t)(TABLE1_BYTES - 1), "PT de las ventanas en la tarea")) != OS_OK)
        return st;
    for (s = 0; s < xfer_n; s++) {
        seL4_CPtr vspace = GEN_SLOT_WINDOW_VSPACE(xfer_servidores[s]);
        uint64_t ini = GEN_WINDOW_SERVER(pid, 0) & ~(uint64_t)(TABLE1_BYTES - 1);
        uint64_t dir = GEN_WINDOW_SERVER(pid, k) & ~(uint64_t)(TABLE1_BYTES - 1);
        uint32_t r = (uint32_t)((dir - XFER_SRV_BASE) / TABLE1_BYTES), *ref = &m->xfer_srv_region[s][dir != ini];

        if ((st = tabla(&xfer_srv_table_2[s], OBJ_HOST_TABLE_2, 0, vspace,
                        GEN_WINDOW_SERVER_BASE & ~(uint64_t)(TABLE2_BYTES - 1), "PD de las ventanas en el servidor")) != OS_OK)
            return st;
        if (*ref != 0)
            continue;
        if ((st = tabla(&xfer_srv_reg[s][r].tabla, OBJ_HOST_TABLE_1, XFER_REGION_PROPIA ? pid : 0, vspace, dir,
                        "PT de las ventanas en el servidor")) != OS_OK)
            return st;
        xfer_srv_reg[s][r].usos++;
        *ref = r + 1;
    }
    return OS_OK;
}

/*
 * Unmaps page pag of the window of slot k from the servers number s < n and,
 * with task, from the task; deletes the extra copies. Each mapping was
 * completed (an empty slot must not be invoked: «null cap» in the debug kernel).
 */
static void xfer_desmapear(const struct mapeo_proc *m, uint32_t k, uint32_t pag, uint32_t f, uint32_t n, int task)
{
    uint32_t s;

    for (s = n; s-- > 1;) {
        seL4_CPtr c = xfer_copia(m->pid, k, pag, s);

        sel4arch_page_unmap(c);
        seL4_CNode_Delete(GEN_SLOT_CNODE, c, seL4_WordBits);
    }
    if (n >= 1)
        sel4arch_page_unmap(obj_cap_host(f));
    if (task)
        sel4arch_page_unmap(obj_cap(f));
}

/* Maps frame f as page pag of the window of slot k in the task and in every server. */
static enum os_status xfer_mapear(const struct mapeo_proc *m, uint32_t k, uint32_t pag, uint32_t f)
{
    uint64_t desp = (uint64_t)pag * PAGINA;
    uint32_t s;
    seL4_Error err;

    err = sel4arch_page_map(obj_cap(f), GEN_SLOT_PROC_VSPACE(m->pid), GEN_WINDOW_TASK(k) + desp, seL4_ReadWrite);
    if (err != seL4_NoError) {
        memoria_error("mapear ventana de transferencia", err);
        return estado_de(err);
    }
    for (s = 0; s < xfer_n; s++) {
        seL4_CPtr c = s == 0 ? obj_cap_host(f) : xfer_copia(m->pid, k, pag, s);

        err = s == 0 ? seL4_NoError
                     : seL4_CNode_Copy(GEN_SLOT_CNODE, c, seL4_WordBits, GEN_SLOT_CNODE, obj_cap_host(f), seL4_WordBits,
                                       seL4_ReadWrite);
        if (err == seL4_NoError) {
            err = sel4arch_page_map(c, GEN_SLOT_WINDOW_VSPACE(xfer_servidores[s]), GEN_WINDOW_SERVER(m->pid, k) + desp,
                                    seL4_ReadWrite);
            if (err != seL4_NoError && s > 0)
                seL4_CNode_Delete(GEN_SLOT_CNODE, c, seL4_WordBits);
        }
        if (err != seL4_NoError) {
            xfer_desmapear(m, k, pag, f, s, 1);
            memoria_error("mapear ventana de transferencia", err);
            return estado_de(err);
        }
    }
    return OS_OK;
}

/* With no window left in m, its tables go back to their lists. */
static void xfer_tablas_soltar(struct mapeo_proc *m)
{
    uint32_t k, s, i;

    for (k = 0; k < GEN_MAX_THREADS; k++) {
        if (m->xfer[k][0] != 0)
            return;
    }
    desmapear_tabla(OBJ_HOST_TABLE_1, m->xfer_table_1);
    desmapear_tabla(OBJ_HOST_TABLE_2, m->xfer_table_2);
    m->xfer_table_1 = m->xfer_table_2 = 0;
    for (s = 0; s < xfer_n; s++) {
        for (i = 0; i < MAPEO_TABLAS_XFER_SERVIDOR; i++) {
            uint32_t r = m->xfer_srv_region[s][i];

            if (r == 0)
                continue;
            m->xfer_srv_region[s][i] = 0;
            if (--xfer_srv_reg[s][r - 1].usos == 0) {
                desmapear_tabla(OBJ_HOST_TABLE_1, xfer_srv_reg[s][r - 1].tabla);
                xfer_srv_reg[s][r - 1].tabla = 0;
            }
        }
    }
}

void mapeo_ventana_quitar(struct mapeo_proc *m, uint32_t k)
{
    uint32_t p;

    for (p = 0; p < GEN_WINDOW_PAGES; p++) {
        uint32_t f = m->xfer[k][p];

        if (f == 0)
            continue;
        xfer_desmapear(m, k, p, f, xfer_n, 1);
        pres_soltar(f);
        m->xfer[k][p] = 0;
    }
    xfer_tablas_soltar(m);
}

enum os_status mapeo_ventana_crear(struct mapeo_proc *m, uint32_t k, uint32_t *creada)
{
    enum os_status st;
    uint32_t p, f;

    *creada = 0;
    if (m->xfer[k][0] != 0)
        return OS_OK;
    if ((st = xfer_tablas(m, k)) != OS_OK) {
        xfer_tablas_soltar(m);
        return st;
    }
    for (p = 0; p < GEN_WINDOW_PAGES; p++) {
        if ((st = pres_nuevo(OBJ_FRAME, m->pid, PRES_USUARIO, "ventana de transferencia", &f)) == OS_OK) {
            st = xfer_mapear(m, k, p, f);
            if (st != OS_OK)
                pres_soltar(f);
        }
        if (st != OS_OK) {
            mapeo_ventana_quitar(m, k);
            return st;
        }
        m->xfer[k][p] = f;
    }
    *creada = 1;
    return OS_OK;
}

enum os_status mapeo_centinela(struct mapeo_proc *m)
{
    uint64_t v = MAPEO_CENTINELA;
    uint32_t g = (uint32_t)(v / TABLE2_BYTES), k;
    uint16_t *r = &m->region[v / TABLE1_BYTES];
    enum os_status st;
    seL4_Error err;

    /* Only the guest side: the sentinel has no host window mapping. */
    if ((st = tabla(&m->guest_table_2[g], OBJ_GUEST_TABLE_2, m->pid, GEN_SLOT_GUEST_SPACE(m->pid),
                    (seL4_Word)g * TABLE2_BYTES, "PD de la EPT")) != OS_OK)
        return st;
    if (*r == 0) {
        uint16_t i;

        if (!region_tomar(&i))
            return OS_QUOTA_EXCEEDED;
        regiones[i].guest_table_1 = regiones[i].host_table_1 = regiones[i].n = 0;
        *r = i + 1;
    }
    if ((st = tabla(&regiones[*r - 1].guest_table_1, OBJ_GUEST_TABLE_1, m->pid, GEN_SLOT_GUEST_SPACE(m->pid),
                    v & ~(uint64_t)(TABLE1_BYTES - 1), "PT de la EPT")) != OS_OK)
        return st;
    /* Critical reserve; internal frame of its space as accounting only (D-211). */
    if ((st = pres_nuevo(OBJ_FRAME, m->pid, PRES_INTERNO, "centinela", &k)) != OS_OK)
        return st;
    err = arch_guest_page_map(obj_cap(k), GEN_SLOT_GUEST_SPACE(m->pid), (seL4_Word)v, 0);
    if (err != seL4_NoError) {
        pres_soltar(k);
        memoria_error("centinela", err);
        return estado_de(err);
    }
    m->centinela = k;
    return OS_OK;
}

void mapeo_invalidar(struct mapeo_proc *m)
{
    seL4_Error err;
    uint64_t t;
    uint32_t k;

    if (!m->invalidar || m->centinela == 0)
        return;
    m->invalidar = 0;
    sel4arch_page_unmap(obj_cap(m->centinela));
    err = arch_guest_page_map(obj_cap(m->centinela), GEN_SLOT_GUEST_SPACE(m->pid), MAPEO_CENTINELA, 0);
    if (err != seL4_NoError)
        memoria_error("centinela", err);
    if (m->pendientes == 0)
        return;
    /* One t for the whole batch, after the invept: RETIRED(t), appended in order of t. */
    t = epoch_retire(epoca_global(m->pid));
    while ((k = m->pendientes) != 0) {
        m->pendientes = siguiente_ret[k];
        t_de[k] = t;
        siguiente_ret[k] = 0;
        if (m->retirados_fin != 0)
            siguiente_ret[m->retirados_fin] = k;
        else
            m->retirados = k;
        m->retirados_fin = k;
        m->n_retirados++;
    }
}

/* Takes the first RETIRED frame of m out of its list. */
static uint32_t sacar_retirado(struct mapeo_proc *m)
{
    uint32_t k = m->retirados;

    m->retirados = siguiente_ret[k];
    if (m->retirados == 0)
        m->retirados_fin = 0;
    m->n_retirados--;
    return k;
}

uint32_t mapeo_recuperar(struct mapeo_proc *m)
{
    uint32_t n = 0;

    /* In order of t: once (E) fails for one t it fails for every later one. */
    while (m->retirados != 0 && epoch_reclaimable(epoca_ranuras(m->pid), t_de[m->retirados])) {
        uint64_t t = t_de[m->retirados];

        while (m->retirados != 0 && t_de[m->retirados] == t) {
            uint32_t k = sacar_retirado(m);

            soltar_retirado(k);
#ifdef OS2_PRUEBA_EPOCA
            recuperado_de[k] = m->pid + 1;
#endif
            n++;
        }
    }
    m->recuperados += n;
#ifdef OS2_PRUEBA_EPOCA
    if (m->retirados != 0)
        retenciones[m->pid]++;
#endif
    return n;
}

void mapeo_destruir(struct mapeo_proc *m)
{
    uint32_t r, i, g;

#ifdef OS2_PRUEBA_EPOCA
    /* Only the spaces that reclaimed frames while alive, that is, through (E). */
    if (m->recuperados != 0 || retenciones[m->pid] != 0) {
        kal42_puts("memoria: prueba de épocas pid=");
        kal42_put_dec(m->pid);
        kal42_puts(" recuperados=");
        kal42_put_dec(m->recuperados);
        kal42_puts(" entregados=");
        kal42_put_dec(entregados[m->pid]);
        kal42_puts(" retenciones=");
        kal42_put_dec(retenciones[m->pid]);
        kal42_puts("\n");
    }
#endif
    /* The space is not used again: its sentinel needs no invept (D-212). */
    if (m->centinela != 0)
        soltar_frame(m->centinela);
    m->centinela = 0;
    m->invalidar = 0;
    /* After quiesce no monitor of the space runs: every retired frame is reclaimed (D-213). */
    while (m->pendientes != 0) {
        uint32_t k = m->pendientes;

        m->pendientes = siguiente_ret[k];
        soltar_retirado(k);
    }
    while (m->retirados != 0) {
        soltar_retirado(sacar_retirado(m));
        m->recuperados++;
    }
    /* Spec S11 (D-223): the windows go after the drain of every owner, done in proclife before this exit. */
    for (r = 0; r < GEN_MAX_THREADS; r++)
        mapeo_ventana_quitar(m, r);
    if (m->epoca_g != 0)
        soltar_frame(m->epoca_g);
    if (m->epoca_s != 0)
        soltar_frame(m->epoca_s);
    m->epoca_g = m->epoca_s = 0;
    for (r = 0; r < MAPEO_REGIONES; r++) {
        struct region *reg;

        if (m->region[r] == 0)
            continue;
        reg = &regiones[m->region[r] - 1];
        for (i = 0; i < 512 && reg->n > 0; i++) {
            if (reg->frame[i] != 0) {
                soltar_frame(reg->frame[i]);
                reg->frame[i] = 0;
                reg->n--;
            }
        }
        desmapear_tabla(OBJ_GUEST_TABLE_1, reg->guest_table_1);
        desmapear_tabla(OBJ_HOST_TABLE_1, reg->host_table_1);
        regiones_libres[n_regiones_libres++] = (uint16_t)(m->region[r] - 1);
        m->region[r] = 0;
    }
    for (g = 0; g < MAPEO_GB; g++) {
        desmapear_tabla(OBJ_GUEST_TABLE_2, m->guest_table_2[g]);
        desmapear_tabla(OBJ_HOST_TABLE_2, m->host_table_2[g]);
        m->guest_table_2[g] = m->host_table_2[g] = 0;
    }
    desmapear_tabla(OBJ_GUEST_TABLE_3, m->guest_table_3);
    m->guest_table_3 = 0;
    /* Page map: frames (reused zeroed) and tables of the task. */
    for (i = 0; i < MAPEO_MAPA_FRAMES; i++) {
        if (m->mapa[i] != 0)
            soltar_frame(m->mapa[i]);
        m->mapa[i] = 0;
    }
    desmapear_tabla(OBJ_HOST_TABLE_1, m->mapa_table_1);
    desmapear_tabla(OBJ_HOST_TABLE_2, m->mapa_table_2);
    m->mapa_table_1 = m->mapa_table_2 = 0;
}

/* --- Load window -------------------------------------------------------------------- */

/* Unmaps and deletes the copy of page p in the window. */
static void ventana_soltar(uint32_t p)
{
    sel4arch_page_unmap(RANURA_VENTANA + p);
    seL4_CNode_Delete(GEN_SLOT_CNODE, RANURA_VENTANA + p, seL4_WordBits);
    ventana_pid[p] = 0;
}

enum os_status ventana_mapear(const struct mapeo_proc *m, uint64_t addr, uint64_t size, uint64_t *off)
{
    uint32_t n = (uint32_t)(size / PAGINA), p, ini = 0, libres = 0, i, pid = m->pid;
    enum os_status st;
    seL4_Error err;

    /* First hole of n contiguous pages. */
    for (p = 0; p < VENTANA_PAGINAS && libres < n; p++) {
        if (ventana_pid[p] != 0) {
            libres = 0;
        } else if (libres++ == 0) {
            ini = p;
        }
    }
    if (n == 0 || size > (uint64_t)VENTANA_PAGINAS * PAGINA || libres < n)
        return OS_QUOTA_EXCEEDED;
    if ((st = tabla(&ventana_table_2, OBJ_HOST_TABLE_2, 0, GEN_SLOT_PERSONALITY_VSPACE, KAL42_LOAD_WINDOW,
                    "PD de la ventana de carga")) != OS_OK)
        return st;
    for (i = 0; i < n; i++) {
        uint32_t pag = ini + i, k = mapeo_frame(m, addr + i * PAGINA);
        uint64_t dir = KAL42_LOAD_WINDOW + (uint64_t)pag * PAGINA;

        st = k == 0 ? OS_INVALID_ADDRESS
                    : tabla(&ventana_table_1[pag / 512], OBJ_HOST_TABLE_1, 0, GEN_SLOT_PERSONALITY_VSPACE,
                            dir & ~(uint64_t)(TABLE1_BYTES - 1), "PT de la ventana de carga");
        if (st == OS_OK) {
            err = seL4_CNode_Copy(GEN_SLOT_CNODE, RANURA_VENTANA + pag, seL4_WordBits, GEN_SLOT_CNODE, obj_cap_host(k),
                                  seL4_WordBits, seL4_ReadWrite);
            if (err == seL4_NoError) {
                err = sel4arch_page_map(RANURA_VENTANA + pag, GEN_SLOT_PERSONALITY_VSPACE, dir, seL4_ReadWrite);
                if (err != seL4_NoError)
                    seL4_CNode_Delete(GEN_SLOT_CNODE, RANURA_VENTANA + pag, seL4_WordBits);
            }
            if (err != seL4_NoError) {
                memoria_error("ventana de carga", err);
                st = estado_de(err);
            }
        }
        if (st != OS_OK) {
            while (i-- > 0)
                ventana_soltar(ini + i);
            return st;
        }
        ventana_pid[pag] = (uint8_t)pid;
    }
    *off = (uint64_t)ini * PAGINA;
    return OS_OK;
}

void ventana_quitar(uint32_t pid)
{
    uint32_t p;

    for (p = 0; p < VENTANA_PAGINAS; p++) {
        if (ventana_pid[p] == pid)
            ventana_soltar(p);
    }
}
