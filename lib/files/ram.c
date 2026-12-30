/*
 * PFS of the volume ram (Spec H7, R1). See ram.h.
 */

#include "ram.h"

static const struct files_capacidades capacidades_ram = {
    .solo_lectura = 0,
    .conservacion = FILES_CONSERVA_ESCRITO,
    .comparacion = FILES_COMPARA_ASCII,
    .nombre_max = FILES_NOMBRE_MAX,
    .tam_max = UINT64_MAX,
    .remove_in_use = 0,   /* the identity is the index, which a new file takes */
};

/* --- Blocks ------------------------------------------------------------------- */

static uint8_t *bloque(struct files_ram *r, uint32_t b)
{
    return r->datos + (uint64_t)b * FILES_BLOQUE;
}

static void poner_cero(uint8_t *p, uint32_t n)
{
    while (n--)
        *p++ = 0;
}

static void copiar(uint8_t *d, const uint8_t *s, uint32_t n)
{
    while (n--)
        *d++ = *s++;
}

/* Block k of the chain of a, or FILES_NADA. */
static uint32_t bloque_k(const struct files_ram *r, const struct files_archivo *a, uint32_t k)
{
    uint32_t b = a->primero;

    while (k-- && b != FILES_NADA)
        b = r->sig[b];
    return b;
}

/* Grows the chain of a to nb blocks, in zero; 0 if there are no free blocks (nothing changes). */
static int crecer_cadena(struct files_ram *r, struct files_archivo *a, uint32_t nb)
{
    uint32_t ultimo, i, falta = nb > a->bloques ? nb - a->bloques : 0, b = r->libre;

    for (i = 0; i < falta; i++) {
        if (b == FILES_NADA)
            return 0;
        b = r->sig[b];
    }
    ultimo = a->bloques ? bloque_k(r, a, a->bloques - 1) : FILES_NADA;
    while (falta--) {
        b = r->libre;
        r->libre = r->sig[b];
        r->sig[b] = FILES_NADA;
        poner_cero(bloque(r, b), FILES_BLOQUE);
        if (ultimo == FILES_NADA)
            a->primero = b;
        else
            r->sig[ultimo] = b;
        ultimo = b;
        a->bloques++;
    }
    return 1;
}

/* Frees every block of a. */
static void vaciar_cadena(struct files_ram *r, struct files_archivo *a)
{
    uint32_t b = a->primero, s;

    while (b != FILES_NADA) {
        s = r->sig[b];
        r->sig[b] = r->libre;
        r->libre = b;
        b = s;
    }
    a->primero = FILES_NADA;
    a->bloques = 0;
}

static uint32_t bloques_para(uint64_t tam)
{
    return (uint32_t)((tam + FILES_BLOQUE - 1) / FILES_BLOQUE);
}

/* Position in the file: block of the chain and offset in it. The blocks exist. */
static uint32_t ubicar(const struct files_ram *r, const struct files_archivo *a, uint64_t pos, uint32_t *en)
{
    *en = (uint32_t)(pos % FILES_BLOQUE);
    return bloque_k(r, a, (uint32_t)(pos / FILES_BLOQUE));
}

/* --- Interface ------------------------------------------------------------------ */

/* Spec H10, H10b: the volume has only its root, so dir is always FILES_ROOT. */
static enum os_status buscar(void *ctx, uint32_t dir, const char *n, uint32_t largo, uint32_t *id, uint32_t *attr)
{
    struct files_ram *r = ctx;
    uint32_t i;

    if (dir != FILES_ROOT)
        return OS_NOT_FOUND;   /* not reached: buscar never gives a directory */
    for (i = 0; i < FILES_MAX_ARCHIVOS; i++) {
        const struct files_archivo *a = &r->arch[i];

        if (a->usado && files_nombres_iguales(capacidades_ram.comparacion, a->nombre, a->largo, n, largo)) {
            *id = i;
            *attr = FILES_ATTR_ARCHIVE;
            return OS_OK;
        }
    }
    return OS_NOT_FOUND;
}

static enum os_status crear(void *ctx, uint32_t dir, const char *n, uint32_t largo, uint64_t keep, uint32_t *id)
{
    struct files_ram *r = ctx;
    struct files_archivo *a;
    uint32_t i;

    (void)dir;   /* FILES_ROOT: the only directory */
    (void)keep;  /* it never grows */
    for (i = 0; i < FILES_MAX_ARCHIVOS && r->arch[i].usado; i++)
        ;
    if (i == FILES_MAX_ARCHIVOS)
        return OS_NO_MEMORY;
    a = &r->arch[i];
    a->usado = 1;
    a->largo = largo;
    copiar((uint8_t *)a->nombre, (const uint8_t *)n, largo);   /* the form written (D-282) */
    a->tam = 0;
    a->primero = FILES_NADA;
    a->bloques = 0;
    *id = i;
    return OS_OK;
}

/* pfs.h (Spec SG, R3): the form written, as in crear. */
static enum os_status rename(void *ctx, uint32_t id, const char *n, uint32_t largo)
{
    struct files_ram *r = ctx;

    r->arch[id].largo = largo;
    copiar((uint8_t *)r->arch[id].nombre, (const uint8_t *)n, largo);
    return OS_OK;
}

static enum os_status truncar(void *ctx, uint32_t id)
{
    struct files_ram *r = ctx;
    struct files_archivo *a = &r->arch[id];

    vaciar_cadena(r, a);
    r->usado -= a->tam;
    a->tam = 0;
    return OS_OK;
}

static enum os_status quitar(void *ctx, uint32_t id)
{
    struct files_ram *r = ctx;

    truncar(ctx, id);
    r->arch[id].usado = 0;
    return OS_OK;
}

