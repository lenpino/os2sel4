/*
 * Global module registry and loading of instances (Spec S6b, R3; D-148,
 * D-149, D-157). See os2exec.h.
 */

#include "arranque.h"
#include "flags.h"
#include "gen_constants.h"
#include "gen_errors.h"
#include "gen_objref_const.h"
#include "internas.h"
#include "os2exec.h"
#include "os2name.h"
#include "selectores.h"

#define PAGINA 0x1000u

/* Detail of a module that does not exist, and of an import that does not exist. */
static const char det_modulo[] = "módulo";
static const char det_nombre[] = "nombre";
static const char det_ordinal[] = "ordinal";
static const char det_lx[] = "LX";
static const char det_retencion[] = "files.hold";   /* Spec H10, H10a */
static const char det_lectura[] = "files.read";     /* Spec H10, H10a */

/* --- Small helpers (standalone C: no libc) ---------------------------------------- */

static char mayuscula(char c)
{
    return c >= 'a' && c <= 'z' ? (char)(c - 'a' + 'A') : c;
}

static int iguales_sin_mayusculas(const char *a, size_t na, const char *b, size_t nb)
{
    size_t i;

    if (na != nb)
        return 0;
    for (i = 0; i < na; i++) {
        if (mayuscula(a[i]) != mayuscula(b[i]))
            return 0;
    }
    return 1;
}

static void copiar_nombre(char dst[OS2EXEC_MAX_NOMBRE], const char *src, size_t len)
{
    size_t i;

    if (len > OS2EXEC_MAX_NOMBRE - 1)
        len = OS2EXEC_MAX_NOMBRE - 1;
    for (i = 0; i < len; i++)
        dst[i] = src[i];
    dst[len] = 0;
}

static enum os_status fallar(struct os2exec_error *e, enum os_status st, const char *detalle, const char *modulo,
                             size_t len, uint32_t valor)
{
    e->estado = st;
    e->detalle = detalle;
    copiar_nombre(e->modulo, modulo ? modulo : "", modulo ? len : 0);
    e->valor = valor;
    e->direccion = 0;
    e->is_exe = 0;
    e->firma_ajena = 0;
    return st;
}

/*
 * Canonical path: upper case and, for an imported module, «.DLL» appended
 * (D-149). Returns the length, or 0 if it does not fit.
 */
static uint32_t canonica(char dst[OS2EXEC_MAX_NOMBRE], const char *nombre, size_t len, int dll)
{
    static const char ext[] = ".DLL";
    size_t i, total = len + (dll ? sizeof ext - 1 : 0);

    if (len == 0 || total > OS2EXEC_MAX_NOMBRE - 1)
        return 0;
    for (i = 0; i < len; i++) {
        if (nombre[i] == '/' || nombre[i] == 0)
            return 0;
        dst[i] = mayuscula(nombre[i]);
    }
    for (i = len; i < total; i++)
        dst[i] = ext[i - len];
    dst[total] = 0;
    return (uint32_t)total;
}

static uint32_t redondear(uint32_t v, uint32_t grano)
{
    return v > 0xFFFFFFFFu - (grano - 1) ? 0 : (v + grano - 1) & ~(grano - 1);
}

/* --- Registry ----------------------------------------------------------------------- */

void os2exec_init(struct os2exec *x, const struct os2exec_ops *ops)
{
    uint32_t i;

    x->ops = ops;
    arena_global_init(&x->global);
    x->nmod = 0;
    x->sig_ordinal = 1;
    for (i = 0; i < OS2EXEC_MAX_PROCS; i++)
        x->procs[i].vivo = x->procs[i].liberando = 0;
    for (i = 0; i < OS2EXEC_MAX_MODULOS; i++) {
        x->mod[i].datos = 0;
        x->mod[i].datos_tam = 0;
    }
    x->reserva_uso = x->reserva_pico = 0;
    x->lecturas = 0;
    x->bytes_leidos = 0;
}

int os2exec_mod_de_hmod(const struct os2exec *x, uint32_t hmod)
{
    return hmod >= 1 && hmod <= x->nmod ? (int)(hmod - 1) : -1;
}

/* --- Module bytes through files (Spec H10, H10a; D-343, 1, 4, 5 and 7) ----------------- */

#define RESERVA_GRANO 8u
/* Spec SG, 4.3: a module in use is not removed nor renamed. */
#define MODO_RETENCION (GEN_OBJREF_MODE_READ | GEN_OBJREF_MODE_DENY_WRITE | GEN_OBJREF_MODE_DENY_REMOVE)

/* D-288: the map of an image without drives in servers.toml. */
static const char *const volumenes_d288[OS2PATH_DRIVES] = { 0, 0, "ram", "bootfs", "disk" };

struct os2path_map os2exec_mapa(const struct os2exec *x)
{
    struct os2path_map m = { x->ops->drive_volume != 0 ? x->ops->drive_volume : volumenes_d288 };

    return m;
}

/* Volume of a drive in the map of x (Spec H10, H10b), or 0. */
static const char *volumen_de(const struct os2exec *x, char unidad)
{
    struct os2path_map m = os2exec_mapa(x);
    char u = mayuscula(unidad);

    return u >= 'A' && u <= 'Z' ? m.volume[u - 'A'] : 0;
}

/*
 * The neutral path of a module for files, «/<volume>[/<dir>]/<name>», in
 * camino (OS2EXEC_MAX_RUTA bytes): its length, or 0 for a drive without a
 * volume. dir uses «\» between its components.
 */
static uint32_t camino_de(const struct os2exec *x, char unidad, const char *dir, uint32_t dlen, const char *nombre,
                          uint32_t nlen, char camino[OS2EXEC_MAX_RUTA])
{
    const char *v = volumen_de(x, unidad);
    uint32_t n = 0, k;

    if (v == 0)
        return 0;
    camino[n++] = '/';
    for (k = 0; v[k] != 0 && k < OS2PATH_VOLUME_MAX; k++)
        camino[n++] = v[k];
    if (dlen > 0)
        camino[n++] = '/';
    for (k = 0; k < dlen && k < OS2EXEC_MAX_DIR; k++)
        camino[n++] = dir[k] == '\\' ? '/' : dir[k];
    camino[n++] = '/';
    for (k = 0; k < nlen && k < OS2EXEC_MAX_NOMBRE - 1u; k++)
        camino[n++] = nombre[k];
    return n;
}

/* The directory of a module in upper case (dst, OS2EXEC_MAX_DIR bytes) with «\»: its length, or -1. */
static int32_t copiar_dir(char dst[OS2EXEC_MAX_DIR], const char *dir, uint32_t len)
{
    uint32_t i;

    if (len > OS2EXEC_MAX_DIR)
        return -1;
    for (i = 0; i < len; i++)
        dst[i] = dir[i] == '/' ? '\\' : mayuscula(dir[i]);
    return (int32_t)len;
}

