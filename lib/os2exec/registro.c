/*
 * Global module registry and loading of instances (Spec S6b, R3; D-148,
 * D-149, D-157). See os2exec.h.
 */

#include "arranque.h"
#include "flags.h"
#include "gen_constants.h"
#include "gen_errors.h"
#include "internas.h"
#include "os2exec.h"
#include "selectores.h"

#define PAGINA 0x1000u

/* Detail of a module missing from the bootfs, and of an import that does not exist. */
static const char det_modulo[] = "módulo";
static const char det_nombre[] = "nombre";
static const char det_ordinal[] = "ordinal";
static const char det_lx[] = "LX";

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
}

int os2exec_mod_de_hmod(const struct os2exec *x, uint32_t hmod)
{
    return hmod >= 1 && hmod <= x->nmod ? (int)(hmod - 1) : -1;
}

/* Looks up the canonical path in the root of the bootfs, ignoring case (D-149). */
static int buscar_archivo(const struct os2exec *x, const char *ruta, uint32_t len, struct os2exec_archivo *f)
{
    size_t pos = 0;
    int r;

    while ((r = x->ops->bootfs_next(x->ops->ctx, &pos, f)) == 1) {
        if (iguales_sin_mayusculas(f->nombre, f->nombre_len, ruta, len))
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
 * Index of the module nombre in the registry; registers it if it is new
 * (file, LX, rejections and, for a DLL, its global address).
 */
static enum os_status registrar(struct os2exec *x, const char *nombre, size_t len, uint32_t tipo, uint32_t *idx,
                                struct os2exec_error *e)
{
    char ruta[OS2EXEC_MAX_NOMBRE];
    uint32_t rlen = canonica(ruta, nombre, len, tipo == LX_DLL), i, menor, fin, base;
    struct os2exec_archivo f;
    struct os2exec_modulo *m;
    enum os_status st;
    int r;

    if (rlen == 0)
        return fallar(e, OS_INVALID_ARGUMENT, "nombre de módulo", nombre, len, 0);
    for (i = 0; i < x->nmod; i++) {
        if (x->mod[i].ruta_len == rlen && iguales_sin_mayusculas(x->mod[i].ruta, rlen, ruta, rlen)) {
            if (x->mod[i].tipo != tipo)
                return fallar(e, OS_INVALID_ARGUMENT, "tipo de módulo", ruta, rlen, x->mod[i].tipo);
            *idx = i;
            return OS_OK;
        }
    }
    if (x->nmod == OS2EXEC_MAX_MODULOS)
        return fallar(e, OS_NO_MEMORY, "registro lleno", ruta, rlen, OS2EXEC_MAX_MODULOS);
    if (!buscar_archivo(x, ruta, rlen, &f))
        return fallar(e, OS_NOT_FOUND, det_modulo, ruta, rlen, 0);
    m = &x->mod[x->nmod];
    if ((r = lx_open(&m->lx, f.datos, f.tam)) != LX_OK)
        return fallar(e, OS_INVALID_ARGUMENT, det_lx, ruta, rlen, (uint32_t)r);
    if ((st = revisar(&m->lx, tipo, ruta, rlen, e)) != OS_OK)
        return st;
    if (!extension(&m->lx, &menor, &fin))
        return fallar(e, OS_INVALID_ARGUMENT, "objetos", ruta, rlen, 0);
    m->tam = redondear(fin - menor, ARENA_GRANO);
    if (tipo == LX_DLL) {
        if (m->tam == 0 || arena_global_asignar(&x->global, m->tam, techo(x), &base) != 0)
            return fallar(e, OS_NO_MEMORY, "arena compartida", ruta, rlen, fin - menor);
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
    if ((st = objetos_del_modulo(m, e)) != OS_OK)
        return st;
    *idx = x->nmod++;
    return OS_OK;
}

/* Registry index of every imported module of mod (registering the new ones). */

static enum os_status resolver_deps(struct os2exec *x, uint32_t mod, struct os2exec_error *e)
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
        if ((st = registrar(x, nombre, len, LX_DLL, &d, e)) != OS_OK)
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
        if (x->mod[p->inst[i].mod].instancias > 0)
            x->mod[p->inst[i].mod].instancias--;
    }
    p->n = 0;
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
    if ((st = resolver_deps(x, mod, e)) != OS_OK)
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
    if ((st = registrar(x, ruta, len, LX_EXE, &exe, e)) != OS_OK)
        return st;
    if ((st = instanciar(x, p, exe, e)) != OS_OK)
        return st;
    /*
     * DOSCALLS is loaded implicitly if nobody imported it: every process
     * needs it for the trampoline and DOS_EXIT_STUB (Spec S6b,
     * implementation decision 7). It is the only implicit load.
     */
    if ((st = registrar(x, "DOSCALLS", 8, LX_DLL, &dos, e)) != OS_OK) {
        if (e->detalle == det_modulo)
            e->detalle = "DOSCALLS";
        return st;
    }
    if ((st = instanciar(x, p, dos, e)) != OS_OK)
        return st;
    for (i = 0; i < p->n; i++) {
        if ((st = cargar_modulo(x, p, p->inst[i].mod, e)) != OS_OK)
            return st;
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

enum os2exec_clase_fallo os2exec_clase_fallo(const struct os2exec_error *e)
{
    switch (e->estado) {
    case OS_NOT_FOUND:
        if (e->detalle == det_modulo)
            return OS2EXEC_FALLO_MODULO;
        if (e->detalle == det_nombre || e->detalle == det_ordinal)
            return OS2EXEC_FALLO_IMPORTACION;
        return OS2EXEC_FALLO_OTRO;
    case OS_INVALID_ARGUMENT:
        return e->detalle == det_lx ? OS2EXEC_FALLO_FORMATO : OS2EXEC_FALLO_RECHAZO;
    case OS_NO_MEMORY:
        return OS2EXEC_FALLO_MEMORIA;
    case OS_QUOTA_EXCEEDED:
        return OS2EXEC_FALLO_LIMITE;
    default:
        return OS2EXEC_FALLO_OTRO;
    }
}
