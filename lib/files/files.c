/*
 * Logical file system of the files server (Spec S12, R2; Spec H7, R1; D-254 to
 * D-256, D-280 to D-283, D-289). See files.h.
 */

#include "files.h"

/* --- Names (D-282) ------------------------------------------------------------------ */

static char ascii_mayuscula(char c)
{
    return c >= 'a' && c <= 'z' ? (char)(c - 'a' + 'A') : c;
}

int files_nombres_iguales(uint32_t comparacion, const char *a, uint32_t la, const char *b, uint32_t lb)
{
    uint32_t i;

    if (la != lb)
        return 0;
    for (i = 0; i < la; i++) {
        if (comparacion == FILES_COMPARA_ASCII ? ascii_mayuscula(a[i]) != ascii_mayuscula(b[i]) : a[i] != b[i])
            return 0;
    }
    return 1;
}

/* --- Init and volumes ----------------------------------------------------------------- */

void files_init(struct files_fs *fs, uint32_t *vigente, struct files_reserva *reserva, uint32_t max_pids,
                uint32_t max_ranuras)
{
    uint32_t i;

    fs->nvol = 0;
    for (i = 0; i < FILES_MAX_ABIERTOS; i++)
        fs->ab[i].usado = fs->ab[i].reserved = 0;
    for (i = 0; i < FILES_HOLDS; i++) {
        fs->ret[i].usado = 0;
        fs->ret[i].gen = 0;
    }
    objref_init(&fs->refs, fs->ent, FILES_MAX_ABIERTOS, vigente, max_pids);
    fs->reserva = reserva;
    fs->max_pids = max_pids;
    fs->max_ranuras = max_ranuras;
    for (i = 0; i < max_pids * max_ranuras; i++) {
        reserva[i].bytes = 0;
        reserva[i].vol = 0;
    }
}

/* A name of 1 or more bytes, without «/» nor a zero byte. */
static int nombre_bien_formado(const char *n, uint32_t largo)
{
    uint32_t i;

    if (largo == 0)
        return 0;
    for (i = 0; i < largo; i++) {
        if (n[i] == '/' || n[i] == 0)
            return 0;
    }
    return 1;
}

/* A name of n bytes, without «/» nor a zero byte, of at most max bytes. */
static int nombre_valido(const char *n, uint32_t largo, uint32_t max)
{
    return largo <= max && nombre_bien_formado(n, largo);
}

enum os_status files_montar(struct files_fs *fs, const char *nombre, uint32_t largo, const struct files_pfs *pfs,
                            uint32_t *vol)
{
    struct files_volumen *v;
    uint32_t i;

    if (!nombre_valido(nombre, largo, FILES_VOLUMEN_MAX) || pfs->unit == 0)
        return OS_INVALID_ARGUMENT;
    for (i = 0; i < fs->nvol; i++) {
        if (files_nombres_iguales(FILES_COMPARA_EXACTA, fs->vol[i].nombre, fs->vol[i].largo, nombre, largo))
            return OS_INVALID_ARGUMENT;
    }
    if (fs->nvol == FILES_MAX_VOLUMENES)
        return OS_QUOTA_EXCEEDED;
    v = &fs->vol[fs->nvol];
    for (i = 0; i < largo; i++)
        v->nombre[i] = nombre[i];
    v->largo = largo;
    v->pfs = *pfs;
    v->reservado = 0;
    *vol = fs->nvol++;
    return OS_OK;
}

/*
 * «/<volume>» or «/<volume>/<c1>/.../<cn>» (Spec H10, H10b; D-344, 3): the
 * volume in *vol and the components after it in *resto (*rlargo bytes, 0 for
 * the root). OS_INVALID_ARGUMENT if it is not that form, or a component is
 * empty or has a zero byte; OS_NO_VOLUME if the volume is not mounted;
 * OS_NAME_RANGE if a component is longer than the volume admits (D-332,
 * precision of 12 December 2026). Every component is checked before any is
 * looked up. The other limits of a name (8.3 on FAT) are the PFS's.
 */
static enum os_status split_path(const struct files_fs *fs, const char *ruta, uint32_t largo, uint32_t *vol,
                              const char **rest, uint32_t *rest_len)
{
    uint32_t i, end, start;

    if (largo < 2 || largo > FILES_RUTA_MAX || ruta[0] != '/')
        return OS_INVALID_ARGUMENT;
    for (end = 1; end < largo && ruta[end] != '/'; end++)
        ;
    if (!nombre_valido(ruta + 1, end - 1, FILES_VOLUMEN_MAX))
        return OS_INVALID_ARGUMENT;
    /* Each component: 1 or more bytes, no zero byte (the «/» separates them). */
    for (start = end + 1, i = end + 1; end < largo && i <= largo; i++) {
        if (i < largo && ruta[i] != '/')
            continue;
        if (!nombre_bien_formado(ruta + start, i - start))
            return OS_INVALID_ARGUMENT;
        start = i + 1;
    }
    for (i = 0; i < fs->nvol; i++) {
        if (files_nombres_iguales(FILES_COMPARA_EXACTA, fs->vol[i].nombre, fs->vol[i].largo, ruta + 1, end - 1))
            break;
    }
    if (i == fs->nvol)
        return OS_NO_VOLUME;
    *vol = i;
    *rest = end < largo ? ruta + end + 1 : ruta + largo;
    *rest_len = end < largo ? largo - end - 1 : 0;
    /* The limit of the volume, for each component (D-332). */
    for (start = 0, end = 0; end <= *rest_len && *rest_len != 0; end++) {
        if (end < *rest_len && (*rest)[end] != '/')
            continue;
        if (end - start > fs->vol[i].pfs.cap->nombre_max)
            return OS_NAME_RANGE;
        start = end + 1;
    }
    return OS_OK;
}

enum os_status files_volume_of_path(const struct files_fs *fs, const char *ruta, uint32_t largo, uint32_t *vol)
{
    const char *rest = 0;
    uint32_t rest_len = 0;

    return split_path(fs, ruta, largo, vol, &rest, &rest_len);
}

/* Returns one use of the identity id of volume vol (D-344, 8). */
static void release_id(const struct files_fs *fs, uint32_t vol, uint32_t id)
{
    const struct files_pfs *pfs = &fs->vol[vol].pfs;

    if (id != FILES_ROOT && pfs->release != 0)
        pfs->release(pfs->ctx, id);
}

/*
 * The walk of a path (Spec H10, H10b; D-344, 3): every component but the last
 * is looked up in the directory before it, from the root, and must be a
 * directory. *dir is the directory of the last component (FILES_ROOT, or an
 * identity with one use that the caller returns with release_id), and *n the
 * last component (*nlargo 0 if the path names the root). OS_PATH_NOT_FOUND if
 * a component before the last does not exist or is not a directory; the
 * statuses of split_path; any other failure of the PFS unchanged. On a failure
 * no use is left.
 */
static enum os_status walk(const struct files_fs *fs, const char *ruta, uint32_t largo, uint32_t *vol,
                               uint32_t *dir, const char **n, uint32_t *name_len)
{
    const struct files_pfs *pfs;
    const char *rest = 0;
    uint32_t rest_len = 0, start = 0, i, d = FILES_ROOT, id = 0, attr = 0;
    enum os_status st = split_path(fs, ruta, largo, vol, &rest, &rest_len);

    if (st != OS_OK)
        return st;
    pfs = &fs->vol[*vol].pfs;
    for (i = 0; i < rest_len; i++) {
        if (rest[i] != '/')
            continue;
        st = pfs->buscar(pfs->ctx, d, rest + start, i - start, &id, &attr);
        if (st == OS_OK && !(attr & FILES_ATTR_DIRECTORY)) {
            release_id(fs, *vol, id);
            st = OS_PATH_NOT_FOUND;
        }
        release_id(fs, *vol, d);
        if (st != OS_OK)
            return st == OS_NOT_FOUND ? OS_PATH_NOT_FOUND : st;
        d = id;
        start = i + 1;
    }
    *dir = d;
    *n = rest + start;
    *name_len = rest_len - start;
    return OS_OK;
}

