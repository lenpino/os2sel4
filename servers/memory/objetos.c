/*
 * Objetos del servidor de memoria (Spec S5; D-54, D-83). Ver objetos.h.
 *
 * Los objetos se crean con una marca de agua sobre los Untyped del pool, en
 * orden: cuando uno se agota se pasa al siguiente. Nunca se destruyen; los
 * liberados esperan en la lista de su tipo. Un frame reutilizado se pone en
 * cero mapeándolo un momento en el VSpace de memoria (ZERO_VADDR); los
 * frames recién creados ya vienen en cero del kernel.
 */

#include <sel4/sel4.h>

#include "objetos.h"
#include "os2sel4_boot.h"

/* Mapeo temporal para poner frames en cero, fuera de las regiones de S3. */
#define ZERO_VADDR 0x0000003000000000ull
#define PAGINA 4096u

static struct {
    seL4_CPtr primera;   /* ranura del primer Untyped del pool */
    uint32_t n, actual;  /* Untyped del pool y el que se está usando */
    uint64_t bytes;      /* bytes del pool */
} pool;

static uint32_t creados = 1;           /* el objeto 0 no se usa */
static uint32_t libres[OBJ_NTIPOS];    /* cabeza de cada lista libre (0 = vacía) */
static uint32_t n_libres[OBJ_NTIPOS];
static uint32_t frames_usados;

static uint32_t siguiente[OBJ_MAX];
static uint8_t tipo_de[OBJ_MAX];
static uint8_t refs[OBJ_MAX];          /* frames: conteo de referencias (D-83) */

void memoria_error(const char *donde, seL4_Error err)
{
    os2sel4_puts("memoria: error de seL4 ");
    os2sel4_put_dec(err);
    os2sel4_puts(" en ");
    os2sel4_puts(donde);
    os2sel4_puts("\n");
}

enum os_status estado_de(seL4_Error err)
{
    return err == seL4_NotEnoughMemory ? OS_NO_MEMORY : OS_INTERNAL;
}

static seL4_Word tipo_sel4(enum obj_tipo t)
{
    switch (t) {
#ifdef CONFIG_VTX
    case OBJ_EPT_PDPT:
        return seL4_X86_EPTPDPTObject;
    case OBJ_EPT_PD:
        return seL4_X86_EPTPDObject;
    case OBJ_EPT_PT:
        return seL4_X86_EPTPTObject;
#endif
    case OBJ_PD:
        return seL4_X86_PageDirectoryObject;
    case OBJ_PT:
        return seL4_X86_PageTableObject;
    default:
        return seL4_X86_4K;
    }
}

/* Crea un objeto de tipo t en la ranura destino desde el pool. */
static seL4_Error crear(enum obj_tipo t, seL4_CPtr destino)
{
    while (pool.actual < pool.n) {
        seL4_Error err = seL4_Untyped_Retype(pool.primera + pool.actual, tipo_sel4(t), 0, GEN_SLOT_CNODE, 0, 0,
                                             destino, 1);

        if (err != seL4_NotEnoughMemory)
            return err;
        pool.actual++;
    }
    return seL4_NotEnoughMemory;
}

/* Pone en cero el frame k (sin mapear) por el mapeo temporal. */
static seL4_Error poner_en_cero(uint32_t k)
{
    seL4_Error err = seL4_X86_Page_Map(obj_cap(k), GEN_SLOT_VSPACE, ZERO_VADDR, seL4_ReadWrite,
                                       seL4_X86_Default_VMAttributes);
    volatile uint64_t *p = (volatile uint64_t *)ZERO_VADDR;
    unsigned i;

    if (err != seL4_NoError)
        return err;
    for (i = 0; i < PAGINA / sizeof *p; i++)
        p[i] = 0;
    return seL4_X86_Page_Unmap(obj_cap(k));
}

enum os_status obj_nuevo(enum obj_tipo t, uint32_t *k)
{
    seL4_Error err;
    uint32_t nuevo;

    if (libres[t] != 0) {
        nuevo = libres[t];
        if (t == OBJ_FRAME && (err = poner_en_cero(nuevo)) != seL4_NoError) {
            memoria_error("poner en cero", err);
            return estado_de(err);
        }
        libres[t] = siguiente[nuevo];
        n_libres[t]--;
    } else {
        if (creados == OBJ_MAX)
            return OS_QUOTA_EXCEEDED;   /* ranuras agotadas (límite fijo) */
        nuevo = creados;
        err = crear(t, obj_cap(nuevo));
        if (err == seL4_NoError && t == OBJ_FRAME)
            err = seL4_CNode_Copy(GEN_SLOT_CNODE, obj_cap_host(nuevo), seL4_WordBits, GEN_SLOT_CNODE, obj_cap(nuevo),
                                  seL4_WordBits, seL4_AllRights);
        if (err != seL4_NoError) {
            /* Sin la copia el objeto no se usa; su memoria queda en el Untyped. */
            seL4_CNode_Delete(GEN_SLOT_CNODE, obj_cap(nuevo), seL4_WordBits);
            if (err != seL4_NotEnoughMemory)
                memoria_error("crear objeto", err);
            return estado_de(err);
        }
        creados++;
        tipo_de[nuevo] = (uint8_t)t;
    }
    siguiente[nuevo] = 0;
    if (t == OBJ_FRAME) {
        refs[nuevo] = 1;
        frames_usados++;
    }
    *k = nuevo;
    return OS_OK;
}

void obj_soltar(uint32_t k)
{
    uint32_t t;

    if (k == 0 || k >= creados)
        return;
    t = tipo_de[k];
    if (t == OBJ_FRAME) {
        if (refs[k] == 0 || --refs[k] != 0)
            return;
        frames_usados--;
    }
    siguiente[k] = libres[t];
    libres[t] = k;
    n_libres[t]++;
}

uint64_t obj_frames_libres(void)
{
    /* Frames en la lista libre más los que aún se pueden crear (pool y ranuras). */
    uint64_t restantes = pool.bytes / PAGINA - (creados - 1);
    uint64_t ranuras = OBJ_MAX - creados;

    return n_libres[OBJ_FRAME] + (restantes < ranuras ? restantes : ranuras);
}

uint64_t obj_frames_usados(void)
{
    return frames_usados;
}

enum os_status obj_init(void)
{
    const struct os2sel4_boot *b = os2sel4_boot();
    enum os_status st;
    uint32_t pd, pt;
    seL4_Error err;

    pool.primera = b->pool_first_slot;
    pool.n = (uint32_t)b->pool_count;
    pool.bytes = b->pool_bytes;
    /* Tablas permanentes del mapeo temporal en el VSpace de memoria. */
    if ((st = obj_nuevo(OBJ_PD, &pd)) != OS_OK || (st = obj_nuevo(OBJ_PT, &pt)) != OS_OK)
        return st;
    err = seL4_X86_PageDirectory_Map(obj_cap(pd), GEN_SLOT_VSPACE, ZERO_VADDR, seL4_X86_Default_VMAttributes);
    if (err == seL4_NoError)
        err = seL4_X86_PageTable_Map(obj_cap(pt), GEN_SLOT_VSPACE, ZERO_VADDR, seL4_X86_Default_VMAttributes);
    if (err != seL4_NoError) {
        memoria_error("mapeo temporal", err);
        return estado_de(err);
    }
    return OS_OK;
}
