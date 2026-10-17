/*
 * Mapeos de los espacios de memoria (Spec S5; D-18, D-81, D-82, D-84;
 * enmienda S4, D-86; enmienda S8, D-131). Ver mapeo.h.
 *
 * Una región de 2 MB de un espacio tiene una PT de la EPT (solo invitado),
 * una PT de la ventana host o del VSpace nativo y el objeto de cada uno de
 * sus 512 frames. Las regiones se toman de
 * una tabla fija con lista libre. Al desmapear, primero van los frames y
 * después las tablas, de abajo hacia arriba; el kernel limpia cada tabla al
 * desmapearla, de modo que se reutiliza vacía.
 *
 * El mapa de páginas de cada PID (D-86) son 64 frames que memoria mapea en
 * lectura y escritura en MAPA_MEMORIA + pid × 256 KB de su propio VSpace
 * (tablas permanentes, creadas al arrancar para que el consumo no dependa del
 * PID) y en solo lectura en OS2SEL4_PAGE_MAP de la tarea.
 */

#include <sel4/sel4.h>
#include <stddef.h>

#include "gen_cspace.h"
#include "mapeo.h"
#include "objetos.h"
#include "os2sel4_boot.h"

#define PAGINA 0x1000u
#define PT_BYTES 0x200000u      /* 2 MB */
#define PD_BYTES 0x40000000u    /* 1 GB */
#define MAX_REGIONES 512u

#define EPT_ATTR seL4_X86_EPT_Default_VMAttributes
#define HOST_ATTR seL4_X86_Default_VMAttributes

static struct region {
    uint32_t ept_pt, host_pt;
    uint32_t n;                   /* frames mapeados */
    uint32_t frame[512];
} regiones[MAX_REGIONES];
static uint16_t regiones_libres[MAX_REGIONES];
static uint32_t n_regiones_libres, regiones_usadas;

/* Mapa de páginas en el VSpace de memoria (D-86): un bloque de 256 KB por PID. */
#define MAPA_MEMORIA 0x0000004000000000ull
static uint32_t mapa_pd;
static uint32_t mapa_pt[(GEN_MAX_TASKS * OS2SEL4_PAGE_MAP_SIZE + PT_BYTES - 1) / PT_BYTES];

_Static_assert(MAPEO_MAPA_FRAMES * PAGINA == OS2SEL4_PAGE_MAP_SIZE, "mapa de 2 bits por página de 4 GB");

/* Ventana de carga: PID dueño de cada página (0 = libre) y sus tablas. */
static uint8_t ventana_pid[VENTANA_PAGINAS];
static uint32_t ventana_pd;
static uint32_t ventana_pt[(VENTANA_PAGINAS + 511) / 512];

_Static_assert(GEN_MAX_TASKS <= 256, "ventana_pid guarda el PID en un byte");
_Static_assert(GEN_LOAD_WINDOW_BITS <= 30, "la ventana de carga cabe en un PD");

/* --- Regiones ------------------------------------------------------------------- */

/* Desplazamiento de vaddr desde el comienzo del espacio de m. */
static uint64_t desplazamiento(const struct mapeo_proc *m, uint64_t vaddr)
{
    return m->kind == MAPEO_NATIVO ? vaddr - MAPEO_NATIVO_BASE : vaddr;
}