uint32_t os2exec_ruta_completa(const struct os2exec_modulo *m, char *buf, uint32_t cap)
{
    uint32_t n = 3u + m->dir_len + (m->dir_len > 0) + m->ruta_len, k = 0, i;

    if (n > cap)
        return 0;
    buf[k++] = m->unidad;
    buf[k++] = ':';
    buf[k++] = '\\';
    for (i = 0; i < m->dir_len; i++)
        buf[k++] = m->dir[i];
    if (m->dir_len > 0)
        buf[k++] = '\\';
    for (i = 0; i < m->ruta_len; i++)
        buf[k++] = m->ruta[i];
    return n;
}

/*
 * First fit in the reserve: the lowest offset where tam bytes overlap the
 * bytes of no registry entry. Returns 0 if they do not fit.
 */
static uint8_t *reserva_tomar(struct os2exec *x, uint32_t tam)
{
    const struct os2exec_ops *o = x->ops;
    uint32_t t = redondear(tam != 0 ? tam : 1, RESERVA_GRANO), desde = 0, i;
    int movido = 1;

    if (o->reserva == 0 || t == 0 || t > o->reserva_tam)
        return 0;
    while (movido) {
        movido = 0;
        for (i = 0; i < OS2EXEC_MAX_MODULOS; i++) {
            const struct os2exec_modulo *m = &x->mod[i];
            uint32_t ini, fin;

            if (m->datos == 0)
                continue;
            ini = (uint32_t)(m->datos - o->reserva);
            fin = ini + redondear(m->datos_tam != 0 ? m->datos_tam : 1, RESERVA_GRANO);
            if (desde < fin && ini < desde + t) {
                desde = fin;
                movido = 1;
                if (desde > o->reserva_tam - t)
                    return 0;
            }
        }
    }
    x->reserva_uso += t;
    if (x->reserva_uso > x->reserva_pico)
        x->reserva_pico = x->reserva_uso;
    return o->reserva + desde;
}

/* Frees the bytes of m in the reserve. */
static void reserva_dejar(struct os2exec *x, struct os2exec_modulo *m)
{
    if (m->datos == 0)
        return;
    x->reserva_uso -= redondear(m->datos_tam != 0 ? m->datos_tam : 1, RESERVA_GRANO);
    m->datos = 0;
    m->datos_tam = 0;
}

/*
 * Reads the whole file of the hold of p into the reserve, for m: files.read
 * from offset 0 until its size, as many calls as the implementation needs.
 * The hold denies writers, so a read that ends before the size is a failure
 * of the device (IO_ERROR); more bytes than asked, a broken protocol. On a
 * failure m keeps no bytes.
 */
static enum os_status leer_modulo(struct os2exec *x, struct os2exec_proc *p, struct os2exec_modulo *m, uint32_t hold,
                                  uint64_t tam, const char *ruta, uint32_t rlen, struct os2exec_error *e)
{
    const struct os2exec_ops *o = x->ops;
    uint32_t hecho = 0, n;
    enum os_status st;

    if (tam > o->reserva_tam || (m->datos = reserva_tomar(x, (uint32_t)tam)) == 0)
        return fallar(e, OS_NO_MEMORY, "reserva de módulos", ruta, rlen, tam > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)tam);
    m->datos_tam = (uint32_t)tam;
    while (hecho < m->datos_tam) {
        n = 0;
        st = o->files_read(o->ctx, p->proc, hold, hecho, m->datos + hecho, m->datos_tam - hecho, &n);
        x->lecturas++;
        if (st == OS_OK && n > m->datos_tam - hecho)
            st = OS_INTERNAL;
        else if (st == OS_OK && n == 0)
            st = OS_IO_ERROR;
        if (st != OS_OK) {
            reserva_dejar(x, m);
            return fallar(e, st, det_lectura, ruta, rlen, hecho);
        }
        hecho += n;
        x->bytes_leidos += n;
    }
    return OS_OK;
}

/*
 * Holds the module ruta (canonical name, rlen bytes) on behalf of p: in
 * the directory *dir (*dlen bytes) of the volume of *unidad for an EXE, each
 * entry of LIBPATH in order for a DLL (D-343, 7; without LIBPATH, the root
 * of the bootfs, D-149; since Spec H10, H10b, «.» is the current directory
 * of p during its creation, D-344, 6). A candidate that its volume does not
 * have (NOT_FOUND, PATH_NOT_FOUND, NO_VOLUME, NAME_RANGE or INVALID_NAME)
 * gives the next one, and so does a directory in place of a DLL (D-203,
 * precision of 22 December 2026); any other failure ends the search. On OK, *unidad,
 * *dir and *dlen are the drive and the directory of the file held.
 */
static enum os_status retener(struct os2exec *x, struct os2exec_proc *p, uint32_t tipo, const char *ruta,
                              uint32_t rlen, char *unidad, const char **dir, uint32_t *dlen, uint32_t *hold,
                              uint64_t *archivo, uint64_t *tam, struct os2exec_error *e)
{
    static const char *const raiz[] = { "D:\\", 0 };
    const struct os2exec_ops *o = x->ops;
    const char *const *lp = tipo == LX_DLL && o->libpath != 0 && o->libpath[0] != 0 ? o->libpath : raiz;
    char camino[OS2EXEC_MAX_RUTA];
    uint32_t i, n;
    enum os_status st;

    for (i = 0; i < OS2EXEC_MAX_LIBPATH && lp[i] != 0; i++) {
        char u = lp[i][0];
        const char *d = "";
        uint32_t dl = 0;

        if (tipo == LX_EXE) {
            u = *unidad;
            d = *dir;
            dl = *dlen;
        } else if (lp[i][0] == '.' && lp[i][1] == 0) {
            u = p->carga_unidad;
            d = p->carga_dir;
            dl = p->carga_dir_len;
        }
        if ((n = camino_de(x, u, d, dl, ruta, rlen, camino)) == 0)
            continue;   /* not a drive of a volume: no file there */
        p->retenciones++;
        st = o->files_hold(o->ctx, p->proc, MODO_RETENCION, camino, n, hold, archivo, tam);
        e->unidad = mayuscula(u);
        e->dir_len = (uint32_t)copiar_dir(e->dir, d, dl);
        if (st == OS_OK) {
            *unidad = mayuscula(u);
            *dir = d;
            *dlen = dl;
            return OS_OK;
        }
        /* files refuses to hold a directory with ACCESS_DENIED (D-334, 5), and MODO_RETENCION
         * never asks to write: for a DLL it is a directory, which counts as not found. */
        if (st != OS_NOT_FOUND && st != OS_PATH_NOT_FOUND && st != OS_NO_VOLUME && st != OS_NAME_RANGE &&
            st != OS_INVALID_NAME && !(tipo == LX_DLL && st == OS_ACCESS_DENIED))
            return fallar(e, st, det_retencion, ruta, rlen, 0);
        if (tipo == LX_EXE)
            break;
    }
    return fallar(e, OS_NOT_FOUND, det_modulo, ruta, rlen, 0);
}

/* 1 if a registry entry is named ruta. */
static int nombrado(const struct os2exec *x, const char *ruta, uint32_t rlen)
{
    uint32_t i;

    for (i = 0; i < x->nmod; i++) {
        if (x->mod[i].ruta_len == rlen && iguales_sin_mayusculas(x->mod[i].ruta, rlen, ruta, rlen))
            return 1;
    }
    return 0;
}