/*
 * The object that ruta names: its volume, its identity (FILES_ROOT for the
 * root) with one use, and its attributes. OS_NOT_FOUND if the last component
 * does not exist; the statuses of walk.
 */
static enum os_status lookup_object(const struct files_fs *fs, const char *ruta, uint32_t largo, uint32_t *vol,
                             uint32_t *id, uint32_t *attr)
{
    const struct files_pfs *pfs;
    const char *n = 0;
    uint32_t dir = FILES_ROOT, name_len = 0;
    enum os_status st = walk(fs, ruta, largo, vol, &dir, &n, &name_len);

    if (st != OS_OK)
        return st;
    if (name_len == 0) {
        *id = FILES_ROOT;
        *attr = FILES_ATTR_DIRECTORY;
        return OS_OK;
    }
    pfs = &fs->vol[*vol].pfs;
    st = pfs->buscar(pfs->ctx, dir, n, name_len, id, attr);
    release_id(fs, *vol, dir);
    return st;
}

/* --- Reservations (D-255, 3) ------------------------------------------------------- */

static struct files_reserva *reserva_de(struct files_fs *fs, uint32_t pid, uint32_t ranura)
{
    if (pid >= fs->max_pids || ranura >= fs->max_ranuras)
        return 0;
    return &fs->reserva[pid * fs->max_ranuras + ranura];
}

/*
 * The space that growing a file of volume v from antes to despues bytes takes
 * from the volume, in *bytes: the whole units of despues minus those of
 * antes, both rounded up to the unit of the PFS (Spec H10, «Maintenance before
 * H10e», 2; D-255, 3, precision of 24 December 2026). 0 if despues <= antes,
 * or if both fall in the same unit (the slack of the last unit). Own policy of
 * os2sel4, and the rounding is provisional, for FAT16 and ram (pfs.h,
 * «Space»): this is the one place that a PFS which answers the cost itself
 * would change. Returns 0 if the space cannot be represented, which does not
 * fit (D-255, 1); otherwise 1. No sum, rounding or product wraps.
 */
static int growth_space(const struct files_volumen *v, uint64_t antes, uint64_t despues, uint64_t *bytes)
{
    uint64_t u = v->pfs.unit, k;

    *bytes = 0;
    if (despues <= antes)
        return 1;
    /* Units rounded up, as quotient plus 1 for a remainder: no sum wraps. */
    k = despues / u + (despues % u != 0) - (antes / u + (antes % u != 0));
    if (k > UINT64_MAX / u)
        return 0;
    *bytes = k * u;
    return 1;
}

/* pos + n in *fin; 0 if it cannot be represented (D-255, 1). */
static int end_of(uint64_t pos, uint64_t n, uint64_t *fin)
{
    if (n > UINT64_MAX - pos)
        return 0;
    *fin = pos + n;
    return 1;
}

static void liberar(struct files_fs *fs, struct files_reserva *r)
{
    if (r) {
        fs->vol[r->vol].reservado -= r->bytes;
        r->bytes = 0;
    }
}

enum os_status files_libre(const struct files_fs *fs, uint32_t vol, uint64_t *bytes)
{
    const struct files_volumen *v = &fs->vol[vol];
    uint64_t l = 0;
    enum os_status st = v->pfs.libre(v->pfs.ctx, &l);

    *bytes = st == OS_OK && l > v->reservado ? l - v->reservado : 0;
    return st;
}

void files_drenar(struct files_fs *fs, uint32_t pid, uint32_t ranura)
{
    liberar(fs, reserva_de(fs, pid, ranura));
}

/* --- Sharing (D-254, 2; D-289) ------------------------------------------------------- */

/* Rights of the access, plus SEEK and QUERY. */
static uint32_t derechos_de(uint32_t acceso)
{
    uint32_t d = OBJREF_SEEK | OBJREF_QUERY;

    if (acceso & GEN_OBJREF_MODE_READ)
        d |= OBJREF_READ;
    if (acceso & GEN_OBJREF_MODE_WRITE)
        d |= OBJREF_WRITE;
    return d;
}

/* The denials niega deny the access acceso. */
static int niega(uint32_t niega, uint32_t acceso)
{
    return ((niega & GEN_OBJREF_MODE_DENY_READ) && (acceso & GEN_OBJREF_MODE_READ)) ||
           ((niega & GEN_OBJREF_MODE_DENY_WRITE) && (acceso & GEN_OBJREF_MODE_WRITE));
}

/* A new user (acceso, niega) of the file (vol, id) is compatible with its open objects and its holds, in both directions. */
static int compatible(const struct files_fs *fs, uint32_t vol, uint32_t id, uint32_t acceso, uint32_t n)
{
    uint32_t i;

    for (i = 0; i < FILES_MAX_ABIERTOS; i++) {
        const struct files_abierto *o = &fs->ab[i];

        if (o->usado && o->vol == vol && o->id == id && (niega(o->niega, acceso) || niega(n, o->acceso)))
            return 0;
    }
    for (i = 0; i < FILES_MAX_RETENCIONES; i++) {   /* a hold of a directory has no access */
        const struct files_retencion *r = &fs->ret[i];

        if (r->usado && r->vol == vol && r->id == id && (niega(r->niega, acceso) || niega(n, r->acceso)))
            return 0;
    }
    return 1;
}

/*
 * The answer to the removal of the file or directory (vol, id), or to the
 * rename of the file, because of its users (Spec SG, 4.3): OS_BUSY with one that denies it, or with any one if
 * any is not 0; otherwise OS_OK. A search refuses nothing (4.5).
 */
static enum os_status users_allow_remove(const struct files_fs *fs, uint32_t vol, uint32_t id, int any)
{
    uint32_t i;

    for (i = 0; i < FILES_MAX_ABIERTOS; i++) {
        const struct files_abierto *o = &fs->ab[i];

        if (o->usado && o->vol == vol && o->id == id && (any || (o->niega & GEN_OBJREF_MODE_DENY_REMOVE)))
            return OS_BUSY;
    }
    for (i = 0; i < FILES_HOLDS; i++) {
        const struct files_retencion *r = &fs->ret[i];

        if (r->usado && r->kind != FILES_HOLD_SEARCH && r->vol == vol && r->id == id &&
            (any || (r->niega & GEN_OBJREF_MODE_DENY_REMOVE)))
            return OS_BUSY;
    }
    return OS_OK;
}

/* Directories between any object of a path and the root, at most: a component has 1 byte and its «/». */
#define DEPTH_MAX (FILES_RUTA_MAX / 2u)

/*
 * *yes = 1 if the object id is the directory top or is below it (Spec SG, R4;
 * 4.4): the parents of id, which the caller uses, are followed to the root. The
 * walk is limited by the length of a path, so a damaged volume cannot make it
 * endless: OS_CORRUPT. Or the failure of the PFS.
 */
static enum os_status is_below(const struct files_fs *fs, uint32_t vol, uint32_t id, uint32_t top, int *yes)
{
    const struct files_pfs *pfs = &fs->vol[vol].pfs;
    uint32_t at = id, up = FILES_ROOT, depth;
    enum os_status st = OS_OK;

    *yes = at == top;
    for (depth = 0; !*yes && at != FILES_ROOT && pfs->parent != 0; depth++) {
        st = depth < DEPTH_MAX ? pfs->parent(pfs->ctx, at, &up) : OS_CORRUPT;
        if (at != id)
            release_id(fs, vol, at);
        if (st != OS_OK)
            return st;
        at = up;
        *yes = at == top;
    }
    if (at != id)
        release_id(fs, vol, at);
    return OS_OK;
}

/*
 * The answer to the rename of the directory (vol, id) because of the users of
 * it and of everything below it (Spec SG, R4; 4.4): OS_BUSY with one that denies
 * its removal; OS_OK; or the failure of a walk.
 */
static enum os_status tree_allows_rename(const struct files_fs *fs, uint32_t vol, uint32_t id)
{
    enum os_status st = OS_OK;
    uint32_t i;
    int below = 0;

