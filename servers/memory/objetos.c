/*
 * Objects of the memory server (Spec S5; D-54, D-83). See objetos.h.
 *
 * Objects are created with a watermark over the pool Untypeds, in order: when
 * one runs out the next one is used. They are never destroyed; freed ones
 * wait in the list of their type. A reused frame is zeroed by mapping it
 * briefly in the memory VSpace (ZERO_VADDR); freshly created frames already
 * come zeroed from the kernel.
 */

#include <sel4/sel4.h>

#include "arch.h"
#include "objetos.h"
#include "kal42_boot.h"
#include "sel4arch.h"

/* Temporary mapping to zero frames, outside the S3 regions. */
#define ZERO_VADDR 0x0000003000000000ull
#define PAGINA 4096u

static struct {
    seL4_CPtr primera;   /* slot of the first pool Untyped */
    uint32_t n, actual;  /* pool Untypeds and the one in use */
    uint64_t bytes;      /* pool bytes */
    uint64_t usados;     /* bytes handed out from the one in use (vmctl.pool_stats, Spec S10, R4) */
} pool;

static uint32_t creados = 1;           /* object 0 is not used */
static uint32_t libres[OBJ_NTIPOS];    /* head of every free list (0 = empty) */
static uint32_t n_libres[OBJ_NTIPOS];
static uint32_t frames_usados;
static uint32_t creados_de[OBJ_NTIPOS];   /* created from the pool, per type */

static uint32_t siguiente[OBJ_MAX];
static uint8_t tipo_de[OBJ_MAX];
static uint8_t refs[OBJ_MAX];          /* frames: reference count (D-83) */

void memoria_error(const char *donde, seL4_Error err)
{
    kal42_puts("memoria: error de seL4 ");
    kal42_put_dec(err);
    kal42_puts(" en ");
    kal42_puts(donde);
    kal42_puts("\n");
}

enum os_status estado_de(seL4_Error err)
{
    return err == seL4_NotEnoughMemory ? OS_NO_MEMORY : OS_INTERNAL;
}

/* Creates an object of type t in the destination slot from the pool. */
static seL4_Error crear(enum obj_tipo t, seL4_CPtr destino)
{
    while (pool.actual < pool.n) {
        seL4_Error err = seL4_Untyped_Retype(pool.primera + pool.actual, arch_obj_type(t), 0, GEN_SLOT_CNODE, 0, 0,
                                             destino, 1);

        if (err != seL4_NotEnoughMemory) {
            if (err == seL4_NoError)
                pool.usados += PAGINA;
            return err;
        }
        pool.actual++;
        pool.usados = 0;
    }
    return seL4_NotEnoughMemory;
}

/* Zeroes frame k (unmapped) through the temporary mapping. */
static seL4_Error poner_en_cero(uint32_t k)
{
    seL4_Error err = sel4arch_page_map(obj_cap(k), GEN_SLOT_VSPACE, ZERO_VADDR, seL4_ReadWrite);
    volatile uint64_t *p = (volatile uint64_t *)ZERO_VADDR;
    unsigned i;

    if (err != seL4_NoError)
        return err;
    for (i = 0; i < PAGINA / sizeof *p; i++)
        p[i] = 0;
    return sel4arch_page_unmap(obj_cap(k));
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
            return OS_NO_MEMORY;   /* slots exhausted (fixed limit; NO_MEMORY since Spec S10, R4, D-211) */
        nuevo = creados;
        err = crear(t, obj_cap(nuevo));
        if (err == seL4_NoError && t == OBJ_FRAME)
            err = seL4_CNode_Copy(GEN_SLOT_CNODE, obj_cap_host(nuevo), seL4_WordBits, GEN_SLOT_CNODE, obj_cap(nuevo),
                                  seL4_WordBits, seL4_AllRights);
        if (err != seL4_NoError) {
            /* Without the copy the object is not used; its memory stays in the Untyped. */
            seL4_CNode_Delete(GEN_SLOT_CNODE, obj_cap(nuevo), seL4_WordBits);
            if (err != seL4_NotEnoughMemory)
                memoria_error("crear objeto", err);
            return estado_de(err);
        }
        creados++;
        creados_de[t]++;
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
    /* Frames in the free list plus those that can still be created (pool and slots). */
    uint64_t restantes = pool.bytes / PAGINA - (creados - 1);
    uint64_t ranuras = OBJ_MAX - creados;

    return n_libres[OBJ_FRAME] + (restantes < ranuras ? restantes : ranuras);
}

void obj_pool(uint32_t *actual, uint32_t *total, uint64_t *bytes, uint64_t *usados)
{
    *actual = pool.actual;
    *total = pool.n;
    *bytes = pool.actual < pool.n && pool.actual < KAL42_POOL_MAX ? 1ull << kal42_boot()->pool_bits[pool.actual] : 0;
    *usados = pool.usados;
}

void obj_capacidad(uint64_t *pool_paginas, uint64_t *objetos)
{
    *pool_paginas = pool.bytes / PAGINA;
    *objetos = OBJ_MAX - 1;   /* object 0 is not used */
}

uint64_t obj_frames_usados(void)
{
    return frames_usados;
}

void obj_conteo(enum obj_tipo t, uint32_t *creados_t, uint32_t *retenidos)
{
    *creados_t = creados_de[t];
    *retenidos = n_libres[t];
}

enum os_status obj_init(void)
{
    const struct kal42_boot *b = kal42_boot();
    enum os_status st;
    uint32_t t2, t1;
    seL4_Error err;

    pool.primera = b->pool_first_slot;
    pool.n = (uint32_t)b->pool_count;
    pool.bytes = b->pool_bytes;
    /* Permanent tables of the temporary mapping in the memory VSpace. */
    if ((st = obj_nuevo(OBJ_HOST_TABLE_2, &t2)) != OS_OK || (st = obj_nuevo(OBJ_HOST_TABLE_1, &t1)) != OS_OK)
        return st;
    err = arch_table_map(OBJ_HOST_TABLE_2, obj_cap(t2), GEN_SLOT_VSPACE, ZERO_VADDR);
    if (err == seL4_NoError)
        err = arch_table_map(OBJ_HOST_TABLE_1, obj_cap(t1), GEN_SLOT_VSPACE, ZERO_VADDR);
    if (err != seL4_NoError) {
        memoria_error("mapeo temporal", err);
        return estado_de(err);
    }
    return OS_OK;
}