/* Rejections of D-148 and D-150 (Spec S6b, «Registro global de módulos»). */
static enum os_status revisar(const struct lx_module *m, uint32_t tipo, const char *ruta, uint32_t len,
                              struct os2exec_error *e)
{
    struct lx_object o;
    struct lx_ref eip, esp;
    uint32_t i;

    if (lx_kind(m) != tipo)
        return fallar(e, OS_INVALID_ARGUMENT, "tipo de módulo", ruta, len, lx_kind(m));
    for (i = 1; i <= lx_object_count(m); i++) {
        if (lx_object(m, i, &o) != LX_OK)
            return fallar(e, OS_INVALID_ARGUMENT, "objeto", ruta, len, i);
        if (o.flags & OS2EXEC_LX_OBJ_SHARED)
            return fallar(e, OS_INVALID_ARGUMENT, "objeto compartido", ruta, len, i);
    }
    if (tipo != LX_DLL || lx_start(m, &eip, &esp) != LX_OK || eip.obj == 0)
        return OS_OK;
    if (!(m->flags & OS2EXEC_LX_INITINSTANCE))
        return fallar(e, OS_INVALID_ARGUMENT, "inicialización global", ruta, len, m->flags);
    if (!(m->flags & OS2EXEC_LX_TERMINSTANCE))
        return fallar(e, OS_INVALID_ARGUMENT, "terminación global", ruta, len, m->flags);
    if (lx_object(m, eip.obj, &o) != LX_OK || !(o.flags & OS2EXEC_LX_OBJ_BIG))
        return fallar(e, OS_INVALID_ARGUMENT, "entrada de 16 bits", ruta, len, eip.obj);
    return OS_OK;
}

/*
 * Lowest link base and end of the region of a module: every object, keeping
 * its relative layout. Returns 0 if an object wraps around 4 GB.
 */
static int extension(const struct lx_module *m, uint32_t *menor, uint32_t *fin)
{
    struct lx_object o;
    uint32_t i, f;

    *menor = 0xFFFFFFFFu;
    *fin = 0;
    for (i = 1; i <= lx_object_count(m); i++) {
        if (lx_object(m, i, &o) != LX_OK)
            return 0;
        f = redondear(o.vsize, PAGINA);
        if ((o.vsize != 0 && f == 0) || f > 0xFFFFFFFFu - o.base)
            return 0;
        if (o.base < *menor)
            *menor = o.base;
        if (o.base + f > *fin)
            *fin = o.base + f;
    }
    return lx_object_count(m) != 0 && *fin > *menor;
}

/* Highest ceiling of the private arenas of the live processes (D-157). */
static uint32_t techo(const struct os2exec *x)
{
    uint32_t i, t = ARENA_BASE;

    for (i = 0; i < OS2EXEC_MAX_PROCS; i++) {
        if (x->procs[i].vivo && arena_techo(&x->procs[i].arena) > t)
            t = arena_techo(&x->procs[i].arena);
    }
    return t;
}

/*
 * LX objects of m as DosQueryMem reports them (Spec S10, R6b; D-237): base,
 * vsize, LX access flags and the end of the object, which is the next 64 KB
 * boundary unless the next object or the end of the region comes first.
 */
static enum os_status objetos_del_modulo(struct os2exec_modulo *m, struct os2exec_error *e)
{
    uint32_t n = lx_object_count(&m->lx), i, fin;
    struct lx_object o;

    if (n > OS2EXEC_MAX_OBJETOS)
        return fallar(e, OS_QUOTA_EXCEEDED, "objetos", m->ruta, m->ruta_len, n);
    for (i = 0; i < n; i++) {
        if (lx_object(&m->lx, i + 1, &o) != LX_OK)
            return fallar(e, OS_INVALID_ARGUMENT, "objeto", m->ruta, m->ruta_len, i + 1);
        m->obj[i].base = o.base + m->delta;
        m->obj[i].bytes = o.vsize;
        m->obj[i].atrib = o.flags & (OS2EXEC_LX_OBJ_READ | OS2EXEC_LX_OBJ_WRITE | OS2EXEC_LX_OBJ_EXEC);
    }
    for (i = 0; i < n; i++) {
        fin = redondear(m->obj[i].base + m->obj[i].bytes, ARENA_GRANO);
        if (i + 1 < n && m->obj[i + 1].base > m->obj[i].base && m->obj[i + 1].base < fin)
            fin = m->obj[i + 1].base;
        if (fin > m->base + m->tam)
            fin = m->base + m->tam;
        m->obj[i].fin = m->obj[i].bytes == 0 ? m->obj[i].base : fin;
    }
    m->nobj = n;
    return OS_OK;
}

/*
 * D-203, precision of 21 December 2026: 1 if a file of n bytes, n >= 2,
 * starts with neither «MZ», «LX» nor «NE» (191); a shorter file, or one with
 * those bytes whatever fails after them, gives 193.
 */
static uint32_t firma_ajena(const uint8_t *d, uint32_t n)
{
    return n >= 2 && !((d[0] == 'M' && d[1] == 'Z') || (d[0] == 'L' && d[1] == 'X') || (d[0] == 'N' && d[1] == 'E'));
}

/*
 * Reads the module of the hold into m and checks it: LX, the rejections of
 * D-148 and D-150, its extent and, for a new DLL (nueva), its address in the
 * shared arena; then its objects (D-237). On a failure m keeps no bytes.
 */
static enum os_status poblar(struct os2exec *x, struct os2exec_proc *p, struct os2exec_modulo *m, uint32_t tipo,
                             int nueva, uint32_t hold, uint64_t tam, const char *ruta, uint32_t rlen,
                             struct os2exec_error *e)
{
    uint32_t menor, fin, base;
    enum os_status st;
    int r;

    if ((st = leer_modulo(x, p, m, hold, tam, ruta, rlen, e)) != OS_OK)
        return st;
    st = OS_OK;
    if ((r = lx_open(&m->lx, m->datos, m->datos_tam)) != LX_OK)
        st = fallar(e, OS_INVALID_ARGUMENT, det_lx, ruta, rlen, (uint32_t)r);
    else if ((st = revisar(&m->lx, tipo, ruta, rlen, e)) != OS_OK)
        ;
    else if (!extension(&m->lx, &menor, &fin))
        st = fallar(e, OS_INVALID_ARGUMENT, "objetos", ruta, rlen, 0);
    if (st != OS_OK) {
        e->firma_ajena = firma_ajena(m->datos, m->datos_tam);
        reserva_dejar(x, m);
        return st;
    }
    if (nueva) {
        m->tam = redondear(fin - menor, ARENA_GRANO);
        if (tipo == LX_DLL) {
            if (m->tam == 0 || arena_global_asignar(&x->global, m->tam, techo(x), &base) != 0) {
                reserva_dejar(x, m);
                return fallar(e, OS_NO_MEMORY, "arena compartida", ruta, rlen, fin - menor);
            }
        } else {
            base = menor;
        }
        copiar_nombre(m->ruta, ruta, rlen);
        m->ruta_len = rlen;
        m->tipo = tipo;
        m->base = base;
        m->delta = base - menor;
        m->ndeps = 0;
        m->instancias = 0;
        m->compartido = 0;
        m->init_global = 0;
    } else {
        /* An EXE read again (it has no global address): its layout may have changed. */
        m->tam = redondear(fin - menor, ARENA_GRANO);
        m->base = menor;
        m->delta = 0;
        m->ndeps = 0;
    }
    if ((st = objetos_del_modulo(m, e)) != OS_OK)
        reserva_dejar(x, m);
    return st;
}