    for (i = 0; i < FILES_MAX_ABIERTOS && st == OS_OK && !below; i++) {
        const struct files_abierto *o = &fs->ab[i];

        if (o->usado && o->vol == vol && (o->niega & GEN_OBJREF_MODE_DENY_REMOVE))
            st = is_below(fs, vol, o->id, id, &below);
    }
    for (i = 0; i < FILES_HOLDS && st == OS_OK && !below; i++) {
        const struct files_retencion *r = &fs->ret[i];

        if (r->usado && r->vol == vol && (r->niega & GEN_OBJREF_MODE_DENY_REMOVE))
            st = is_below(fs, vol, r->id, id, &below);
    }
    return st == OS_OK && below ? OS_BUSY : st;
}

/*
 * 1 if the content of an existing file cannot change: its volume is read-only
 * (D-289, 4, provisional) or it has FILES_ATTR_READONLY (Spec SG, 4.2). The one
 * place of that check, for the opens, the replacements, the holds and the
 * removals.
 */
static int content_protected(const struct files_pfs *pfs, uint32_t attr)
{
    return pfs->cap->solo_lectura || (attr & FILES_ATTR_READONLY) != 0;
}

/* --- Open (D-254, D-256, D-281) ----------------------------------------------------- */

#define DISPOSICIONES (GEN_OBJREF_OPEN_EXISTING | GEN_OBJREF_OPEN_REPLACE | GEN_OBJREF_OPEN_CREATE)

/* At most one of open and replace for an existing file, plus create or not. */
static int disposicion_valida(uint32_t d)
{
    return (d & ~DISPOSICIONES) == 0 && !((d & GEN_OBJREF_OPEN_EXISTING) && (d & GEN_OBJREF_OPEN_REPLACE));
}

/* An access (read, write or both) and the denials; DEVICE apart. */
static int modo_valido(uint32_t m)
{
    return (m & ~(FILES_ACCESO_MASCARA | FILES_NIEGA_MASCARA | GEN_OBJREF_MODE_DEVICE)) == 0 &&
           (m & FILES_ACCESO_MASCARA) != 0;
}

/*
 * The open of the name n of the directory dir of volume vol: files_abrir after
 * the walk. Every failure returns the use of the identity it took (D-344, 8);
 * on success the open object keeps it until its last reference.
 */
static enum os_status open_in(struct files_fs *fs, os_procid_t proc, os_handle_t h, uint32_t vol, uint32_t dir,
                               const char *nombre, uint32_t nlargo, uint32_t d, uint32_t modo, uint64_t cbfile,
                               uint32_t refuse_attrs, os_objid_t *obj, uint32_t *derechos, uint32_t *accion)
{
    uint32_t acc = modo & FILES_ACCESO_MASCARA, n = modo & FILES_NIEGA_MASCARA, i, id = 0, attr = 0;
    uint32_t o = FILES_MAX_ABIERTOS, act;
    const struct files_pfs *pfs = &fs->vol[vol].pfs;
    uint64_t toma = 0;   /* bytes of whole units that a new or replaced file takes */
    int existe, held;
    enum os_status st;

    /* The status of the PFS, unchanged (D-332, 3). */
    st = pfs->buscar(pfs->ctx, dir, nombre, nlargo, &id, &attr);
    if (st != OS_OK && st != OS_NOT_FOUND)
        return st;
    existe = st == OS_OK;
    held = existe;   /* the use that buscar gave; crear gives one below */
    /* A directory is never opened as a file (D-334, 5; observed: H9c R1 and H10 R1). */
    if (existe && (attr & FILES_ATTR_DIRECTORY)) {
        st = OS_ACCESS_DENIED;
        goto release;
    }
    if (!existe) {
        if (!(d & GEN_OBJREF_OPEN_CREATE))
            return OS_NOT_FOUND;
        if (pfs->cap->solo_lectura)
            return OS_ACCESS_DENIED;   /* D-289 (4), provisional */
        if (acc == GEN_OBJREF_MODE_READ && cbfile != 0)
            return OS_ACCESS_DENIED;   /* cp1.inf, toc:759 */
        act = GEN_OBJREF_ACTION_CREATED;
    } else {
        st = OS_OK;
        if (!(d & (GEN_OBJREF_OPEN_EXISTING | GEN_OBJREF_OPEN_REPLACE)))
            st = OS_ALREADY_EXISTS;
        else if (!compatible(fs, vol, id, acc, n))
            st = OS_BUSY;
        else if (((acc & GEN_OBJREF_MODE_WRITE) || (d & GEN_OBJREF_OPEN_REPLACE)) && content_protected(pfs, attr))
            st = OS_ACCESS_DENIED;
        else if ((d & GEN_OBJREF_OPEN_REPLACE) && (attr & refuse_attrs))
            st = OS_ACCESS_DENIED;   /* the condition of the caller, on the attributes that buscar just read */
        else if ((d & GEN_OBJREF_OPEN_REPLACE) && acc == GEN_OBJREF_MODE_READ)
            st = OS_ACCESS_DENIED;   /* a replacement empties the file: it needs write access (I-16; observed) */
        if (st != OS_OK)
            goto release;
        act = (d & GEN_OBJREF_OPEN_REPLACE) ? GEN_OBJREF_ACTION_REPLACED : GEN_OBJREF_ACTION_EXISTED;
    }
    for (i = 0; i < FILES_MAX_ABIERTOS && o == FILES_MAX_ABIERTOS; i++) {
        if (!fs->ab[i].usado && !fs->ab[i].reserved)
            o = i;
    }
    if (o == FILES_MAX_ABIERTOS) {
        st = OS_QUOTA_EXCEEDED;
        goto release;
    }
    /* Taken before the next wait for the PFS, and not visible until the end (Spec SR, 3.3). */
    fs->ab[o].reserved = 1;
    fs->ab[o].vol = vol;
    /* Size of a new or replaced file: cbFile, against the space of the volume. */
    if (act != GEN_OBJREF_ACTION_EXISTED) {
        uint64_t antes = existe ? pfs->tam(pfs->ctx, id) : 0, libre = 0;

        st = OS_OK;
        if (cbfile > pfs->cap->tam_max || !growth_space(&fs->vol[vol], antes, cbfile, &toma)) {
            st = OS_NO_MEMORY;
        } else if (toma != 0) {
            /* A failure to count the space is its status, not «no space» (BUG-022). */
            if ((st = files_libre(fs, vol, &libre)) == OS_OK && toma > libre)
                st = OS_NO_MEMORY;
        }
        if (st != OS_OK)
            goto release;
    }
    /* The status of the PFS, unchanged (D-333, 5): ram answers NO_MEMORY
     * without a free entry, a FAT volume also a full directory or a failure. A
     * directory that grows leaves the space of the file and of the writes in
     * progress (D-255, 3). */
    if (!existe) {
        if ((st = pfs->crear(pfs->ctx, dir, nombre, nlargo, fs->vol[vol].reservado + toma, &id)) != OS_OK)
            goto release;
        held = 1;
    }
    st = objref_alta(&fs->refs, proc, h, os_objid(o), derechos_de(acc));
    if (st != OS_OK) {
        if (!existe)
            (void)pfs->quitar(pfs->ctx, id);   /* the undo; its failure leaves the empty entry */
        st = st == OS_INVALID_ARGUMENT ? OS_INVALID_ARGUMENT : OS_QUOTA_EXCEEDED;
        goto release;
    }
    /* A failed truncation or growth leaves no object and no reference; what
     * the volume holds then is the state of the failed step (D-333, 1). */
    st = act == GEN_OBJREF_ACTION_REPLACED ? pfs->truncar(pfs->ctx, id) : OS_OK;
    if (st == OS_OK && act != GEN_OBJREF_ACTION_EXISTED)
        st = pfs->crecer(pfs->ctx, id, cbfile);   /* the space admitted cbFile (D-334, 14) */
    if (st != OS_OK) {
        objref_baja(&fs->refs, proc, h);
        if (!existe)
            (void)pfs->quitar(pfs->ctx, id);
        goto release;
    }
    fs->ab[o].usado = 1;
    fs->ab[o].reserved = 0;
    fs->ab[o].id = id;
    fs->ab[o].acceso = acc;
    fs->ab[o].niega = n;
    fs->ab[o].pos = 0;
    fs->ab[o].refs = 1;
    *obj = os_objid(o);
    *derechos = derechos_de(acc);
    *accion = act;
    return OS_OK;
release:
    if (o != FILES_MAX_ABIERTOS)
        fs->ab[o].reserved = 0;
    if (held)
        release_id(fs, vol, id);
    return st;
}