static struct region *region_de(const struct mapeo_proc *m, uint64_t vaddr)
{
    uint16_t r = m->region[desplazamiento(m, vaddr) / PT_BYTES];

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

/* --- Tablas ---------------------------------------------------------------------- */

/* Las tablas y frames de la EPT solo existen con VT-x (configuración B). */
static seL4_Error mapear_tabla(enum obj_tipo t, uint32_t k, seL4_CPtr raiz, seL4_Word dir)
{
    switch (t) {
#ifdef CONFIG_VTX
    case OBJ_EPT_PDPT:
        return seL4_X86_EPTPDPT_Map(obj_cap(k), raiz, dir, EPT_ATTR);
    case OBJ_EPT_PD:
        return seL4_X86_EPTPD_Map(obj_cap(k), raiz, dir, EPT_ATTR);
    case OBJ_EPT_PT:
        return seL4_X86_EPTPT_Map(obj_cap(k), raiz, dir, EPT_ATTR);
#endif
    case OBJ_PD:
        return seL4_X86_PageDirectory_Map(obj_cap(k), raiz, dir, HOST_ATTR);
    case OBJ_PT:
        return seL4_X86_PageTable_Map(obj_cap(k), raiz, dir, HOST_ATTR);
    default:
        return seL4_IllegalOperation;
    }
}

static void desmapear_tabla(enum obj_tipo t, uint32_t k)
{
    if (k == 0)
        return;
    switch (t) {
#ifdef CONFIG_VTX
    case OBJ_EPT_PDPT:
        seL4_X86_EPTPDPT_Unmap(obj_cap(k));
        break;
    case OBJ_EPT_PD:
        seL4_X86_EPTPD_Unmap(obj_cap(k));
        break;
    case OBJ_EPT_PT:
        seL4_X86_EPTPT_Unmap(obj_cap(k));
        break;
#endif
    case OBJ_PD:
        seL4_X86_PageDirectory_Unmap(obj_cap(k));
        break;
    case OBJ_PT:
        seL4_X86_PageTable_Unmap(obj_cap(k));
        break;
    default:
        break;
    }
    obj_soltar(k);
}

static seL4_Error mapear_frame_ept(uint32_t k, uint32_t pid, uint32_t gpa, int escritura)
{
#ifdef CONFIG_VTX
    return seL4_X86_Page_MapEPT(obj_cap(k), GEN_SLOT_EPT(pid), gpa, escritura ? seL4_ReadWrite : seL4_CanRead,
                                EPT_ATTR);
#else
    (void)k;
    (void)pid;
    (void)gpa;
    (void)escritura;
    return seL4_IllegalOperation;
#endif
}

/*
 * Garantiza la tabla *k de tipo t mapeada en raiz/dir. Un error de seL4 que
 * no es falta de memoria se registra.
 */
static enum os_status tabla(uint32_t *k, enum obj_tipo t, seL4_CPtr raiz, seL4_Word dir, const char *donde)
{
    enum os_status st;
    uint32_t nuevo;
    seL4_Error err;

    if (*k != 0)
        return OS_OK;
    if ((st = obj_nuevo(t, &nuevo)) != OS_OK)
        return st;
    err = mapear_tabla(t, nuevo, raiz, dir);
    if (err != seL4_NoError) {
        obj_soltar(nuevo);
        if (err != seL4_NotEnoughMemory)
            memoria_error(donde, err);
        return estado_de(err);
    }
    *k = nuevo;
    return OS_OK;
}

/* --- Proceso ------------------------------------------------------------------------ */

static volatile uint8_t *mapa_de(uint32_t pid)
{
    return (volatile uint8_t *)(MAPA_MEMORIA + (uint64_t)pid * OS2SEL4_PAGE_MAP_SIZE);
}

/* Fija los 2 bits de la página de gpa en el mapa del PID (solo invitado). */
static void mapa_poner(const struct mapeo_proc *m, uint64_t gpa, uint32_t bits)
{
    volatile uint8_t *b = &mapa_de(m->pid)[gpa / PAGINA / 4];
    uint32_t sh = (uint32_t)(gpa / PAGINA % 4) * 2;

    if (m->kind != MAPEO_INVITADO)
        return;
    *b = (uint8_t)((*b & ~(3u << sh)) | (bits << sh));
}

enum os_status mapeo_init(void)
{
    enum os_status st;
    uint32_t i;