/*
 * Index of the module nombre in the registry for the load of p (Spec H10,
 * H10a; D-343, 5 and 7): a DLL that this load already holds is reused;
 * otherwise the file is held on behalf of p before any byte is read, and
 * the registry entry of that file is reused, or read again for an EXE
 * without bytes, or registered if the file is new. nombre is a module name
 * (an import, or an EXE of the bootfs root) or, for an EXE, a path of the
 * forms of os2exec_cargar.
 */
static enum os_status registrar_modulo(struct os2exec *x, struct os2exec_proc *p, const char *nombre, size_t len,
                                       uint32_t tipo, uint32_t *idx, struct os2exec_error *e)
{
    char ruta[OS2EXEC_MAX_NOMBRE], unidad = 'D', dir[OS2EXEC_MAX_DIR];
    const char *pdir = dir;
    uint32_t rlen, i, hold = 0, dlen = 0;
    uint64_t archivo = 0, tam = 0;
    struct os2exec_modulo *m;
    enum os_status st;
    int32_t dl;

    e->dir_len = 0;
    if (tipo == LX_EXE && len > 0 && nombre[0] == '/') {
        /* A neutral path: the first letter of its volume (Spec H10, H10a). */
        struct os2path_map mapa = os2exec_mapa(x);
        size_t v;

        for (v = 1; v < len && nombre[v] != '/'; v++)
            ;
        for (unidad = 0, i = 0; i < OS2PATH_DRIVES && unidad == 0 && v < len; i++) {
            const char *vol = mapa.volume[i];
            size_t k;

            for (k = 0; vol != 0 && vol[k] != 0 && k + 1 < v && nombre[k + 1] == vol[k]; k++)
                ;
            if (vol != 0 && vol[k] == 0 && k + 1 == v)
                unidad = (char)('A' + i);
        }
        if (unidad == 0)
            return fallar(e, OS_INVALID_ARGUMENT, "nombre de módulo", nombre, len, 0);
        nombre += v + 1;
        len -= v + 1;
    } else if (tipo == LX_EXE && len >= 3 && nombre[1] == ':' && nombre[2] == '\\') {
        /* A full OS/2 path (Spec H10, H10b): the form of os2exec_buscar_exe. */
        unidad = mayuscula(nombre[0]);
        nombre += 3;
        len -= 3;
    }
    for (i = (uint32_t)len; i > 0 && nombre[i - 1] != '/' && nombre[i - 1] != '\\'; i--)
        ;
    if (tipo == LX_EXE && i > 0) {
        if ((dl = copiar_dir(dir, nombre, i - 1)) < 0)
            return fallar(e, OS_INVALID_ARGUMENT, "nombre de módulo", nombre, len, 0);
        dlen = (uint32_t)dl;
        nombre += i;
        len -= i;
    }
    e->unidad = unidad;
    if ((rlen = canonica(ruta, nombre, len, tipo == LX_DLL)) == 0)
        return fallar(e, OS_INVALID_ARGUMENT, "nombre de módulo", nombre, len, 0);
    for (i = 0; tipo == LX_DLL && i < p->n_retenidos; i++) {
        m = &x->mod[p->retenidos[i]];
        if (m->tipo == LX_DLL && m->ruta_len == rlen && iguales_sin_mayusculas(m->ruta, rlen, ruta, rlen)) {
            *idx = p->retenidos[i];
            return OS_OK;
        }
    }
    if (x->nmod == OS2EXEC_MAX_MODULOS && !nombrado(x, ruta, rlen))
        return fallar(e, OS_NO_MEMORY, "registro lleno", ruta, rlen, OS2EXEC_MAX_MODULOS);
    if (p->n_retenidos == sizeof p->retenidos)
        return fallar(e, OS_QUOTA_EXCEEDED, "retenciones", ruta, rlen, (uint32_t)sizeof p->retenidos);
    if ((st = retener(x, p, tipo, ruta, rlen, &unidad, &pdir, &dlen, &hold, &archivo, &tam, e)) != OS_OK)
        return st;
    for (i = 0; i < x->nmod && x->mod[i].archivo != archivo; i++)
        ;
    if (i < x->nmod) {
        m = &x->mod[i];
        if (m->tipo != tipo)
            return fallar(e, OS_INVALID_ARGUMENT, "tipo de módulo", ruta, rlen, m->tipo);
        if (m->datos == 0 && (st = poblar(x, p, m, tipo, 0, hold, tam, ruta, rlen, e)) != OS_OK)
            return st;
    } else {
        if (x->nmod == OS2EXEC_MAX_MODULOS)
            return fallar(e, OS_NO_MEMORY, "registro lleno", ruta, rlen, OS2EXEC_MAX_MODULOS);
        m = &x->mod[x->nmod];
        if ((st = poblar(x, p, m, tipo, 1, hold, tam, ruta, rlen, e)) != OS_OK)
            return st;
        m->unidad = unidad;
        m->dir_len = (uint32_t)copiar_dir(m->dir, pdir, dlen);
        m->archivo = archivo;
        i = x->nmod++;
    }
    p->retenidos[p->n_retenidos++] = (uint8_t)i;
    *idx = i;
    return OS_OK;
}

/*
 * registrar_modulo, and on a failure whether its module is the EXE: the
 * pObjname of DosExecPgm is the full path of an EXE and the name of a DLL
 * (I-10; D-203, precisions of 21 and 22 December 2026).
 */
static enum os_status registrar(struct os2exec *x, struct os2exec_proc *p, const char *nombre, size_t len,
                                uint32_t tipo, uint32_t *idx, struct os2exec_error *e)
{
    enum os_status st = registrar_modulo(x, p, nombre, len, tipo, idx, e);

    if (st != OS_OK)
        e->is_exe = tipo == LX_EXE;
    return st;
}

/* Registry index of every imported module of mod (registering the new ones). */

static enum os_status resolver_deps(struct os2exec *x, struct os2exec_proc *p, uint32_t mod,
                                    struct os2exec_error *e)
{
    struct os2exec_modulo *m = &x->mod[mod];
    uint32_t n = lx_import_count(&m->lx), i, d;
    const char *nombre;
    size_t len;
    enum os_status st;