enum os_status files_abrir(struct files_fs *fs, os_procid_t proc, os_handle_t h, const char *ruta, uint32_t largo,
                           uint32_t d, uint32_t modo, uint64_t cbfile, uint32_t refuse_attrs, os_objid_t *obj,
                           uint32_t *derechos, uint32_t *accion)
{
    uint32_t acc = modo & FILES_ACCESO_MASCARA, vol = 0, dir = FILES_ROOT, nlargo = 0;
    const char *nombre = 0;
    enum os_status st;

    if (!disposicion_valida(d) || !modo_valido(modo) || (refuse_attrs & ~FILES_ATTR_ALL) != 0 ||
        largo == 0 || largo > FILES_RUTA_MAX)
        return OS_INVALID_ARGUMENT;
    /* Observed in ArcaOS: DASD with a file name gives 3, after the modes. */
    if (modo & GEN_OBJREF_MODE_DEVICE)
        return OS_NOT_SUPPORTED;
    /* Observed in ArcaOS (first run of ARCHIVOS, the path missing): a replace
     * with cbFile and read-only access gives 5 before the name is looked up. */
    if ((d & GEN_OBJREF_OPEN_REPLACE) && acc == GEN_OBJREF_MODE_READ && cbfile != 0)
        return OS_ACCESS_DENIED;
    if ((st = walk(fs, ruta, largo, &vol, &dir, &nombre, &nlargo)) != OS_OK)
        return st;
    st = nlargo == 0 ? OS_INVALID_ARGUMENT   /* the root is no file */
                     : open_in(fs, proc, h, vol, dir, nombre, nlargo, d, modo, cbfile, refuse_attrs, obj, derechos,
                               accion);
    release_id(fs, vol, dir);
    return st;
}

/* --- Holds (D-289) ------------------------------------------------------------------- */

/*
 * A new hold of proc of the object (vol, id), whose use it keeps until it is
 * freed (D-344, 8), with the access acc and the denials n: its identifier in
 * *ret, or OS_QUOTA_EXCEEDED with the part of the table of its kind full.
 */
static enum os_status add_hold(struct files_fs *fs, os_procid_t proc, enum files_hold_kind kind, uint32_t vol,
                               uint32_t id, uint32_t acc, uint32_t n, uint32_t *ret)
{
    uint32_t i = kind == FILES_HOLD_FILE ? 0 : FILES_MAX_RETENCIONES;
    uint32_t end = kind == FILES_HOLD_FILE ? FILES_MAX_RETENCIONES : FILES_HOLDS;
    struct files_retencion *r;

    while (i < end && fs->ret[i].usado)
        i++;
    if (i == end)
        return OS_QUOTA_EXCEEDED;
    r = &fs->ret[i];
    r->usado = 1;
    r->kind = kind;
    r->ended = 0;
    r->proc = proc;
    r->vol = vol;
    r->id = id;
    r->acceso = acc;
    r->niega = n;
    r->gen = (r->gen + 1u) & 0xFFFFu;
    *ret = FILES_RETENCION_ID(i, r->gen);
    return OS_OK;
}

/* Frees the hold r. An ended one has no identity to return. */
static void free_hold(struct files_fs *fs, struct files_retencion *r)
{
    r->usado = 0;
    if (!r->ended)
        release_id(fs, r->vol, r->id);
}

/* The index of the live hold ret of proc, or FILES_HOLDS. */
static uint32_t find_hold(const struct files_fs *fs, os_procid_t proc, uint32_t ret)
{
    uint32_t i = FILES_RETENCION_INDICE(ret);

    if ((ret & 0xFFFFu) == 0 || i >= FILES_HOLDS || !fs->ret[i].usado || fs->ret[i].gen != ret >> 16 ||
        os_procid_v(fs->ret[i].proc) != os_procid_v(proc))
        return FILES_HOLDS;
    return i;
}

/* files_retener of a directory (Spec SG, R4): protected, or for a search. */
static enum os_status hold_dir(struct files_fs *fs, os_procid_t proc, const char *ruta, uint32_t largo,
                               enum files_hold_kind kind, uint32_t *ret, uint64_t *archivo, uint64_t *tam)
{
    uint32_t vol = 0, id = 0, attr = 0;
    enum os_status st = lookup_object(fs, ruta, largo, &vol, &id, &attr);

    if (st != OS_OK)
        return st == OS_NOT_FOUND ? OS_PATH_NOT_FOUND : st;
    st = !(attr & FILES_ATTR_DIRECTORY) ? OS_PATH_NOT_FOUND
         : add_hold(fs, proc, kind, vol, id, 0, kind == FILES_HOLD_DIR ? GEN_OBJREF_MODE_DENY_REMOVE : 0, ret);
    if (st != OS_OK) {
        release_id(fs, vol, id);
        return st;
    }
    *archivo = (uint64_t)vol << 32 | id;
    *tam = 0;
    return OS_OK;
}

enum os_status files_retener(struct files_fs *fs, os_procid_t proc, const char *ruta, uint32_t largo, uint32_t modo,
                             uint32_t *ret, uint64_t *archivo, uint64_t *tam)
{
    uint32_t acc = modo & FILES_ACCESO_MASCARA, n = modo & FILES_NIEGA_MASCARA, vol = 0, id = 0, attr = 0;
    const struct files_pfs *pfs;
    enum os_status st;

    if (largo == 0 || largo > FILES_RUTA_MAX)
        return OS_INVALID_ARGUMENT;
    if (modo == GEN_FILES_HOLD_DIRECTORY || modo == GEN_FILES_HOLD_SEARCH)
        return hold_dir(fs, proc, ruta, largo, modo == GEN_FILES_HOLD_SEARCH ? FILES_HOLD_SEARCH : FILES_HOLD_DIR,
                        ret, archivo, tam);
    if (!modo_valido(modo) || (modo & GEN_OBJREF_MODE_DEVICE))
        return OS_INVALID_ARGUMENT;
    if ((st = lookup_object(fs, ruta, largo, &vol, &id, &attr)) != OS_OK)
        return st;   /* OS_NOT_FOUND, OS_PATH_NOT_FOUND or the failure of the PFS (D-332, 3) */
    pfs = &fs->vol[vol].pfs;
    if (attr & FILES_ATTR_DIRECTORY)
        st = OS_ACCESS_DENIED;   /* a directory is not held as a file (D-334, 5) */
    else if ((acc & GEN_OBJREF_MODE_WRITE) && content_protected(pfs, attr))
        st = OS_ACCESS_DENIED;
    else if (!compatible(fs, vol, id, acc, n))
        st = OS_BUSY;
    else
        st = add_hold(fs, proc, FILES_HOLD_FILE, vol, id, acc, n, ret);
    if (st != OS_OK) {
        release_id(fs, vol, id);
        return st;
    }
    *archivo = (uint64_t)vol << 32 | id;
    *tam = pfs->tam(pfs->ctx, id);
    return OS_OK;
}

enum os_status files_release(struct files_fs *fs, os_procid_t proc, uint32_t ret)
{
    uint32_t i = find_hold(fs, proc, ret);

    if (i == FILES_HOLDS)
        return OS_NOT_FOUND;
    free_hold(fs, &fs->ret[i]);
    return OS_OK;
}