    if ((st = tabla(&mapa_pd, OBJ_PD, GEN_SLOT_VSPACE, MAPA_MEMORIA, "PD del mapa en memoria")) != OS_OK)
        return st;
    for (i = 0; i < sizeof mapa_pt / sizeof mapa_pt[0]; i++) {
        if ((st = tabla(&mapa_pt[i], OBJ_PT, GEN_SLOT_VSPACE, MAPA_MEMORIA + (uint64_t)i * PT_BYTES,
                        "PT del mapa en memoria")) != OS_OK)
            return st;
    }
    return OS_OK;
}

/* Crea los 64 frames del mapa y los mapea en memoria y en la tarea. */
static enum os_status crear_mapa(struct mapeo_proc *m, uint32_t pid)
{
    uint64_t mem = MAPA_MEMORIA + (uint64_t)pid * OS2SEL4_PAGE_MAP_SIZE;
    enum os_status st;
    uint32_t i;
    seL4_Error err;

    if ((st = tabla(&m->mapa_pd, OBJ_PD, GEN_SLOT_PROC_VSPACE(pid), OS2SEL4_PAGE_MAP, "PD del mapa en la tarea")) !=
            OS_OK ||
        (st = tabla(&m->mapa_pt, OBJ_PT, GEN_SLOT_PROC_VSPACE(pid), OS2SEL4_PAGE_MAP, "PT del mapa en la tarea")) !=
            OS_OK)
        return st;
    for (i = 0; i < MAPEO_MAPA_FRAMES; i++) {
        uint32_t k;

        if ((st = obj_nuevo(OBJ_FRAME, &k)) != OS_OK)
            return st;
        err = seL4_X86_Page_Map(obj_cap(k), GEN_SLOT_VSPACE, mem + i * PAGINA, seL4_ReadWrite, HOST_ATTR);
        if (err == seL4_NoError)
            err = seL4_X86_Page_Map(obj_cap_host(k), GEN_SLOT_PROC_VSPACE(pid), OS2SEL4_PAGE_MAP + i * PAGINA,
                                    seL4_CanRead, HOST_ATTR);
        m->mapa[i] = k;   /* mapeo_destruir lo devuelve aunque el mapeo haya fallado */
        if (err != seL4_NoError) {
            memoria_error("mapa de páginas", err);
            return estado_de(err);
        }
    }
    return OS_OK;
}

enum os_status mapeo_crear(struct mapeo_proc *m, uint32_t pid, uint32_t kind)
{
    enum os_status st;
    uint32_t k;
    seL4_Error err;

    m->pid = pid;
    m->kind = kind;
    if (kind == MAPEO_NATIVO)
        return OS_OK;   /* las tablas del VSpace se crean al primer uso */
#ifndef CONFIG_VTX
    return OS_INTERNAL;   /* configuración A: sin EPT (memory.c responde NOT_SUPPORTED antes) */
#endif
    if ((st = obj_nuevo(OBJ_EPT_PDPT, &k)) != OS_OK)
        return st;
    /* Una ranura vacía o que no es una EPT asignada da un error distinto de falta de memoria. */
    err = mapear_tabla(OBJ_EPT_PDPT, k, GEN_SLOT_EPT(pid), 0);
    if (err != seL4_NoError) {
        obj_soltar(k);
        memoria_error("PDPT de la EPT", err);
        return estado_de(err);
    }
    m->ept_pdpt = k;
    return crear_mapa(m, pid);
}

/* Mapea el frame k en vaddr: EPT y ventana host (invitado) o VSpace de la tarea (nativo). */
static seL4_Error mapear_frame(const struct mapeo_proc *m, uint32_t k, uint64_t vaddr, int escritura)
{
    seL4_Error err;

    if (m->kind == MAPEO_NATIVO)
        return seL4_X86_Page_Map(obj_cap(k), GEN_SLOT_PROC_VSPACE(m->pid), vaddr,
                                 escritura ? seL4_ReadWrite : seL4_CanRead, HOST_ATTR);
    err = mapear_frame_ept(k, m->pid, (uint32_t)vaddr, escritura);
    if (err == seL4_NoError) {
        err = seL4_X86_Page_Map(obj_cap_host(k), GEN_SLOT_PROC_VSPACE(m->pid), OS2SEL4_GUEST_WINDOW + vaddr,
                                seL4_ReadWrite, HOST_ATTR);
        if (err != seL4_NoError)
            seL4_X86_Page_Unmap(obj_cap(k));
    }
    return err;
}

enum os_status mapeo_pagina(struct mapeo_proc *m, uint64_t vaddr, int escritura)
{
    uint64_t off = desplazamiento(m, vaddr), pt_ini = vaddr & ~(uint64_t)(PT_BYTES - 1);
    uint32_t g = (uint32_t)(off / PD_BYTES), pid = m->pid, k;
    uint16_t *r = &m->region[off / PT_BYTES];
    struct region *reg;
    enum os_status st;
    seL4_Error err;