    if (n > OS2EXEC_MAX_DEPS)
        return fallar(e, OS_QUOTA_EXCEEDED, "módulos importados", m->ruta, m->ruta_len, n);
    m->ndeps = 0;
    for (i = 1; i <= n; i++) {
        if (lx_import_module(&m->lx, i, &nombre, &len) != LX_OK)
            return fallar(e, OS_INVALID_ARGUMENT, "LX", m->ruta, m->ruta_len, i);
        if ((st = registrar(x, p, nombre, len, LX_DLL, &d, e)) != OS_OK)
            return st;
        m->deps[i - 1] = (uint8_t)d;
        m->ndeps = i;
    }
    return OS_OK;
}

uint32_t os2exec_base_objeto(const struct os2exec *x, uint32_t mod, uint32_t obj)
{
    struct lx_object o;

    if (mod >= x->nmod || lx_object(&x->mod[mod].lx, obj, &o) != LX_OK)
        return 0;
    return o.base + x->mod[mod].delta;
}

void os2exec_nombre_corto(const struct os2exec_modulo *m, const char **nombre, size_t *len)
{
    size_t n = m->ruta_len;

    while (n > 0 && m->ruta[n - 1] != '.')
        n--;
    *nombre = m->ruta;
    *len = n > 0 ? n - 1 : m->ruta_len;
}

/* --- Processes ---------------------------------------------------------------------- */

static enum os_status vm_reserve(void *ctx, uint64_t addr, uint64_t size, uint32_t prot)
{
    struct os2exec_proc *p = ctx;

    return p->x->ops->reserve(p->x->ops->ctx, p->proc, addr, size, ARENA_GRANO, prot, OS2EXEC_EXACT);
}

static enum os_status vm_commit(void *ctx, uint64_t addr, uint64_t size, uint32_t prot)
{
    struct os2exec_proc *p = ctx;

    return p->x->ops->commit(p->x->ops->ctx, p->proc, addr, size, prot, 0);
}

static enum os_status vm_release(void *ctx, uint64_t addr)
{
    struct os2exec_proc *p = ctx;

    return p->x->ops->release(p->x->ops->ctx, p->proc, addr, 0);
}

struct os2exec_proc *os2exec_proc_nuevo(struct os2exec *x, os_procid_t proc)
{
    uint32_t i, k;

    for (i = 0; i < OS2EXEC_MAX_PROCS; i++) {
        struct os2exec_proc *p = &x->procs[i];

        if (p->vivo)
            continue;
        p->vivo = 1;
        p->liberando = 0;
        p->proc = proc;
        p->x = x;
        p->n = 0;
        p->estado = OS2EXEC_CREADO;
        p->tib = p->entorno = p->bloque = 0;
        p->eip0 = p->esp0 = 0;
        p->eip_hilo = 0;
        for (k = 0; k < OS2EXEC_MAX_HILOS; k++)
            p->hilos[k] = (struct os2exec_hilo){ 0 };
        /* Thread 1: TCB 1 and TID 1, created by os2exec_iniciar_hilo (Spec S10, R5b). */
        p->hilos[0] = (struct os2exec_hilo){ .tcb = 1, .tid = 1, .estado = OS2EXEC_HILO_ARRANCADO,
                                             .ulpri = OS2EXEC_TIB2_PRI };
        p->n_init = 0;
        p->llamadas = 0;
        p->eip_term = 0;
        p->en_term = 0;
        p->foco_senales = 0;
        p->retenciones = 0;
        p->n_retenidos = 0;
        p->carga_unidad = 'C';   /* Spec H10, H10b: «.» of LIBPATH, C:\ unless os2exec_crear says otherwise */
        p->carga_dir = "";
        p->carga_dir_len = 0;
        arena_init_global(&p->arena, &x->global);
        p->vm.ctx = p;
        p->vm.reserve = vm_reserve;
        p->vm.commit = vm_commit;
        p->vm.release = vm_release;
        return p;
    }
    return 0;
}

void os2exec_descargar(struct os2exec *x, struct os2exec_proc *p)
{
    uint32_t i;

    for (i = 0; i < p->n; i++) {
        struct os2exec_modulo *m = &x->mod[p->inst[i].mod];

        if (m->instancias > 0)
            m->instancias--;
        /* Spec H10, H10a: the bytes of an EXE go with its last instance; a DLL keeps them. */
        if (m->instancias == 0 && m->tipo == LX_EXE)
            reserva_dejar(x, m);
    }
    p->n = 0;
    p->n_retenidos = 0;
    arena_init_global(&p->arena, &x->global);
    p->vivo = 0;
    p->liberando = 0;
}

static int instanciado(const struct os2exec_proc *p, uint32_t mod)
{
    uint32_t i;

    for (i = 0; i < p->n; i++) {
        if (p->inst[i].mod == mod)
            return 1;
    }
    return 0;
}

/*
 * Depth-first walk (Spec S6b, «Carga de una instancia», step 4): a module is
 * instantiated the first time it is reached, then its imports in order. A
 * module already instantiated in the process is not loaded again.
 */
static enum os_status instanciar(struct os2exec *x, struct os2exec_proc *p, uint32_t mod, struct os2exec_error *e)
{
    enum os_status st;
    uint32_t i;

    if (instanciado(p, mod))
        return OS_OK;
    if (p->n == OS2EXEC_MAX_INSTANCIAS)
        return fallar(e, OS_QUOTA_EXCEEDED, "instancias", x->mod[mod].ruta, x->mod[mod].ruta_len,
                      OS2EXEC_MAX_INSTANCIAS);
    p->inst[p->n].mod = (uint8_t)mod;
    p->inst[p->n].inicializada = 0;
    p->n++;
    x->mod[mod].instancias++;
    if ((st = resolver_deps(x, p, mod, e)) != OS_OK)
        return st;
    for (i = 0; i < x->mod[mod].ndeps; i++) {
        if ((st = instanciar(x, p, x->mod[mod].deps[i], e)) != OS_OK)
            return st;
    }
    return OS_OK;
}

/* --- Import resolution (Spec S6b, «Carga de una instancia», step 6) -------------------- */

struct resolucion {
    struct os2exec *x;
    uint32_t mod;               /* module whose pages are being fixed up */
    struct os2exec_error *e;
};