enum os_status files_leer_retenido(const struct files_fs *fs, os_procid_t proc, uint32_t ret, uint64_t desde,
                                   uint8_t *buf, uint32_t cap, uint64_t *n)
{
    uint32_t i = find_hold(fs, proc, ret);
    const struct files_retencion *r;
    const struct files_pfs *pfs;
    uint64_t tam, m;
    enum os_status st;

    *n = 0;
    if (i == FILES_HOLDS)
        return OS_NOT_FOUND;
    r = &fs->ret[i];
    if (!(r->acceso & GEN_OBJREF_MODE_READ))
        return OS_ACCESS_DENIED;
    pfs = &fs->vol[r->vol].pfs;
    tam = pfs->tam(pfs->ctx, r->id);
    if (desde >= tam)
        return OS_OK;
    m = tam - desde < cap ? tam - desde : cap;
    /* A failure of the PFS reaches the caller unchanged, with 0 bytes (D-332, 3). */
    if ((st = pfs->leer(pfs->ctx, r->id, desde, buf, (uint32_t)m)) != OS_OK)
        return st;
    *n = m;
    return OS_OK;
}

/* --- Existence (Spec H7, R2; D-291, 3) ------------------------------------------- */

enum os_status files_existe(const struct files_fs *fs, const char *ruta, uint32_t largo, uint32_t *dir)
{
    uint32_t vol = 0, id = 0, attr = 0;
    enum os_status st;

    *dir = 0;
    if (largo == 0 || largo > FILES_RUTA_MAX)
        return OS_INVALID_ARGUMENT;
    if ((st = lookup_object(fs, ruta, largo, &vol, &id, &attr)) != OS_OK)
        return st;   /* unchanged (D-332, 3) */
    *dir = (attr & FILES_ATTR_DIRECTORY) != 0;   /* Spec H10, H10b: directories exist */
    release_id(fs, vol, id);
    return OS_OK;
}

/* --- Enumeration (Spec H10, H10b; D-344, 4) ----------------------------------------- */

enum os_status files_list(const struct files_fs *fs, const char *ruta, uint32_t largo, uint32_t *cursor,
                            struct files_entry *e, uint32_t *end)
{
    const struct files_pfs *pfs;
    uint32_t vol = 0, id = 0, attr = 0;
    enum os_status st;

    *end = 0;
    if (largo == 0 || largo > FILES_RUTA_MAX)
        return OS_INVALID_ARGUMENT;
    st = lookup_object(fs, ruta, largo, &vol, &id, &attr);
    if (st == OS_NOT_FOUND)
        return OS_PATH_NOT_FOUND;
    if (st != OS_OK)
        return st;
    pfs = &fs->vol[vol].pfs;
    if (!(attr & FILES_ATTR_DIRECTORY))
        st = OS_PATH_NOT_FOUND;   /* a file is not a directory */
    else
        st = pfs->list(pfs->ctx, id, cursor, e, end);
    /* The call is the only user of the identities of the search (D-344, 8). */
    release_id(fs, vol, id);
    return st;
}

enum os_status files_list_hold(const struct files_fs *fs, os_procid_t proc, uint32_t ret, uint32_t *cursor,
                               struct files_entry *e, uint32_t *end)
{
    uint32_t i = find_hold(fs, proc, ret);
    const struct files_retencion *r;
    const struct files_pfs *pfs;

    *end = 0;
    if (i == FILES_HOLDS)
        return OS_NOT_FOUND;
    r = &fs->ret[i];
    if (r->kind != FILES_HOLD_SEARCH)
        return OS_ACCESS_DENIED;
    if (r->ended) {   /* before anything else: there is no identity to use (4.5) */
        *end = 1;
        return OS_OK;
    }
    pfs = &fs->vol[r->vol].pfs;
    return pfs->list(pfs->ctx, r->id, cursor, e, end);
}

/* --- Removal and metadata (Spec SG, R2; D-352) ----------------------------------------- */

enum os_status files_remove(struct files_fs *fs, const char *ruta, uint32_t largo)
{
    const struct files_pfs *pfs;
    uint32_t vol = 0, id = 0, attr = 0;
    enum os_status st;

    if (largo == 0 || largo > FILES_RUTA_MAX)
        return OS_INVALID_ARGUMENT;
    if ((st = lookup_object(fs, ruta, largo, &vol, &id, &attr)) != OS_OK)
        return st;   /* unchanged (D-332, 3) */
    pfs = &fs->vol[vol].pfs;
    /* Every check, before anything is written. */
    if ((attr & FILES_ATTR_DIRECTORY) || content_protected(pfs, attr))
        st = OS_ACCESS_DENIED;
    else if ((st = users_allow_remove(fs, vol, id, !pfs->cap->remove_in_use)) == OS_OK && pfs->can_unlink != 0)
        st = pfs->can_unlink(pfs->ctx, id);
    if (st == OS_OK)
        st = pfs->quitar(pfs->ctx, id);
    release_id(fs, vol, id);
    return st;
}

/* --- Directories (Spec SG, R4; D-352) --------------------------------------------------- */

enum os_status files_make_dir(struct files_fs *fs, const char *ruta, uint32_t largo)
{
    const struct files_pfs *pfs;
    uint32_t vol = 0, dir = FILES_ROOT, n_len = 0, id = 0, attr = 0;
    const char *n = 0;
    enum os_status st;

    if (largo == 0 || largo > FILES_RUTA_MAX)
        return OS_INVALID_ARGUMENT;
    if ((st = walk(fs, ruta, largo, &vol, &dir, &n, &n_len)) != OS_OK)
        return st;
    if (n_len == 0)
        return OS_ALREADY_EXISTS;   /* the root; walk left no use */
    pfs = &fs->vol[vol].pfs;
    st = pfs->buscar(pfs->ctx, dir, n, n_len, &id, &attr);
    if (st == OS_OK) {
        release_id(fs, vol, id);
        st = OS_ALREADY_EXISTS;
    } else if (st == OS_NOT_FOUND) {
        if (pfs->cap->solo_lectura)
            st = OS_ACCESS_DENIED;
        else
            st = pfs->make_dir != 0 ? pfs->make_dir(pfs->ctx, dir, n, n_len, fs->vol[vol].reservado)
                                    : OS_NOT_SUPPORTED;
    }
    release_id(fs, vol, dir);
    return st;
}

/* Ends every search of the directory (vol, id): its use is returned and its identity deleted (4.5). */
static void end_searches(struct files_fs *fs, uint32_t vol, uint32_t id)
{
    uint32_t i;

    for (i = FILES_MAX_RETENCIONES; i < FILES_HOLDS; i++) {
        struct files_retencion *r = &fs->ret[i];

        if (!r->usado || r->kind != FILES_HOLD_SEARCH || r->ended || r->vol != vol || r->id != id)
            continue;
        release_id(fs, vol, id);
        r->ended = 1;
        r->vol = 0;
        r->id = 0;
    }
}

enum os_status files_remove_dir(struct files_fs *fs, const char *ruta, uint32_t largo)
{
    const struct files_pfs *pfs;
    uint32_t vol = 0, id = 0, attr = 0;
    enum os_status st;

    if (largo == 0 || largo > FILES_RUTA_MAX)
        return OS_INVALID_ARGUMENT;
    if ((st = lookup_object(fs, ruta, largo, &vol, &id, &attr)) != OS_OK)
        return st;   /* unchanged (D-332, 3) */
    pfs = &fs->vol[vol].pfs;
    /* Every check, before anything is written. */
    if (id == FILES_ROOT || !(attr & FILES_ATTR_DIRECTORY) || pfs->cap->solo_lectura)
        st = OS_ACCESS_DENIED;
    else if ((st = users_allow_remove(fs, vol, id, !pfs->cap->remove_in_use)) == OS_OK &&
             (st = pfs->can_unlink != 0 ? pfs->can_unlink(pfs->ctx, id) : OS_OK) == OS_OK)
        st = pfs->empty(pfs->ctx, id);
    if (st == OS_OK) {
        st = pfs->quitar(pfs->ctx, id);
        /* After a failure of the device nobody knows if the entry is there: the searches end too (4.5). */
        if (st == OS_OK || st == OS_IO_ERROR)
            end_searches(fs, vol, id);
    }
    release_id(fs, vol, id);
    return st;
}