    if (m->kind == MAPEO_NATIVO) {
        /* PD y PT en el VSpace de la tarea, en la dirección del proceso. */
        if ((st = tabla(&m->host_pd[g], OBJ_PD, GEN_SLOT_PROC_VSPACE(pid), vaddr & ~(uint64_t)(PD_BYTES - 1),
                        "PD del VSpace nativo")) != OS_OK)
            return st;
    } else if ((st = tabla(&m->ept_pd[g], OBJ_EPT_PD, GEN_SLOT_EPT(pid), (seL4_Word)g * PD_BYTES, "PD de la EPT")) !=
                   OS_OK ||
               (st = tabla(&m->host_pd[g], OBJ_PD, GEN_SLOT_PROC_VSPACE(pid),
                           OS2SEL4_GUEST_WINDOW + (seL4_Word)g * PD_BYTES, "PD de la ventana host")) != OS_OK) {
        return st;
    }
    if (*r == 0) {
        uint16_t i;

        if (!region_tomar(&i))
            return OS_QUOTA_EXCEEDED;
        regiones[i].ept_pt = regiones[i].host_pt = regiones[i].n = 0;
        *r = i + 1;
    }
    reg = &regiones[*r - 1];
    if (m->kind == MAPEO_NATIVO) {
        if ((st = tabla(&reg->host_pt, OBJ_PT, GEN_SLOT_PROC_VSPACE(pid), pt_ini, "PT del VSpace nativo")) != OS_OK)
            return st;
    } else if ((st = tabla(&reg->ept_pt, OBJ_EPT_PT, GEN_SLOT_EPT(pid), pt_ini, "PT de la EPT")) != OS_OK ||
               (st = tabla(&reg->host_pt, OBJ_PT, GEN_SLOT_PROC_VSPACE(pid), OS2SEL4_GUEST_WINDOW + pt_ini,
                           "PT de la ventana host")) != OS_OK) {
        return st;
    }
    if (reg->frame[(vaddr / PAGINA) % 512] != 0)
        return OS_INTERNAL;   /* quien llama nunca mapea dos veces la misma página */
    if ((st = obj_nuevo(OBJ_FRAME, &k)) != OS_OK)
        return st;
    err = mapear_frame(m, k, vaddr, escritura);
    if (err != seL4_NoError) {
        obj_soltar(k);
        memoria_error("mapear frame", err);
        return estado_de(err);
    }
    reg->frame[(vaddr / PAGINA) % 512] = k;
    reg->n++;
    mapa_poner(m, vaddr, OS2SEL4_PAGE_COMMITTED | (escritura ? OS2SEL4_PAGE_WRITABLE : 0));
    return OS_OK;
}

uint32_t mapeo_frame(const struct mapeo_proc *m, uint64_t vaddr)
{
    const struct region *reg = region_de(m, vaddr);

    return reg != NULL ? reg->frame[(vaddr / PAGINA) % 512] : 0;
}

/* Desmapea y devuelve el frame k; Revoke borra sus copias de la ventana de carga. */
static void soltar_frame(uint32_t k)
{
    seL4_X86_Page_Unmap(obj_cap(k));
    seL4_X86_Page_Unmap(obj_cap_host(k));
    seL4_CNode_Revoke(GEN_SLOT_CNODE, obj_cap_host(k), seL4_WordBits);
    obj_soltar(k);
}

void mapeo_quitar(struct mapeo_proc *m, uint64_t vaddr)
{
    struct region *reg = region_de(m, vaddr);
    uint32_t *f;

    if (reg == NULL || *(f = &reg->frame[(vaddr / PAGINA) % 512]) == 0)
        return;
    soltar_frame(*f);
    *f = 0;
    reg->n--;
    mapa_poner(m, vaddr, 0);
}

void mapeo_destruir(struct mapeo_proc *m)
{
    uint32_t r, i, g;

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
        desmapear_tabla(OBJ_EPT_PT, reg->ept_pt);
        desmapear_tabla(OBJ_PT, reg->host_pt);
        regiones_libres[n_regiones_libres++] = (uint16_t)(m->region[r] - 1);
        m->region[r] = 0;
    }
    for (g = 0; g < MAPEO_GB; g++) {
        desmapear_tabla(OBJ_EPT_PD, m->ept_pd[g]);
        desmapear_tabla(OBJ_PD, m->host_pd[g]);
        m->ept_pd[g] = m->host_pd[g] = 0;
    }
    desmapear_tabla(OBJ_EPT_PDPT, m->ept_pdpt);
    m->ept_pdpt = 0;
    /* Mapa de páginas: frames (que vuelven a usarse en cero) y tablas de la tarea. */
    for (i = 0; i < MAPEO_MAPA_FRAMES; i++) {
        if (m->mapa[i] != 0)
            soltar_frame(m->mapa[i]);
        m->mapa[i] = 0;
    }
    desmapear_tabla(OBJ_PT, m->mapa_pt);
    desmapear_tabla(OBJ_PD, m->mapa_pd);
    m->mapa_pt = m->mapa_pd = 0;
}