static uint64_t tam(void *ctx, uint32_t id)
{
    const struct files_ram *r = ctx;

    return r->arch[id].tam;
}

static enum os_status leer(void *ctx, uint32_t id, uint64_t pos, uint8_t *dst, uint32_t n)
{
    struct files_ram *r = ctx;
    const struct files_archivo *a = &r->arch[id];
    uint32_t en, b = ubicar(r, a, pos, &en), m;

    while (n > 0 && b != FILES_NADA) {
        m = FILES_BLOQUE - en < n ? FILES_BLOQUE - en : n;
        copiar(dst, bloque(r, b) + en, m);
        dst += m;
        n -= m;
        en = 0;
        b = r->sig[b];
    }
    return OS_OK;
}

static enum os_status crecer(void *ctx, uint32_t id, uint64_t nuevo)
{
    struct files_ram *r = ctx;
    struct files_archivo *a = &r->arch[id];

    if (nuevo <= a->tam)
        return OS_OK;
    if (!crecer_cadena(r, a, bloques_para(nuevo)))
        return OS_NO_MEMORY;
    r->usado += nuevo - a->tam;
    a->tam = nuevo;
    return OS_OK;
}

static enum os_status escribir(void *ctx, uint32_t id, uint64_t pos, const uint8_t *src, uint32_t n)
{
    struct files_ram *r = ctx;
    const struct files_archivo *a = &r->arch[id];
    uint32_t en, b = ubicar(r, a, pos, &en), m;

    while (n > 0 && b != FILES_NADA) {
        m = FILES_BLOQUE - en < n ? FILES_BLOQUE - en : n;
        copiar(bloque(r, b) + en, src, m);
        src += m;
        n -= m;
        en = 0;
        b = r->sig[b];
    }
    return OS_OK;
}

static enum os_status libre(void *ctx, uint64_t *bytes)
{
    const struct files_ram *r = ctx;

    *bytes = r->limite - r->usado;
    return OS_OK;
}

/*
 * Enumeration (Spec H10, H10b; D-344, 4): the files of the root in the order
 * of their entries; the cursor is the index of the entry. Every file has the
 * attribute FILES_ATTR_ARCHIVE and no date (inferred: the volume is of
 * os2sel4 only, nothing was observed); its space is its blocks.
 */
static enum os_status list(void *ctx, uint32_t dir, uint32_t *cursor, struct files_entry *e, uint32_t *end)
{
    const struct files_ram *r = ctx;
    uint32_t i;

    *end = 1;
    for (i = *cursor; dir == FILES_ROOT && i < FILES_MAX_ARCHIVOS; i++) {
        const struct files_archivo *a = &r->arch[i];

        if (!a->usado)
            continue;
        e->attr = FILES_ATTR_ARCHIVE;
        e->size = a->tam;
        e->allocated = (uint64_t)a->bloques * FILES_BLOQUE;
        e->valid = 0;
        e->written = 0;
        e->name_len = a->largo;
        copiar((uint8_t *)e->name, (const uint8_t *)a->nombre, a->largo);
        *cursor = i + 1;
        *end = 0;
        break;
    }
    return OS_OK;
}

/* pfs.h (Spec SG, R2): what list shows of the file; the volume keeps no time. */
static enum os_status stat(void *ctx, uint32_t id, struct files_stat *s)
{
    const struct files_ram *r = ctx;

    s->attr = FILES_ATTR_ARCHIVE;
    s->valid = 0;
    s->size = r->arch[id].tam;
    s->allocated = (uint64_t)r->arch[id].bloques * FILES_BLOQUE;
    s->created = s->accessed = s->written = 0;
    return OS_OK;
}

/* --- Init ------------------------------------------------------------------------ */

void files_ram_init(struct files_ram *r, uint64_t limite, uint8_t *datos, uint32_t *sig)
{
    uint32_t i;

    for (i = 0; i < FILES_MAX_ARCHIVOS; i++) {
        r->arch[i].usado = 0;
        r->arch[i].primero = FILES_NADA;
        r->arch[i].bloques = 0;
        r->arch[i].tam = 0;
    }
    r->datos = datos;
    r->sig = sig;
    r->nbloques = FILES_BLOQUES(limite);
    for (i = 0; i < r->nbloques; i++)
        sig[i] = i + 1 < r->nbloques ? i + 1 : FILES_NADA;
    r->libre = r->nbloques ? 0 : FILES_NADA;
    r->limite = limite;
    r->usado = 0;
}

void files_ram_pfs(struct files_ram *r, struct files_pfs *pfs)
{
    pfs->cap = &capacidades_ram;
    pfs->ctx = r;
    pfs->unit = 1u;   /* the limit counts bytes of data (ram.h) */
    pfs->buscar = buscar;
    pfs->crear = crear;
    pfs->entry_fits = 0;   /* its table does not grow */
    pfs->make_dir = 0;     /* only the root (D-352, 10) */
    pfs->empty = 0;
    pfs->parent = 0;
    pfs->quitar = quitar;
    pfs->tam = tam;
    pfs->leer = leer;
    pfs->crecer = crecer;
    pfs->truncar = truncar;
    pfs->escribir = escribir;
    pfs->libre = libre;
    pfs->list = list;
    pfs->stat = stat;
    pfs->can_unlink = 0;   /* an entry has nothing else */
    pfs->rename = rename;
    pfs->set_stat = 0;     /* the volume keeps no attributes nor times */
    pfs->release = 0;   /* an index stays valid while the file exists */
}

const struct files_archivo *files_ram_archivo(const struct files_ram *r, uint32_t id)
{
    return id < FILES_MAX_ARCHIVOS && r->arch[id].usado ? &r->arch[id] : 0;
}