/*
 * files_rename inside the directory dir of volume vol: the file or directory named from
 * becomes to. Every check, before the one write.
 */
static enum os_status rename_in(struct files_fs *fs, uint32_t vol, uint32_t dir, const char *from, uint32_t from_len,
                                const char *to, uint32_t to_len)
{
    const struct files_pfs *pfs = &fs->vol[vol].pfs;
    uint32_t id = 0, attr = 0, other = 0, other_attr = 0;
    enum os_status st = pfs->buscar(pfs->ctx, dir, from, from_len, &id, &attr);

    if (st != OS_OK)
        return st;
    if (pfs->cap->solo_lectura)
        st = OS_ACCESS_DENIED;
    else if (attr & FILES_ATTR_DIRECTORY)
        st = tree_allows_rename(fs, vol, id);
    else
        /* The identity goes on with the new name: only a user that asked refuses it. */
        st = users_allow_remove(fs, vol, id, 0);
    if (st == OS_OK) {
        st = pfs->buscar(pfs->ctx, dir, to, to_len, &other, &other_attr);
        if (st == OS_OK) {
            st = other == id ? OS_OK : OS_ALREADY_EXISTS;
            release_id(fs, vol, other);
        } else if (st == OS_NOT_FOUND) {
            st = pfs->can_unlink != 0 ? pfs->can_unlink(pfs->ctx, id) : OS_OK;
            if (st == OS_OK)
                st = pfs->rename(pfs->ctx, id, to, to_len);
        }
    }
    release_id(fs, vol, id);
    return st;
}

/*
 * The answer to a move to another directory (Spec SG, 4.6 and 5): a directory
 * cannot go below itself, OS_INVALID_REQUEST. Any other move is
 * OS_NOT_SUPPORTED, provisional (R3b), and nothing else is checked.
 */
static enum os_status refuse_move(const struct files_fs *fs, uint32_t vol, uint32_t dir, const char *n, uint32_t n_len,
                                  uint32_t to_dir)
{
    const struct files_pfs *pfs = &fs->vol[vol].pfs;
    uint32_t id = 0, attr = 0;
    int below = 0;

    if (pfs->buscar(pfs->ctx, dir, n, n_len, &id, &attr) != OS_OK)
        return OS_NOT_SUPPORTED;
    if ((attr & FILES_ATTR_DIRECTORY) && is_below(fs, vol, to_dir, id, &below) != OS_OK)
        below = 0;
    release_id(fs, vol, id);
    return below ? OS_INVALID_REQUEST : OS_NOT_SUPPORTED;
}

enum os_status files_rename_source(const struct files_fs *fs, const char *from, uint32_t from_len, int *root)
{
    uint32_t vol = 0, dir = FILES_ROOT, n_len = 0;
    const char *n = 0;
    enum os_status st = walk(fs, from, from_len, &vol, &dir, &n, &n_len);

    if (st != OS_OK)
        return st;
    release_id(fs, vol, dir);
    *root = n_len == 0;
    return OS_OK;
}

enum os_status files_rename_target(const struct files_fs *fs, const char *to, uint32_t to_len, int root)
{
    int to_root;
    enum os_status st = files_rename_source(fs, to, to_len, &to_root);   /* the same walk */

    if (st != OS_OK)
        return st;
    return root ? OS_ACCESS_DENIED    /* the root has no name */
                : OS_NOT_SUPPORTED;   /* provisional: Spec SG, 4.6, R3b */
}

enum os_status files_rename(struct files_fs *fs, const char *from, uint32_t from_len, const char *to, uint32_t to_len)
{
    uint32_t vol = 0, dir = FILES_ROOT, n_len = 0, to_vol = 0, to_dir = FILES_ROOT, m_len = 0;
    const char *n = 0, *m = 0;
    enum os_status st;
    int root = 0;

    if (from_len == 0 || from_len > FILES_RUTA_MAX || to_len == 0 || to_len > FILES_RUTA_MAX)
        return OS_INVALID_ARGUMENT;
    if (files_volume_of_path(fs, from, from_len, &vol) == OS_OK &&
        files_volume_of_path(fs, to, to_len, &to_vol) == OS_OK && vol != to_vol) {
        st = files_rename_source(fs, from, from_len, &root);
        return st == OS_OK ? files_rename_target(fs, to, to_len, root) : st;
    }
    if ((st = walk(fs, from, from_len, &vol, &dir, &n, &n_len)) != OS_OK)
        return st;
    if ((st = walk(fs, to, to_len, &to_vol, &to_dir, &m, &m_len)) == OS_OK) {
        if (n_len == 0)
            st = OS_ACCESS_DENIED;       /* the root has no name */
        else if (m_len == 0)
            st = OS_ALREADY_EXISTS;      /* the root of the volume */
        else if (dir != to_dir)
            st = refuse_move(fs, vol, dir, n, n_len, to_dir);
        else
            st = rename_in(fs, vol, dir, n, n_len, m, m_len);
        release_id(fs, to_vol, to_dir);
    }
    release_id(fs, vol, dir);
    return st;
}

/* The change of the metadata of id, whose attributes are attr, once its users and its rights allow it. */
static enum os_status set_stat_id(struct files_fs *fs, uint32_t vol, uint32_t id, uint32_t attr, uint32_t mask,
                                  const struct files_stat *s)
{
    const struct files_pfs *pfs = &fs->vol[vol].pfs;

    if (pfs->cap->solo_lectura || id == FILES_ROOT)
        return OS_ACCESS_DENIED;
    if (pfs->set_stat == 0)
        return OS_NOT_SUPPORTED;
    if ((mask & GEN_FILES_SET_ATTRIBUTES) && (s->attr & FILES_ATTR_DIRECTORY & ~attr))
        return OS_INVALID_ARGUMENT;   /* a file does not become a directory */
    return mask == 0 ? OS_OK : pfs->set_stat(pfs->ctx, id, mask, s);
}

/* The mask and the attributes of a change are of idl/core/files.toml. */
static int change_valid(uint32_t mask, const struct files_stat *s)
{
    return (mask & ~FILES_SET_MASK) == 0 && (!(mask & GEN_FILES_SET_ATTRIBUTES) || (s->attr & ~FILES_ATTR_ALL) == 0);
}

enum os_status files_set_stat(struct files_fs *fs, const char *ruta, uint32_t largo, uint32_t modo, uint32_t mask,
                              const struct files_stat *s)
{
    uint32_t vol = 0, id = 0, attr = 0;
    enum os_status st;

    if (largo == 0 || largo > FILES_RUTA_MAX || !modo_valido(modo) ||
        (modo & (GEN_OBJREF_MODE_DEVICE | GEN_OBJREF_MODE_WRITE)) != GEN_OBJREF_MODE_WRITE || !change_valid(mask, s))
        return OS_INVALID_ARGUMENT;
    if ((st = lookup_object(fs, ruta, largo, &vol, &id, &attr)) != OS_OK)
        return st;   /* unchanged (D-332, 3) */
    st = compatible(fs, vol, id, modo & FILES_ACCESO_MASCARA, modo & FILES_NIEGA_MASCARA)
             ? set_stat_id(fs, vol, id, attr, mask, s) : OS_BUSY;
    release_id(fs, vol, id);
    return st;
}

static enum os_status stat_id(const struct files_fs *fs, uint32_t vol, uint32_t id, struct files_stat *s)
{
    const struct files_pfs *pfs = &fs->vol[vol].pfs;

    s->attr = FILES_ATTR_DIRECTORY;
    s->valid = 0;
    s->size = s->allocated = 0;
    s->created = s->accessed = s->written = 0;
    return id == FILES_ROOT ? OS_OK : pfs->stat(pfs->ctx, id, s);
}

enum os_status files_stat(const struct files_fs *fs, const char *ruta, uint32_t largo, struct files_stat *s)
{
    uint32_t vol = 0, id = 0, attr = 0;
    enum os_status st;

