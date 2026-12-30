/*
 * PFS of the volume bootfs (Spec H7, R1). See bootfs.h.
 */

#include "bootfs.h"

#include "cpio.h"

/* The attributes of a file of the bootfs (Spec H10, H10b). */
#define BOOTFS_ATTR (FILES_ATTR_READONLY | FILES_ATTR_ARCHIVE)

static const struct files_capacidades capacidades_bootfs = {
    .solo_lectura = 1,
    .conservacion = FILES_CONSERVA_ESCRITO,
    .comparacion = FILES_COMPARA_ASCII,
    .nombre_max = 255u,
    .tam_max = UINT32_MAX,
};

/* An entry of the root of the archive: a name without «/». */
static int en_raiz(const struct cpio_entry *e)
{
    size_t i;

    for (i = 0; i < e->name_len; i++) {
        if (e->name[i] == '/')
            return 0;
    }
    return e->name_len > 0;
}

/* The entry whose header is at id (an id that buscar gave). */
static int entrada(const struct files_bootfs *b, uint32_t id, struct cpio_entry *e)
{
    size_t pos = id;

    return cpio_next(b->cpio, b->len, &pos, e) == 1;
}

/* Spec H10, H10b: the volume has only its root, so dir is always FILES_ROOT. */
static enum os_status buscar(void *ctx, uint32_t dir, const char *n, uint32_t largo, uint32_t *id, uint32_t *attr)
{
    const struct files_bootfs *b = ctx;
    struct cpio_entry e;
    size_t pos = 0, antes = 0;

    if (dir != FILES_ROOT)
        return OS_NOT_FOUND;   /* not reached: buscar never gives a directory */
    while (cpio_next(b->cpio, b->len, &pos, &e) == 1) {
        if (en_raiz(&e) && antes <= UINT32_MAX &&
            files_nombres_iguales(capacidades_bootfs.comparacion, e.name, (uint32_t)e.name_len, n, largo)) {
            *id = (uint32_t)antes;
            *attr = BOOTFS_ATTR;
            return OS_OK;
        }
        antes = pos;
    }
    return OS_NOT_FOUND;
}

/*
 * Enumeration (Spec H10, H10b; D-344, 4): the entries of the root of the
 * archive in its order; the cursor is the offset of the next header. Every
 * file is read-only, as the volume (inferred, not observed: the bootfs is of
 * os2sel4 only), without a date; its space is its size.
 */
static enum os_status list(void *ctx, uint32_t dir, uint32_t *cursor, struct files_entry *e, uint32_t *end)
{
    const struct files_bootfs *b = ctx;
    struct cpio_entry c;
    size_t pos = *cursor;
    uint32_t i;

    *end = 1;
    while (dir == FILES_ROOT && cpio_next(b->cpio, b->len, &pos, &c) == 1) {
        if (!en_raiz(&c) || c.name_len > FILES_ENTRY_NAME_MAX || pos > UINT32_MAX)
            continue;
        e->attr = BOOTFS_ATTR;
        e->size = c.size;
        e->allocated = c.size;
        e->valid = 0;
        e->written = 0;
        e->name_len = (uint32_t)c.name_len;
        for (i = 0; i < e->name_len; i++)
            e->name[i] = c.name[i];
        *cursor = (uint32_t)pos;
        *end = 0;
        break;
    }
    return OS_OK;
}

/* pfs.h (Spec SG, R2): what list shows of the file; the archive gives no time. */
static enum os_status stat(void *ctx, uint32_t id, struct files_stat *s)
{
    struct cpio_entry e;

    s->attr = BOOTFS_ATTR;
    s->valid = 0;
    s->size = s->allocated = entrada(ctx, id, &e) ? e.size : 0;
    s->created = s->accessed = s->written = 0;
    return OS_OK;
}

static uint64_t tam(void *ctx, uint32_t id)
{
    struct cpio_entry e;

    return entrada(ctx, id, &e) ? e.size : 0;
}

static enum os_status leer(void *ctx, uint32_t id, uint64_t pos, uint8_t *buf, uint32_t n)
{
    struct cpio_entry e;
    uint32_t i;

    if (!entrada(ctx, id, &e) || pos > e.size || n > e.size - pos)
        return OS_OK;   /* not reached: the LFS asks within the size (pfs.h) */
    for (i = 0; i < n; i++)
        buf[i] = e.data[pos + i];   /* a copy: the LFS never sees the archive (D-283) */
    return OS_OK;
}

static enum os_status libre(void *ctx, uint64_t *bytes)
{
    (void)ctx;
    *bytes = 0;
    return OS_OK;
}

void files_bootfs_init(struct files_bootfs *b, const uint8_t *cpio, size_t len)
{
    b->cpio = cpio;
    b->len = len;
}

void files_bootfs_pfs(struct files_bootfs *b, struct files_pfs *pfs)
{
    pfs->cap = &capacidades_bootfs;
    pfs->ctx = b;
    pfs->unit = 1u;   /* read-only: it never grows a file */
    pfs->buscar = buscar;
    pfs->crear = 0;
    pfs->entry_fits = 0;
    pfs->make_dir = 0;
    pfs->empty = 0;
    pfs->parent = 0;   /* only the root */
    pfs->quitar = 0;
    pfs->tam = tam;
    pfs->leer = leer;
    pfs->crecer = 0;
    pfs->truncar = 0;
    pfs->escribir = 0;
    pfs->libre = libre;
    pfs->list = list;
    pfs->stat = stat;
    pfs->can_unlink = 0;   /* read-only: no file is removed */
    pfs->rename = 0;
    pfs->set_stat = 0;
    pfs->release = 0;   /* an offset in the archive stays valid */
}