static int resolver(void *arg, uint32_t imp, const char *nombre, size_t nlen, uint32_t ordinal, uint32_t *valor)
{
    struct resolucion *r = arg;
    struct os2exec *x = r->x;
    const struct os2exec_modulo *m = &x->mod[r->mod], *t;
    const char *imp_nombre;
    size_t imp_len;
    struct lx_entry en;
    uint32_t id, base;
    int st;

    if (imp == 0 || imp > m->ndeps || lx_import_module(&m->lx, imp, &imp_nombre, &imp_len) != LX_OK)
        return fallar(r->e, OS_INVALID_ARGUMENT, "módulo importado", m->ruta, m->ruta_len, imp);
    t = &x->mod[m->deps[imp - 1]];
    if (nombre != 0 && lx_export_by_name(&t->lx, nombre, nlen, &ordinal) != LX_OK)
        return fallar(r->e, OS_NOT_FOUND, det_nombre, t->ruta, t->ruta_len, 0);
    /* The private ordinals of DOSCALLS are not importable (Spec S6b, R1). */
    if (ordinal >= GEN_PRIVATE_ORDINAL_FIRST && ordinal <= GEN_PRIVATE_ORDINAL_LAST &&
        iguales_sin_mayusculas(t->ruta, t->ruta_len, OS2EXEC_DOSCALLS, sizeof OS2EXEC_DOSCALLS - 1))
        return fallar(r->e, OS_INVALID_ARGUMENT, "ordinal privado", t->ruta, t->ruta_len, ordinal);
    /* Absolute constants of the map (D-42). */
    id = gen_dll_id(imp_nombre, (uint32_t)imp_len);
    if (id != 0 && gen_constant_lookup(id, ordinal, valor))
        return 0;
    st = lx_entry(&t->lx, ordinal, &en);
    if (st == LX_E_RANGE)
        return fallar(r->e, OS_NOT_FOUND, det_ordinal, t->ruta, t->ruta_len, ordinal);
    if (st != LX_OK)
        return fallar(r->e, OS_INVALID_ARGUMENT, "entrada", t->ruta, t->ruta_len, ordinal);
    if (en.type == LX_ENTRY_FWD)
        return fallar(r->e, OS_INVALID_ARGUMENT, "forwarder", t->ruta, t->ruta_len, ordinal);
    if (en.obj == 0) {
        *valor = en.off;   /* absolute entry (LX §2.8.4) */
        return 0;
    }
    base = os2exec_base_objeto(x, m->deps[imp - 1], en.obj);
    if (base == 0 || en.off > 0xFFFFFFFFu - base)
        return fallar(r->e, OS_INVALID_ARGUMENT, "entrada", t->ruta, t->ruta_len, ordinal);
    *valor = base + en.off;
    return 0;
}

/*
 * Spec H6b, R2 (D-273, 2): the executable target of a 16:16 fixup with the
 * alias flag. The target must be in an executable 16:16 alias object (an
 * internal one, or one of the imported VIOCALLS or KBDCALLS). Its layout was
 * checked when its module was loaded (alias_alineados), so its tiled
 * selector and the offset make a valid far call. The value is
 * selector << 16 | offset with the compatibility mapping (docs/fuentes.md,
 * «Transición a 16 bits de las sondas»).
 */
#define TILE 0x10000u
#define REGION_TILED 0x20000000u   /* 512 MB (D-16) */

static int alias16(void *arg, uint32_t imp, uint32_t flat, uint32_t *selofs)
{
    struct resolucion *r = arg;
    struct os2exec *x = r->x;
    const struct os2exec_modulo *m = &x->mod[r->mod], *t;
    uint32_t dmod = r->mod, i, base;
    struct lx_object o;

    if (imp != 0) {
        if (imp > m->ndeps)
            return fallar(r->e, OS_INVALID_ARGUMENT, "módulo importado", m->ruta, m->ruta_len, imp);
        dmod = m->deps[imp - 1];
        t = &x->mod[dmod];
        if (!iguales_sin_mayusculas(t->ruta, t->ruta_len, OS2EXEC_VIOCALLS, sizeof OS2EXEC_VIOCALLS - 1) &&
            !iguales_sin_mayusculas(t->ruta, t->ruta_len, OS2EXEC_KBDCALLS, sizeof OS2EXEC_KBDCALLS - 1))
            return fallar(r->e, OS_INVALID_ARGUMENT, "importación de 16 bits", t->ruta, t->ruta_len, imp);
    }
    t = &x->mod[dmod];
    for (i = 1; i <= lx_object_count(&t->lx); i++) {
        if (lx_object(&t->lx, i, &o) != LX_OK)
            break;
        base = os2exec_base_objeto(x, dmod, i);
        if (flat < base || flat - base >= o.vsize)
            continue;
        if ((o.flags & (LX_OBJ_ALIAS16 | LX_OBJ_EXEC)) != (LX_OBJ_ALIAS16 | LX_OBJ_EXEC))
            return fallar(r->e, OS_INVALID_ARGUMENT, "destino de 16 bits", t->ruta, t->ruta_len, i);
        *selofs = ((flat >> 13) | 7u) << 16 | (flat & 0xFFFFu);
        return 0;
    }
    return fallar(r->e, OS_INVALID_ARGUMENT, "destino de 16 bits", t->ruta, t->ruta_len, 0);
}

/*
 * D-277 (4): every 16:16 alias object of the module starts on a 64 KB
 * boundary below 512 MB and is at most 64 KB long, so that one tiled
 * selector covers it. A misaligned object is rejected, not moved: it is a
 * limitation of this loader, not a rule of OS/2 (Spec H6b, «Preguntas
 * abiertas»). The rejection names the module, the object and the base.
 */
static enum os_status alias_alineados(const struct os2exec_modulo *m, const uint32_t *bases, uint32_t n,
                                      struct os2exec_error *e)
{
    struct lx_object o;
    uint32_t i;

    for (i = 1; i <= n; i++) {
        if (lx_object(&m->lx, i, &o) != LX_OK || !(o.flags & LX_OBJ_ALIAS16))
            continue;
        if (bases[i - 1] % TILE != 0 || bases[i - 1] >= REGION_TILED) {
            fallar(e, OS_INVALID_ARGUMENT, "objeto 16:16 desalineado", m->ruta, m->ruta_len, i);
            e->direccion = bases[i - 1];
            return OS_INVALID_ARGUMENT;
        }
        if (o.vsize > TILE)
            return fallar(e, OS_INVALID_ARGUMENT, "objeto 16:16 de más de 64 KB", m->ruta, m->ruta_len, i);
    }
    return OS_OK;
}

/* --- Pages (Spec S6b, «Carga de una instancia», step 5) ------------------------------- */

/* Rights of an object: R and X always (D-81), W with 0002h. */
static uint32_t prot_objeto(uint32_t flags)
{
    return OS2EXEC_PROT_R | OS2EXEC_PROT_X | ((flags & OS2EXEC_LX_OBJ_WRITE) ? OS2EXEC_PROT_W : 0);
}

static enum os_status reservar_objeto(struct os2exec *x, struct os2exec_proc *p, const struct os2exec_modulo *m,
                                      uint32_t i, const struct lx_object *o, uint32_t dir, uint32_t tam,
                                      struct os2exec_error *e)
{
    uint32_t st;

    if (m->tipo == LX_EXE) {
        /* Exact reservations of lib/os2mem in the private arena. */
        st = os2mem_objeto(&p->arena, &p->vm, dir, tam,
                           PAG_READ | PAG_EXECUTE | ((o->flags & OS2EXEC_LX_OBJ_WRITE) ? PAG_WRITE : 0));
        if (st == ERROR_NOT_ENOUGH_MEMORY)
            return fallar(e, OS_NO_MEMORY, "arena privada", m->ruta, m->ruta_len, i);
        if (st == OS2MEM_INTERNO)
            return fallar(e, OS_INTERNAL, "vmctl", m->ruta, m->ruta_len, i);
        if (st != 0)
            return fallar(e, OS_INVALID_ARGUMENT, "objeto", m->ruta, m->ruta_len, i);
        /* What DosQueryMem reports: vsize and the LX flags of the object (D-237). */
        arena_describir(&p->arena, arena_buscar(&p->arena, dir), o->vsize,
                        o->flags & (OS2EXEC_LX_OBJ_READ | OS2EXEC_LX_OBJ_WRITE | OS2EXEC_LX_OBJ_EXEC));
        return OS_OK;
    }
    st = x->ops->reserve(x->ops->ctx, p->proc, dir, tam, PAGINA, prot_objeto(o->flags),
                         OS2EXEC_EXACT | OS2EXEC_COMMIT);
    if (st != OS_OK)
        return fallar(e, (enum os_status)st, "vmctl.reserve", m->ruta, m->ruta_len, i);
    return OS_OK;
}