/* --- Ventana de carga --------------------------------------------------------------- */

/* Desmapea y borra la copia de la página p de la ventana. */
static void ventana_soltar(uint32_t p)
{
    seL4_X86_Page_Unmap(RANURA_VENTANA + p);
    seL4_CNode_Delete(GEN_SLOT_CNODE, RANURA_VENTANA + p, seL4_WordBits);
    ventana_pid[p] = 0;
}

enum os_status ventana_mapear(const struct mapeo_proc *m, uint64_t addr, uint64_t size, uint64_t *off)
{
    uint32_t n = (uint32_t)(size / PAGINA), p, ini = 0, libres = 0, i, pid = m->pid;
    enum os_status st;
    seL4_Error err;

    /* Primer hueco de n páginas contiguas. */
    for (p = 0; p < VENTANA_PAGINAS && libres < n; p++) {
        if (ventana_pid[p] != 0) {
            libres = 0;
        } else if (libres++ == 0) {
            ini = p;
        }
    }
    if (n == 0 || size > (uint64_t)VENTANA_PAGINAS * PAGINA || libres < n)
        return OS_QUOTA_EXCEEDED;
    if ((st = tabla(&ventana_pd, OBJ_PD, GEN_SLOT_PERSONALITY_VSPACE, OS2SEL4_LOAD_WINDOW, "PD de la ventana de carga")) !=
        OS_OK)
        return st;
    for (i = 0; i < n; i++) {
        uint32_t pag = ini + i, k = mapeo_frame(m, addr + i * PAGINA);
        uint64_t dir = OS2SEL4_LOAD_WINDOW + (uint64_t)pag * PAGINA;

        st = k == 0 ? OS_INVALID_ADDRESS
                    : tabla(&ventana_pt[pag / 512], OBJ_PT, GEN_SLOT_PERSONALITY_VSPACE, dir & ~(uint64_t)(PT_BYTES - 1),
                            "PT de la ventana de carga");
        if (st == OS_OK) {
            err = seL4_CNode_Copy(GEN_SLOT_CNODE, RANURA_VENTANA + pag, seL4_WordBits, GEN_SLOT_CNODE, obj_cap_host(k),
                                  seL4_WordBits, seL4_ReadWrite);
            if (err == seL4_NoError) {
                err = seL4_X86_Page_Map(RANURA_VENTANA + pag, GEN_SLOT_PERSONALITY_VSPACE, dir, seL4_ReadWrite, HOST_ATTR);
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
