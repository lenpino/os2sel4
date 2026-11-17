/*
 * LDT of the process (Spec H6b, R3; D-275, D-277). See ldt.h.
 */

#include "ldt.h"

/* Access byte: P = 1, DPL = 3, S = 1 and the type with the accessed bit (D-15). */
#define ACCESO_DATOS 0xF3u     /* data, write */
#define ACCESO_LECTURA 0xF1u   /* data, read only */
#define ACCESO_CODIGO 0xFBu    /* code, execute and read */

uint32_t ldt_acceso(enum ldt_clase c)
{
    return c == LDT_CODIGO ? ACCESO_CODIGO : c == LDT_LECTURA ? ACCESO_LECTURA : ACCESO_DATOS;
}

uint64_t ldt_descriptor(uint32_t t, uint32_t dir, uint32_t tam, uint32_t acceso)
{
    uint64_t base = (uint64_t)t * LDT_TILE, fin = (uint64_t)dir + tam;
    uint32_t limite;

    /* D-275 (2): the bytes of the object in the tile, minus one, from the tile base. */
    if (fin > base + LDT_TILE)
        fin = base + LDT_TILE;
    limite = (uint32_t)(fin - base - 1);
    return (uint64_t)(limite & 0xFFFFu) | (base & 0xFFFFFFu) << 16 | (uint64_t)(acceso & 0xFFu) << 40 |
           (uint64_t)(base >> 24) << 56;
}

int ldt_tiles(uint32_t dir, uint32_t tam, uint32_t *primero, uint32_t *ultimo)
{
    uint64_t fin = (uint64_t)dir + tam;

    if (tam == 0 || dir >= LDT_REGION)
        return 0;
    if (fin > LDT_REGION)
        fin = LDT_REGION;
    *primero = dir / LDT_TILE;
    *ultimo = (uint32_t)((fin - 1) / LDT_TILE);
    return 1;
}

static void tomar(struct ldt *l)
{
    while (__atomic_exchange_n(&l->cerrojo, 1u, __ATOMIC_ACQUIRE) != 0)
        l->ceder();
}

static void soltar(struct ldt *l)
{
    __atomic_store_n(&l->cerrojo, 0u, __ATOMIC_RELEASE);
}

static uint64_t ahora(const struct ldt *l)
{
    return l->reloj != 0 ? l->reloj() : 0;
}

/* The only use of ldt_ventana (A8.2): one aligned 8-byte write per descriptor, with the lock held. */
static void ldt_escribir_tiles(struct ldt *l, uint32_t dir, uint32_t tam, uint32_t acceso)
{
    uint32_t t, primero, ultimo;

    if (!ldt_tiles(dir, tam, &primero, &ultimo))
        return;
    for (t = primero; t <= ultimo; t++)
        l->ldt_ventana[t] = acceso != 0 ? ldt_descriptor(t, dir, tam, acceso) : 0;
}

void ldt_publicar(struct ldt *l, uint32_t dir, uint32_t tam, enum ldt_clase c)
{
    uint64_t t0;

    /* D-278 (1): the limit is that of the committed size, whole pages. */
    tam = tam > 0xFFFFF000u ? 0xFFFFF000u : (tam + 0xFFFu) & ~0xFFFu;
    tomar(l);
    t0 = ahora(l);
    ldt_escribir_tiles(l, dir, tam, ldt_acceso(c));
    t0 = ahora(l) - t0;
    if (t0 > l->max_publicar)
        l->max_publicar = t0;
    soltar(l);
}

void ldt_retirar(struct ldt *l, uint32_t dir, uint32_t tam)
{
    uint64_t t0;

    tomar(l);
    t0 = ahora(l);
    ldt_escribir_tiles(l, dir, tam, 0);
    t0 = ahora(l) - t0;
    if (t0 > l->max_retirar)
        l->max_retirar = t0;
    soltar(l);
}

int ldt_publicar_lista(struct ldt *l, const struct ldt_objeto *e, uint32_t n)
{
    uint32_t i;
    int r = 0;

    tomar(l);
    for (i = 0; i < n; i++) {
        const struct ldt_objeto *o = &e[i];

        if (o->indice < l->cursor)
            continue;   /* published by another thread, or already retired */
        ldt_escribir_tiles(l, o->dir, o->tam, ldt_acceso((enum ldt_clase)o->clase));
        l->cursor = o->indice + 1;
        if (o->dueno == 0)
            continue;
        if (o->dueno >= LDT_DUENOS || l->n_propios[o->dueno] == LDT_PROPIOS) {
            r = 1;
            continue;
        }
        l->propios[o->dueno][l->n_propios[o->dueno]++] = *o;
    }
    soltar(l);
    return r;
}

void ldt_retirar_hilo(struct ldt *l, uint32_t tid)
{
    uint32_t i;

    if (tid == 0 || tid >= LDT_DUENOS)
        return;   /* the objects of the process stay with the space */
    tomar(l);
    for (i = 0; i < l->n_propios[tid]; i++)
        ldt_escribir_tiles(l, l->propios[tid][i].dir, l->propios[tid][i].tam, 0);
    l->n_propios[tid] = 0;
    soltar(l);
}