static enum os_status cargar_modulo(struct os2exec *x, struct os2exec_proc *p, uint32_t mod, struct os2exec_error *e)
{
    const struct os2exec_modulo *m = &x->mod[mod];
    uint32_t bases[OS2EXEC_MAX_OBJETOS], i, k, n = lx_object_count(&m->lx), dir, tam;
    struct resolucion res = { x, mod, e };
    struct lx_reloc reloc;
    struct lx_object o;
    enum os_status st;
    uint8_t *win;
    int r, rerr;

    if (n > OS2EXEC_MAX_OBJETOS)
        return fallar(e, OS_QUOTA_EXCEEDED, "objetos", m->ruta, m->ruta_len, n);
    for (i = 1; i <= n; i++)
        bases[i - 1] = os2exec_base_objeto(x, mod, i);
    reloc.bases = bases;
    reloc.resolve = resolver;
    reloc.arg = &res;
    reloc.alias16 = alias16;
    reloc.sel32 = SEL_CODIGO;   /* 06h: back to the flat 32-bit code (D-88, D-273) */
    /* D-273 (1): every fixup of the module is validated before any object is
     * reserved or written, so that a rejection leaves nothing half done. */
    if ((st = alias_alineados(m, bases, n, e)) != OS_OK)
        return st;
    rerr = 0;
    r = lx_check_fixups(&m->lx, &reloc, &rerr, &i, &k);
    if (r == LX_E_RESOLVE)
        return (enum os_status)rerr;   /* resolver or alias16 already filled *e */
    if (r != LX_OK)
        return fallar(e, OS_INVALID_ARGUMENT, "LX", m->ruta, m->ruta_len, (uint32_t)r);
    for (i = 1; i <= n; i++) {
        if (lx_object(&m->lx, i, &o) != LX_OK)
            return fallar(e, OS_INVALID_ARGUMENT, "objeto", m->ruta, m->ruta_len, i);
        dir = bases[i - 1];
        tam = redondear(o.vsize, PAGINA);
        if (tam == 0)
            continue;   /* nothing to map */
        if ((st = reservar_objeto(x, p, m, i, &o, dir, tam, e)) != OS_OK)
            return st;
        if ((st = x->ops->load_map(x->ops->ctx, p->proc, dir, tam, &win)) != OS_OK)
            return fallar(e, st, "vmctl.load_map", m->ruta, m->ruta_len, i);
        r = LX_OK;
        for (k = 0; k < tam / PAGINA; k++) {
            rerr = 0;
            r = lx_page(&m->lx, i, k + 1, win + (size_t)k * PAGINA);
            if (r == LX_OK)
                r = lx_fixups(&m->lx, i, k + 1, &reloc, win + (size_t)k * PAGINA, &rerr);
            if (r != LX_OK)
                break;
        }
        st = x->ops->load_unmap(x->ops->ctx, p->proc);
        if (r == LX_E_RESOLVE)
            return (enum os_status)rerr;   /* resolver already filled *e */
        if (r != LX_OK)
            return fallar(e, OS_INVALID_ARGUMENT, "LX", m->ruta, m->ruta_len, (uint32_t)r);
        if (st != OS_OK)
            return fallar(e, st, "vmctl.load_unmap", m->ruta, m->ruta_len, i);
        /* Spec H6b, R3 (D-275, 1 and 3): listed for the LDT of the process, as
         * code if executable (0004h), else read-write or read-only data. */
        st = os2exec_ldt_agregar(x, p, dir, o.vsize,
                                 (o.flags & OS2EXEC_LX_OBJ_EXEC)    ? OS2EXEC_LDT_CODIGO
                                 : (o.flags & OS2EXEC_LX_OBJ_WRITE) ? OS2EXEC_LDT_DATOS
                                                                    : OS2EXEC_LDT_LECTURA,
                                 0);
        if (st != OS_OK)
            return fallar(e, st, "LDT", m->ruta, m->ruta_len, i);
    }
    return OS_OK;
}

enum os_status os2exec_cargar(struct os2exec *x, struct os2exec_proc *p, const char *ruta, size_t len,
                              struct os2exec_error *e)
{
    enum os_status st;
    uint32_t exe, dos, i;

    e->estado = OS_OK;
    e->detalle = 0;
    e->modulo[0] = 0;
    e->valor = 0;
    e->direccion = 0;
    e->unidad = 'D';
    e->is_exe = 0;
    e->firma_ajena = 0;
    if ((st = registrar(x, p, ruta, len, LX_EXE, &exe, e)) != OS_OK)
        return st;
    if ((st = instanciar(x, p, exe, e)) != OS_OK)
        return st;
    /*
     * DOSCALLS is loaded implicitly if nobody imported it: every process
     * needs it for the trampoline and DOS_EXIT_STUB (Spec S6b,
     * implementation decision 7). It is the only implicit load.
     */
    if ((st = registrar(x, p, "DOSCALLS", 8, LX_DLL, &dos, e)) != OS_OK) {
        if (e->detalle == det_modulo)
            e->detalle = "DOSCALLS";
        return st;
    }
    if ((st = instanciar(x, p, dos, e)) != OS_OK)
        return st;
    for (i = 0; i < p->n; i++) {
        if ((st = cargar_modulo(x, p, p->inst[i].mod, e)) != OS_OK) {
            e->unidad = x->mod[p->inst[i].mod].unidad;
            e->is_exe = x->mod[p->inst[i].mod].tipo == LX_EXE;
            return st;
        }
    }
    return OS_OK;
}

int os2exec_buscar_dir(const struct os2exec *x, const struct os2exec_proc *p, uint32_t addr, uint32_t *mod,
                       uint32_t *off)
{
    struct lx_object o;
    uint32_t i, k, base;

    for (i = 0; i < p->n; i++) {
        const struct os2exec_modulo *m = &x->mod[p->inst[i].mod];

        for (k = 1; k <= lx_object_count(&m->lx); k++) {
            if (lx_object(&m->lx, k, &o) != LX_OK)
                break;
            base = o.base + m->delta;
            if (addr >= base && addr - base < o.vsize) {
                *mod = p->inst[i].mod;
                *off = addr - m->base;
                return 1;
            }
        }
    }
    return 0;
}

/* --- DosQueryMem (Spec S10, R6b; D-237) ------------------------------------------------ */