    if (largo == 0 || largo > FILES_RUTA_MAX)
        return OS_INVALID_ARGUMENT;
    if ((st = lookup_object(fs, ruta, largo, &vol, &id, &attr)) != OS_OK)
        return st;   /* unchanged (D-332, 3) */
    st = stat_id(fs, vol, id, s);
    release_id(fs, vol, id);
    return st;
}

/* --- Close ------------------------------------------------------------------------ */

/* One reference less to open object k; it closes with the last one (Spec H7, R3). */
static void soltar(struct files_fs *fs, uint64_t k)
{
    if (k >= FILES_MAX_ABIERTOS || !fs->ab[k].usado)
        return;
    if (fs->ab[k].refs > 1) {
        fs->ab[k].refs--;
        return;
    }
    fs->ab[k].refs = 0;
    fs->ab[k].usado = 0;
    release_id(fs, fs->ab[k].vol, fs->ab[k].id);   /* the last reference: the use of the object (D-344, 8) */
}

enum os_status files_agregar(struct files_fs *fs, os_procid_t proc, os_handle_t h, os_objid_t obj, uint32_t derechos)
{
    uint64_t k = os_objid_v(obj);
    uint32_t pid = os_procid_index(proc), i;
    enum os_status st;

    if (k >= FILES_MAX_ABIERTOS || !fs->ab[k].usado || pid >= fs->max_pids)
        return OS_NOT_FOUND;
    if ((derechos & ~derechos_de(fs->ab[k].acceso)) != 0)
        return OS_ACCESS_DENIED;
    for (i = 0; i < FILES_MAX_ABIERTOS; i++) {
        const struct objref_ent *e = &fs->ent[i];

        if (e->usada && os_procid_index(e->proc) == pid && os_handle_index(e->h) == os_handle_index(h)) {
            soltar(fs, os_objid_v(e->obj));   /* objref_alta replaces it below */
            break;
        }
    }
    st = objref_alta(&fs->refs, proc, h, obj, derechos);
    if (st != OS_OK)
        return st == OS_ACCESS_DENIED ? OS_ACCESS_DENIED : OS_QUOTA_EXCEEDED;
    fs->ab[k].refs++;
    return OS_OK;
}

void files_cerrar(struct files_fs *fs, os_procid_t proc, os_handle_t h)
{
    os_objid_t obj;

    if (objref_validar(&fs->refs, os_procid_index(proc), h, 0, &obj) == OS_OK)
        soltar(fs, os_objid_v(obj));
    objref_baja(&fs->refs, proc, h);
}

/* The references, and with holds the holds, of proc in volume vol. */
static void close_in(struct files_fs *fs, os_procid_t proc, uint32_t vol, int holds)
{
    uint32_t i;

    for (i = 0; i < FILES_MAX_ABIERTOS; i++) {
        const struct objref_ent *e = &fs->ent[i];
        uint64_t k = os_objid_v(e->obj);

        if (!e->usada || os_procid_v(e->proc) != os_procid_v(proc) || k >= FILES_MAX_ABIERTOS || fs->ab[k].vol != vol)
            continue;
        soltar(fs, k);
        objref_baja(&fs->refs, proc, e->h);
    }
    for (i = 0; i < fs->max_ranuras; i++) {
        struct files_reserva *r = reserva_de(fs, os_procid_index(proc), i);

        if (r != 0 && r->vol == vol)
            liberar(fs, r);
    }
    for (i = 0; holds && i < FILES_HOLDS; i++) {
        struct files_retencion *r = &fs->ret[i];

        if (r->usado && !r->ended && r->vol == vol && os_procid_v(r->proc) == os_procid_v(proc))
            free_hold(fs, r);
    }
}

void files_close_process_in(struct files_fs *fs, os_procid_t proc, uint32_t vol)
{
    close_in(fs, proc, vol, 0);
}

void files_end_process_in(struct files_fs *fs, os_procid_t proc, uint32_t vol)
{
    close_in(fs, proc, vol, 1);
    files_free_ended(fs, proc);   /* a search that ended while this step was in line */
}

void files_free_ended(struct files_fs *fs, os_procid_t proc)
{
    uint32_t i;

    for (i = FILES_MAX_RETENCIONES; i < FILES_HOLDS; i++) {
        struct files_retencion *r = &fs->ret[i];

        if (r->usado && r->ended && os_procid_v(r->proc) == os_procid_v(proc))
            free_hold(fs, r);
    }
}

uint64_t files_volumes_of_process(const struct files_fs *fs, os_procid_t proc, int holds)
{
    uint32_t pid = os_procid_index(proc), i;
    uint64_t mask = 0;

    for (i = 0; i < FILES_MAX_ABIERTOS; i++) {
        const struct objref_ent *e = &fs->ent[i];
        uint64_t k = os_objid_v(e->obj);

        if (e->usada && os_procid_v(e->proc) == os_procid_v(proc) && k < FILES_MAX_ABIERTOS)
            mask |= 1ull << fs->ab[k].vol;
    }
    for (i = 0; pid < fs->max_pids && i < fs->max_ranuras; i++) {
        const struct files_reserva *r = &fs->reserva[pid * fs->max_ranuras + i];

        if (r->bytes != 0)
            mask |= 1ull << r->vol;
    }
    for (i = 0; holds && i < FILES_HOLDS; i++) {
        const struct files_retencion *r = &fs->ret[i];

        if (r->usado && !r->ended && os_procid_v(r->proc) == os_procid_v(proc))
            mask |= 1ull << r->vol;
    }
    return mask;
}

void files_cerrar_proceso(struct files_fs *fs, os_procid_t proc)
{
    uint32_t v;

    for (v = 0; v < fs->nvol; v++)
        close_in(fs, proc, v, 0);
}

void files_fin_proceso(struct files_fs *fs, os_procid_t proc)
{
    uint32_t v;

    for (v = 0; v < fs->nvol; v++)
        close_in(fs, proc, v, 1);
    files_free_ended(fs, proc);
}

/* --- io ----------------------------------------------------------------------------- */

/* Reference of (pid, h) with the right; the index of the open object in *k. */
static enum os_status abierto(const struct files_fs *fs, uint32_t pid, os_handle_t h, uint32_t derecho, uint32_t *k)
{
    os_objid_t obj;
    enum os_status st = objref_validar(&fs->refs, pid, h, derecho, &obj);

    if (st != OS_OK)
        return st;
    if (os_objid_v(obj) >= FILES_MAX_ABIERTOS || !fs->ab[os_objid_v(obj)].usado)
        return OS_INVALID_HANDLE;
    *k = (uint32_t)os_objid_v(obj);
    return OS_OK;
}

enum os_status files_volume_of_handle(const struct files_fs *fs, uint32_t pid, os_handle_t h, uint32_t right,
                                      uint32_t *vol, os_procid_t *proc)
{
    uint32_t k = 0, i;
    enum os_status st = abierto(fs, pid, h, right, &k);

    if (st != OS_OK)
        return st;
    *vol = fs->ab[k].vol;
    for (i = 0; i < FILES_MAX_ABIERTOS; i++) {
        const struct objref_ent *e = &fs->ent[i];

        if (e->usada && os_procid_index(e->proc) == pid && os_handle_v(e->h) == os_handle_v(h)) {
            *proc = e->proc;
            return OS_OK;
        }
    }
    return OS_INVALID_HANDLE;   /* not reached: abierto found it */
}

enum os_status files_volume_of_index(const struct files_fs *fs, os_procid_t proc, os_handle_t h, uint32_t *vol)
{
    uint32_t i;

    for (i = 0; i < FILES_MAX_ABIERTOS; i++) {
        const struct objref_ent *e = &fs->ent[i];

        if (e->usada && os_procid_index(e->proc) == os_procid_index(proc) && os_handle_index(e->h) == os_handle_index(h) &&
            os_objid_v(e->obj) < FILES_MAX_ABIERTOS) {
            *vol = fs->ab[os_objid_v(e->obj)].vol;
            return OS_OK;
        }
    }
    return OS_INVALID_HANDLE;
}

enum os_status files_volume_of_hold(const struct files_fs *fs, os_procid_t proc, uint32_t ret, uint32_t *vol)
{
    uint32_t i = find_hold(fs, proc, ret);

