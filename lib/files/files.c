/*
 * Core of the files server (Spec S12, R2; D-254 to D-256). See files.h.
 */

#include "files.h"

/* --- Blocks ------------------------------------------------------------------- */

static uint8_t *bloque(struct files_fs *fs, uint32_t b)
{
    return fs->datos + (uint64_t)b * FILES_BLOQUE;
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
static uint32_t bloque_k(const struct files_fs *fs, const struct files_archivo *a, uint32_t k)
{
    uint32_t b = a->primero;

    while (k-- && b != FILES_NADA)
        b = fs->sig[b];
    return b;
}

/* Grows the chain of a to nb blocks, in zero; 0 if there are no free blocks (nothing changes). */
static int crecer(struct files_fs *fs, struct files_archivo *a, uint32_t nb)
{
    uint32_t ultimo, i, falta = nb > a->bloques ? nb - a->bloques : 0, b = fs->libre;

    for (i = 0; i < falta; i++) {
        if (b == FILES_NADA)
            return 0;
        b = fs->sig[b];
    }
    ultimo = a->bloques ? bloque_k(fs, a, a->bloques - 1) : FILES_NADA;
    while (falta--) {
        b = fs->libre;
        fs->libre = fs->sig[b];
        fs->sig[b] = FILES_NADA;
        poner_cero(bloque(fs, b), FILES_BLOQUE);
        if (ultimo == FILES_NADA)
            a->primero = b;
        else
            fs->sig[ultimo] = b;
        ultimo = b;
        a->bloques++;
    }
    return 1;
}

/* Frees every block of a. */
static void vaciar_cadena(struct files_fs *fs, struct files_archivo *a)
{
    uint32_t b = a->primero, s;

    while (b != FILES_NADA) {
        s = fs->sig[b];
        fs->sig[b] = fs->libre;
        fs->libre = b;
        b = s;
    }
    a->primero = FILES_NADA;
    a->bloques = 0;
}

static uint32_t bloques_para(uint64_t tam)
{
    return (uint32_t)((tam + FILES_BLOQUE - 1) / FILES_BLOQUE);
}

/* Grows a to tam bytes, in zero beyond the old end; 0 without blocks (nothing changes). */
static int crecer_a(struct files_fs *fs, struct files_archivo *a, uint64_t tam)
{
    if (tam <= a->tam)
        return 1;
    if (!crecer(fs, a, bloques_para(tam)))
        return 0;
    fs->usado += tam - a->tam;
    a->tam = tam;
    return 1;
}

/* Truncates a to 0 bytes (a replace: delete and create again, cp1.inf toc:766). */
static void truncar(struct files_fs *fs, struct files_archivo *a)
{
    vaciar_cadena(fs, a);
    fs->usado -= a->tam;
    a->tam = 0;
}

/* Position in the file: block of the chain and offset in it. The blocks exist. */
static uint32_t ubicar(const struct files_fs *fs, const struct files_archivo *a, uint64_t pos, uint32_t *en)
{
    *en = (uint32_t)(pos % FILES_BLOQUE);
    return bloque_k(fs, a, (uint32_t)(pos / FILES_BLOQUE));
}

/* Copies n bytes of src into the file at pos. */
static void guardar(struct files_fs *fs, const struct files_archivo *a, uint64_t pos, const uint8_t *src, uint32_t n)
{
    uint32_t en, b = ubicar(fs, a, pos, &en), m;

    while (n > 0 && b != FILES_NADA) {
        m = FILES_BLOQUE - en < n ? FILES_BLOQUE - en : n;
        copiar(bloque(fs, b) + en, src, m);
        src += m;
        n -= m;
        en = 0;
        b = fs->sig[b];
    }
}

/* Copies n bytes of the file at pos into dst. */
static void cargar(struct files_fs *fs, const struct files_archivo *a, uint64_t pos, uint8_t *dst, uint32_t n)
{
    uint32_t en, b = ubicar(fs, a, pos, &en), m;

    while (n > 0 && b != FILES_NADA) {
        m = FILES_BLOQUE - en < n ? FILES_BLOQUE - en : n;
        copiar(dst, bloque(fs, b) + en, m);
        dst += m;
        n -= m;
        en = 0;
        b = fs->sig[b];
    }
}

/* --- Init ------------------------------------------------------------------------ */

void files_init(struct files_fs *fs, uint64_t limite, uint8_t *datos, uint32_t *sig, uint32_t *vigente,
                uint64_t *reserva, uint32_t max_pids, uint32_t max_ranuras)
{
    uint32_t i;

    for (i = 0; i < FILES_MAX_ARCHIVOS; i++) {
        fs->arch[i].usado = 0;
        fs->arch[i].primero = FILES_NADA;
        fs->arch[i].bloques = 0;
        fs->arch[i].tam = 0;
    }
    for (i = 0; i < FILES_MAX_ABIERTOS; i++)
        fs->ab[i].usado = 0;
    objref_init(&fs->refs, fs->ent, FILES_MAX_ABIERTOS, vigente, max_pids);
    fs->datos = datos;
    fs->sig = sig;
    fs->nbloques = FILES_BLOQUES(limite);
    for (i = 0; i < fs->nbloques; i++)
        sig[i] = i + 1 < fs->nbloques ? i + 1 : FILES_NADA;
    fs->libre = fs->nbloques ? 0 : FILES_NADA;
    fs->limite = limite;
    fs->usado = fs->reservado = 0;
    fs->reserva = reserva;
    fs->max_pids = max_pids;
    fs->max_ranuras = max_ranuras;
    for (i = 0; i < max_pids * max_ranuras; i++)
        reserva[i] = 0;
}

uint64_t files_libre(const struct files_fs *fs)
{
    return fs->limite - fs->usado - fs->reservado;
}

/* --- Reservations (D-255, 3) ------------------------------------------------------- */

static uint64_t *reserva_de(struct files_fs *fs, uint32_t pid, uint32_t ranura)
{
    if (pid >= fs->max_pids || ranura >= fs->max_ranuras)
        return 0;
    return &fs->reserva[pid * fs->max_ranuras + ranura];
}

static void liberar(struct files_fs *fs, uint64_t *r)
{
    if (r) {
        fs->reservado -= *r;
        *r = 0;
    }
}

void files_drenar(struct files_fs *fs, uint32_t pid, uint32_t ranura)
{
    liberar(fs, reserva_de(fs, pid, ranura));
}

/* --- Open (D-254, D-256) ------------------------------------------------------------ */

static int nombre_igual(const struct files_archivo *a, const char *n, uint32_t largo)
{
    uint32_t i;

    if (a->largo != largo)
        return 0;
    for (i = 0; i < largo; i++) {
        if (a->nombre[i] != n[i])
            return 0;
    }
    return 1;
}

/* Rights of the access mode, plus SEEK and QUERY. */
static uint32_t derechos_de(uint32_t acceso)
{
    uint32_t d = OBJREF_SEEK | OBJREF_QUERY;

    if (acceso != FILES_ACCESO_ESCRITURA)
        d |= OBJREF_READ;
    if (acceso != FILES_ACCESO_LECTURA)
        d |= OBJREF_WRITE;
    return d;
}

/* The sharing mode s denies the access acc (D-254, 2). */
static int niega(uint32_t s, uint32_t acc)
{
    int lee = acc != FILES_ACCESO_ESCRITURA, escribe = acc != FILES_ACCESO_LECTURA;

    switch (s) {
    case FILES_NIEGA_TODO:
        return 1;
    case FILES_NIEGA_ESCRITURA:
        return escribe;
    case FILES_NIEGA_LECTURA:
        return lee;
    default:
        return 0;
    }
}

/* A new open (acceso, compartir) is compatible with every open object of the file, in both directions. */
static int compatible(const struct files_fs *fs, uint32_t archivo, uint32_t acceso, uint32_t compartir)
{
    uint32_t i;

    for (i = 0; i < FILES_MAX_ABIERTOS; i++) {
        const struct files_abierto *o = &fs->ab[i];

        if (o->usado && o->archivo == archivo && (niega(o->compartir, acceso) || niega(compartir, o->acceso)))
            return 0;
    }
    return 1;
}

static int flags_validos(uint32_t f)
{
    uint32_t nuevo = f & 0xF0u, existe = f & 0x0Fu;

    return (f & ~0xFFu) == 0 && (nuevo == FILES_SI_NUEVO_FALLA || nuevo == FILES_SI_NUEVO_CREA) &&
           existe <= FILES_SI_EXISTE_REEMPLAZA;
}

static int modo_valido(uint32_t m)
{
    uint32_t acc = m & 0x7u, s = m & 0x70u;

    return (m & ~FILES_MODO_ACEPTADOS) == 0 && acc <= FILES_ACCESO_LECTURA_ESCRITURA && s >= FILES_NIEGA_TODO &&
           s <= FILES_NIEGA_NADA;
}

enum os_status files_abrir(struct files_fs *fs, os_procid_t proc, os_handle_t h, const char *nombre, uint32_t largo,
                           uint32_t flags, uint32_t modo, uint64_t cbfile, os_objid_t *obj, uint32_t *derechos,
                           uint32_t *accion)
{
    uint32_t acc = modo & 0x7u, s = modo & 0x70u, i, a = FILES_NADA, o = FILES_NADA, act;
    struct files_archivo *f;
    enum os_status st;

    if (!flags_validos(flags) || !modo_valido(modo) || largo == 0 || largo > FILES_NOMBRE_MAX)
        return OS_INVALID_ARGUMENT;
    /* Observed in ArcaOS: DASD with a file name gives 3, after the modes. */
    if (modo & FILES_MODO_DASD)
        return OS_NOT_SUPPORTED;
    /* Observed in ArcaOS (first run of ARCHIVOS, the path missing): a replace
     * with cbFile and read-only access gives 5 before the name is looked up. */
    if ((flags & 0x0Fu) == FILES_SI_EXISTE_REEMPLAZA && acc == FILES_ACCESO_LECTURA && cbfile != 0)
        return OS_ACCESS_DENIED;
    for (i = 0; i < FILES_MAX_ARCHIVOS; i++) {
        if (fs->arch[i].usado && nombre_igual(&fs->arch[i], nombre, largo)) {
            a = i;
            break;
        }
    }
    if (a == FILES_NADA) {
        if ((flags & 0xF0u) != FILES_SI_NUEVO_CREA)
            return OS_NOT_FOUND;
        if (acc == FILES_ACCESO_LECTURA && cbfile != 0)
            return OS_ACCESS_DENIED;   /* cp1.inf, toc:759 */
        act = FILES_CREADO;
    } else {
        if ((flags & 0x0Fu) == FILES_SI_EXISTE_FALLA)
            return OS_ALREADY_EXISTS;
        if (!compatible(fs, a, acc, s))
            return OS_BUSY;
        act = (flags & 0x0Fu) == FILES_SI_EXISTE_REEMPLAZA ? FILES_REEMPLAZADO : FILES_EXISTIA;
    }
    for (i = 0; i < FILES_MAX_ABIERTOS && o == FILES_NADA; i++) {
        if (!fs->ab[i].usado)
            o = i;
    }
    if (o == FILES_NADA)
        return OS_QUOTA_EXCEEDED;
    /* Size of a new or replaced file: cbFile, against the limit. */
    if (act != FILES_EXISTIA) {
        uint64_t antes = a == FILES_NADA ? 0 : fs->arch[a].tam;

        if (cbfile > antes && cbfile - antes > files_libre(fs))
            return OS_NO_MEMORY;
    }
    if (a == FILES_NADA) {
        for (i = 0; i < FILES_MAX_ARCHIVOS && a == FILES_NADA; i++) {
            if (!fs->arch[i].usado)
                a = i;
        }
        if (a == FILES_NADA)
            return OS_NO_MEMORY;
    }
    st = objref_alta(&fs->refs, proc, h, os_objid(o), derechos_de(acc));
    if (st != OS_OK)
        return st == OS_INVALID_ARGUMENT ? OS_INVALID_ARGUMENT : OS_QUOTA_EXCEEDED;
    f = &fs->arch[a];
    if (act == FILES_CREADO) {
        f->usado = 1;
        f->largo = largo;
        for (i = 0; i < largo; i++)
            f->nombre[i] = nombre[i];
        f->tam = 0;
        f->primero = FILES_NADA;
        f->bloques = 0;
    }
    if (act == FILES_REEMPLAZADO)
        truncar(fs, f);
    if (act != FILES_EXISTIA && !crecer_a(fs, f, cbfile)) {
        /* Not reached: the limit admitted cbFile and the pool covers the limit. */
        objref_baja(&fs->refs, proc, h);
        if (act == FILES_CREADO)
            f->usado = 0;
        return OS_NO_MEMORY;
    }
    fs->ab[o].usado = 1;
    fs->ab[o].archivo = a;
    fs->ab[o].acceso = acc;
    fs->ab[o].compartir = s;
    fs->ab[o].pos = 0;
    *obj = os_objid(o);
    *derechos = derechos_de(acc);
    *accion = act;
    return OS_OK;
}

/* --- Close ------------------------------------------------------------------------ */

void files_cerrar(struct files_fs *fs, os_procid_t proc, os_handle_t h)
{
    os_objid_t obj;

    if (objref_validar(&fs->refs, os_procid_index(proc), h, 0, &obj) == OS_OK &&
        os_objid_v(obj) < FILES_MAX_ABIERTOS)
        fs->ab[os_objid_v(obj)].usado = 0;
    objref_baja(&fs->refs, proc, h);
}

void files_cerrar_proceso(struct files_fs *fs, os_procid_t proc)
{
    uint32_t pid = os_procid_index(proc), i;

    for (i = 0; i < FILES_MAX_ABIERTOS; i++) {
        const struct objref_ent *e = &fs->ent[i];

        if (e->usada && os_procid_v(e->proc) == os_procid_v(proc) && os_objid_v(e->obj) < FILES_MAX_ABIERTOS)
            fs->ab[os_objid_v(e->obj)].usado = 0;
    }
    objref_baja_total(&fs->refs, proc);
    for (i = 0; i < fs->max_ranuras; i++)
        liberar(fs, reserva_de(fs, pid, i));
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

enum os_status files_escribir(struct files_fs *fs, uint32_t pid, uint32_t ranura, os_handle_t h, const uint8_t *buf,
                              uint32_t n, uint64_t total, uint64_t desde, uint64_t *escritos)
{
    struct files_abierto *o;
    struct files_archivo *a;
    uint64_t *r = reserva_de(fs, pid, ranura), crece, de_reserva, fin;
    uint32_t k = 0;
    enum os_status st = abierto(fs, pid, h, OBJREF_WRITE, &k);

    *escritos = 0;
    if (st != OS_OK)
        return st;
    o = &fs->ab[k];
    a = &fs->arch[o->archivo];
    if (r == 0)
        return OS_INVALID_ARGUMENT;
    if (desde == 0)
        liberar(fs, r);   /* a new call of the slot: an abandoned reservation goes back (D-255, 3) */
    if (total == 0)
        return OS_OK;     /* cbWrite = 0: no effect on the file or the position (cp1.inf, toc:2002) */
    if (desde == 0) {
        crece = o->pos + total > a->tam ? o->pos + total - a->tam : 0;
        if (crece > files_libre(fs))
            return OS_OK;   /* D-255 (1): 0 bytes, nothing changes */
        *r = crece;
        fs->reservado += crece;
    }
    fin = o->pos + n;
    crece = fin > a->tam ? fin - a->tam : 0;
    de_reserva = crece < *r ? crece : *r;
    if (crece - de_reserva > files_libre(fs)) {
        /* D-255 (5): the position moved past the reservation and no space is free. */
        liberar(fs, r);
        return OS_IO_ERROR;
    }
    *r -= de_reserva;
    fs->reservado -= de_reserva;
    if (!crecer_a(fs, a, fin)) {
        liberar(fs, r);
        return OS_IO_ERROR;   /* not reached: the pool covers the limit */
    }
    guardar(fs, a, o->pos, buf, n);
    o->pos = fin;
    if (desde + n >= total)
        liberar(fs, r);   /* the last chunk */
    *escritos = n;
    return OS_OK;
}

enum os_status files_leer(struct files_fs *fs, uint32_t pid, os_handle_t h, uint8_t *buf, uint32_t cap, uint64_t *n)
{
    struct files_abierto *o;
    const struct files_archivo *a;
    uint64_t quedan;
    uint32_t k = 0;
    enum os_status st = abierto(fs, pid, h, OBJREF_READ, &k);

    *n = 0;
    if (st != OS_OK)
        return st;
    o = &fs->ab[k];
    a = &fs->arch[o->archivo];
    quedan = o->pos < a->tam ? a->tam - o->pos : 0;
    *n = quedan < cap ? quedan : cap;
    cargar(fs, a, o->pos, buf, (uint32_t)*n);
    o->pos += *n;
    return OS_OK;
}

enum os_status files_mover(struct files_fs *fs, uint32_t pid, os_handle_t h, int64_t off, uint32_t whence,
                           int64_t *pos)
{
    struct files_abierto *o;
    int64_t base;
    uint32_t k = 0;
    enum os_status st = abierto(fs, pid, h, OBJREF_SEEK, &k);

    if (st != OS_OK)
        return st;
    o = &fs->ab[k];
    switch (whence) {
    case 0:
        base = 0;
        break;
    case 1:
        base = (int64_t)o->pos;
        break;
    case 2:
        base = (int64_t)fs->arch[o->archivo].tam;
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

enum os_status files_vaciar(const struct files_fs *fs, uint32_t pid, os_handle_t h)
{
    uint32_t k = 0;

    return abierto(fs, pid, h, OBJREF_WRITE, &k);
}