uint32_t os2exec_consultar_mem(const struct os2exec *x, const struct os2exec_proc *p, uint32_t addr, uint32_t size,
                               uint32_t *len, uint32_t *flags)
{
    struct os2mem_vista v;
    uint32_t i, k;
    int r;

    *len = size;
    *flags = 0;
    if (size == 0)
        return ERROR_INVALID_PARAMETER;
    if ((r = arena_contiene(&p->arena, addr)) >= 0) {
        v = os2mem_vista_reserva(&p->arena.r[r]);
        os2mem_tramo(&v, addr, size, len, flags);
        return 0;
    }
    /* The objects of the DLLs of the process: shared by class (D-237, (d)). */
    for (i = 0; i < p->n; i++) {
        const struct os2exec_modulo *m = &x->mod[p->inst[i].mod];

        if (m->tipo != LX_DLL)
            continue;
        for (k = 0; k < m->nobj; k++) {
            const struct os2exec_objeto *o = &m->obj[k];

            if (addr < o->base || addr - o->base >= o->fin - o->base)
                continue;
            v.base = o->base;
            v.fin = o->fin;
            v.bytes = o->bytes;
            v.atrib = o->atrib;
            v.comprometido = 1;
            v.compartido = 1;
            os2mem_tramo(&v, addr, size, len, flags);
            return 0;
        }
    }
    return ERROR_INVALID_ADDRESS;
}

/* Length of a canonical module name without its extension (D-203: «the name of the module»). */
static uint32_t sin_extension(const char *m)
{
    uint32_t n = 0, punto = 0;

    for (; m[n] != 0; n++) {
        if (m[n] == '.')
            punto = n;
    }
    return punto != 0 ? punto : n;
}

uint32_t os2exec_ruta_fallo(const struct os2exec_error *e, char ruta[OS2EXEC_MAX_RUTA])
{
    uint32_t n = 3, k;

    ruta[0] = e->unidad;
    ruta[1] = ':';
    ruta[2] = '\\';
    for (k = 0; k < e->dir_len && k < OS2EXEC_MAX_DIR && n + 1 < OS2EXEC_MAX_RUTA; k++)
        ruta[n++] = e->dir[k];
    if (e->dir_len > 0 && n + 1 < OS2EXEC_MAX_RUTA)
        ruta[n++] = '\\';
    for (k = 0; e->modulo[k] != 0 && n + 1 < OS2EXEC_MAX_RUTA; k++)
        ruta[n++] = e->modulo[k];
    return n;
}

uint32_t os2exec_apiret_fallo(const struct os2exec_error *e, char obj[OS2EXEC_MAX_RUTA], uint32_t *obj_len)
{
    uint32_t apiret, k;

    *obj_len = OS2EXEC_SIN_OBJETO;
    switch (os2exec_clase_fallo(e)) {
    case OS2EXEC_FALLO_MODULO:
        /* A DLL that does not exist: 2 with the name of the module without extension (D-203). */
        for (k = 0; k < sin_extension(e->modulo); k++)
            obj[k] = e->modulo[k];
        *obj_len = k;
        return ERROR_FILE_NOT_FOUND;
    case OS2EXEC_FALLO_FORMATO:
    case OS2EXEC_FALLO_RECHAZO:
        apiret = ERROR_BAD_EXE_FORMAT;   /* D-203; a rejection of the loader, provisional */
        break;
    case OS2EXEC_FALLO_FIRMA:
        apiret = ERROR_INVALID_EXE_SIGNATURE;   /* precision of 21 December 2026 */
        break;
    case OS2EXEC_FALLO_COMPARTIDO:
        apiret = ERROR_SHARING_VIOLATION;   /* Spec H10, H10a (D-343, 5); I-10 */
        break;
    case OS2EXEC_FALLO_LECTURA:
        apiret = ERROR_NOT_READY;   /* provisional (precisions of 21 and 22 December 2026) */
        break;
    case OS2EXEC_FALLO_LIMITE:
        return ERROR_NO_PROC_SLOTS;
    default:
        return ERROR_NOT_ENOUGH_MEMORY;
    }
    /* The full path of the EXE, on its drive (H10a) and in its directory (H10b); the name of a DLL
     * without its extension (precisions of 21 and 22 December 2026; x9 of the first session). */
    if (e->is_exe) {
        *obj_len = os2exec_ruta_fallo(e, obj);
    } else {
        for (k = 0; k < sin_extension(e->modulo); k++)
            obj[k] = e->modulo[k];
        *obj_len = k;
    }
    return apiret;
}

/* Appends the text s to linea (cap bytes), from *n; returns the new length. */
static uint32_t anadir(char *linea, uint32_t cap, uint32_t n, const char *s, uint32_t len)
{
    uint32_t k;

    for (k = 0; k < len && n + 1 < cap; k++)
        linea[n++] = s[k];
    return n;
}

uint32_t os2exec_linea_dispositivo(const char *op, enum os_status st, const char *ruta, uint32_t rlen, char *linea,
                                   uint32_t cap)
{
    const char *nombre = os_status_name(st);
    uint32_t n = 0, k;

    if (cap == 0)
        return 0;
    for (k = 0; op[k] != 0; k++)
        ;
    n = anadir(linea, cap, n, op, k);
    n = anadir(linea, cap, n, " ", 1);
    for (k = 0; nombre[k] != 0; k++)
        ;
    n = anadir(linea, cap, n, nombre, k);
    n = anadir(linea, cap, n, " ", 1);
    n = anadir(linea, cap, n, ruta, rlen);
    linea[n] = 0;
    return n;
}

enum os2exec_clase_fallo os2exec_clase_fallo(const struct os2exec_error *e)
{
    /* Spec H10, H10a: a failure of the device or a corrupt volume is never memory
     * (D-343, precision of 18 December 2026), in files.read and, since the maintenance
     * after H10c, in files.hold (D-203, precision of 22 December 2026). */
    if ((e->detalle == det_lectura || e->detalle == det_retencion) &&
        (e->estado == OS_IO_ERROR || e->estado == OS_CORRUPT))
        return OS2EXEC_FALLO_LECTURA;
    switch (e->estado) {
    case OS_NOT_FOUND:
        if (e->detalle == det_modulo)
            return OS2EXEC_FALLO_MODULO;
        if (e->detalle == det_nombre || e->detalle == det_ordinal)
            return OS2EXEC_FALLO_IMPORTACION;
        return OS2EXEC_FALLO_OTRO;
    case OS_INVALID_ARGUMENT:
        if (e->firma_ajena)
            return OS2EXEC_FALLO_FIRMA;   /* D-203, precision of 21 December 2026: 191 */
        return e->detalle == det_lx ? OS2EXEC_FALLO_FORMATO : OS2EXEC_FALLO_RECHAZO;
    case OS_NO_MEMORY:
        return OS2EXEC_FALLO_MEMORIA;
    case OS_QUOTA_EXCEEDED:
        return OS2EXEC_FALLO_LIMITE;
    case OS_BUSY:
        /* Spec H10, H10a (D-343, 5): a writer has the module open. */
        return e->detalle == det_retencion ? OS2EXEC_FALLO_COMPARTIDO : OS2EXEC_FALLO_OTRO;
    default:
        return OS2EXEC_FALLO_OTRO;
    }
}