    if (i == FILES_HOLDS || fs->ret[i].ended)
        return OS_NOT_FOUND;
    *vol = fs->ret[i].vol;
    return OS_OK;
}

enum os_status files_escribir(struct files_fs *fs, uint32_t pid, uint32_t ranura, os_handle_t h, const uint8_t *buf,
                              uint32_t n, uint64_t total, uint64_t desde, uint64_t *escritos)
{
    struct files_abierto *o;
    const struct files_pfs *pfs;
    struct files_reserva *r = reserva_de(fs, pid, ranura);
    uint64_t crece, de_reserva, fin, tam, libre = 0;
    uint32_t k = 0;
    enum os_status st = abierto(fs, pid, h, OBJREF_WRITE, &k);

    *escritos = 0;
    if (st != OS_OK)
        return st;
    o = &fs->ab[k];
    pfs = &fs->vol[o->vol].pfs;
    if (r == 0)
        return OS_INVALID_ARGUMENT;
    if (desde == 0)
        liberar(fs, r);   /* a new call of the slot: an abandoned reservation goes back (D-255, 3) */
    if (total == 0)
        return OS_OK;     /* cbWrite = 0: no effect on the file or the position (cp1.inf, toc:2002) */
    tam = pfs->tam(pfs->ctx, o->id);
    if (desde == 0) {
        /* The first chunk reserves the space of the growth of the whole call,
         * in whole units (D-255, 3, precision of 24 December 2026). The total
         * comes from the client: an end that cannot be represented does not
         * fit (D-255, 1). */
        if (!end_of(o->pos, total, &fin) || !growth_space(&fs->vol[o->vol], tam, fin, &crece))
            return OS_OK;   /* D-255 (1): 0 bytes, nothing changes */
        /* A failure to count the space is its status, with 0 bytes and
         * nothing changed; only a real lack of space is D-255 (1) (BUG-022).
         * With 0 units the free space is not asked. */
        if (crece != 0 && (st = files_libre(fs, o->vol, &libre)) != OS_OK)
            return st;
        if (crece > libre)
            return OS_OK;   /* D-255 (1): 0 bytes, nothing changes */
        r->bytes = crece;
        r->vol = o->vol;
        fs->vol[o->vol].reservado += crece;
    }
    /* This chunk takes the units of its own growth, from the reservation
     * first; the units of the chunks add up to those of the call. */
    if (!end_of(o->pos, n, &fin) || !growth_space(&fs->vol[o->vol], tam, fin, &crece)) {
        liberar(fs, r);
        return desde == 0 ? OS_OK : OS_NO_MEMORY;   /* cannot be represented: no space */
    }
    de_reserva = crece < r->bytes ? crece : r->bytes;
    if (crece - de_reserva != 0 && (st = files_libre(fs, o->vol, &libre)) != OS_OK) {
        liberar(fs, r);
        return st;   /* BUG-022: the status of the failure, not NO_MEMORY */
    }
    if (crece - de_reserva > libre) {
        /* D-255 (5): the position moved past the reservation and no space
         * is free. Only a later chunk gets here, because the first one
         * reserves the whole call: NO_MEMORY, as every lack of space in a
         * later chunk (D-334, 14, precision of 14 December 2026). */
        liberar(fs, r);
        return OS_NO_MEMORY;
    }
    r->bytes -= de_reserva;
    fs->vol[r->vol].reservado -= de_reserva;
    st = pfs->crecer(pfs->ctx, o->id, fin);
    if (st == OS_NO_MEMORY) {
        /* D-334 (14): the reservation was admitted, but the PFS, which is the
         * authority on the allocation, has no space; crecer changed nothing.
         * The first chunk answers as D-255 (1); a later one ends the call
         * partial, with the earlier chunks in the file (D-255, 4). */
        liberar(fs, r);
        return desde == 0 ? OS_OK : OS_NO_MEMORY;
    }
    if (st == OS_OK)
        st = pfs->escribir(pfs->ctx, o->id, o->pos, buf, n);
    if (st != OS_OK) {
        /* A failure of the PFS: 0 bytes of this chunk and the position where
         * it was; what the volume holds is the state of the failed step. */
        liberar(fs, r);
        return st;
    }
    o->pos = fin;
    if (desde + n >= total)
        liberar(fs, r);   /* the last chunk */
    *escritos = n;
    return OS_OK;
}

enum os_status files_leer(struct files_fs *fs, uint32_t pid, os_handle_t h, uint8_t *buf, uint32_t cap, uint64_t *n)
{
    struct files_abierto *o;
    const struct files_pfs *pfs;
    uint64_t quedan, tam, m;
    uint32_t k = 0;
    enum os_status st = abierto(fs, pid, h, OBJREF_READ, &k);

    *n = 0;
    if (st != OS_OK)
        return st;
    o = &fs->ab[k];
    pfs = &fs->vol[o->vol].pfs;
    tam = pfs->tam(pfs->ctx, o->id);
    quedan = o->pos < tam ? tam - o->pos : 0;
    m = quedan < cap ? quedan : cap;
    /* A failure of the PFS reaches the client unchanged, with 0 bytes and
     * the position where it was (D-332, 3). */
    if ((st = pfs->leer(pfs->ctx, o->id, o->pos, buf, (uint32_t)m)) != OS_OK)
        return st;
    *n = m;
    o->pos += m;
    return OS_OK;
}

enum os_status files_mover(struct files_fs *fs, uint32_t pid, os_handle_t h, int64_t off, uint32_t whence,
                           int64_t *pos)
{
    struct files_abierto *o;
    const struct files_pfs *pfs;
    int64_t base;
    uint32_t k = 0;
    enum os_status st = abierto(fs, pid, h, OBJREF_SEEK, &k);

    if (st != OS_OK)
        return st;
    o = &fs->ab[k];
    pfs = &fs->vol[o->vol].pfs;
    switch (whence) {
    case 0:
        base = 0;
        break;
    case 1:
        base = (int64_t)o->pos;
        break;
    case 2:
        base = (int64_t)pfs->tam(pfs->ctx, o->id);
        break;
    default:
        /* Invalid method: its own status (refinement of D-128; D-173). */
        return OS_INVALID_REQUEST;
    }
    if ((off < 0 && base + off < 0) || (off > 0 && base > INT64_MAX - off))
        return OS_INVALID_ARGUMENT;
    o->pos = (uint64_t)(base + off);
    *pos = base + off;
    return OS_OK;
}

enum os_status files_consultar(const struct files_fs *fs, uint32_t pid, os_handle_t h, uint32_t *clase,
                               uint32_t *flags)
{
    uint32_t k = 0;
    enum os_status st = abierto(fs, pid, h, OBJREF_QUERY, &k);

    if (st != OS_OK)
        return st;
    *clase = FILES_CLASE_ARCHIVO;
    *flags = 0;
    return OS_OK;
}

enum os_status files_stat_handle(const struct files_fs *fs, uint32_t pid, os_handle_t h, struct files_stat *s)
{
    uint32_t k = 0;
    enum os_status st = abierto(fs, pid, h, OBJREF_QUERY, &k);

    return st != OS_OK ? st : stat_id(fs, fs->ab[k].vol, fs->ab[k].id, s);
}

enum os_status files_set_stat_handle(struct files_fs *fs, uint32_t pid, os_handle_t h, uint32_t mask,
                                     const struct files_stat *s)
{
    uint32_t k = 0;
    enum os_status st = abierto(fs, pid, h, OBJREF_WRITE, &k);

    if (st != OS_OK)
        return st;
    /* Only a file is open: its attributes are never those of a directory. */
    return change_valid(mask, s) ? set_stat_id(fs, fs->ab[k].vol, fs->ab[k].id, 0, mask, s) : OS_INVALID_ARGUMENT;
}

enum os_status files_vaciar(const struct files_fs *fs, uint32_t pid, os_handle_t h)
{
    uint32_t k = 0;

    return abierto(fs, pid, h, OBJREF_WRITE, &k);
}
