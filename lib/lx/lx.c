/*
 * LX module parser (Spec S6a; D-67 to D-74). See lx.h. Every read is checked
 * against the buffer before it happens and no sum of offsets overflows
 * (D-72). Format values are those of the IBM LX specification, with the
 * section cited next to each one (docs/fuentes.md).
 */

#include "lx.h"

/* DOS header (LX §2.1). */
#define MZ_RELOC_OFF 0x18u   /* word: 40h if there is a new header */
#define MZ_RELOC_NEW 0x40u
#define MZ_LFANEW 0x3Cu      /* dword: offset of the LX header */

/* LX header (LX §2.2, figure 3-7). */
#define H_BORD 0x02u
#define H_WORD 0x03u
#define H_LEVEL 0x04u
#define H_CPU 0x08u
#define H_OS 0x0Au
#define H_FLAGS 0x10u
#define H_NPAGES 0x14u
#define H_EIP_OBJ 0x18u
#define H_EIP 0x1Cu
#define H_ESP_OBJ 0x20u
#define H_ESP 0x24u
#define H_PAGESIZE 0x28u
#define H_SHIFT 0x2Cu
#define H_FIXUP_SIZE 0x30u
#define H_OBJ_TBL 0x40u
#define H_NOBJS 0x44u
#define H_PAGE_TBL 0x48u
#define H_ITER_PAGES 0x4Cu
#define H_RESNAME 0x58u
#define H_ENTRY 0x5Cu
#define H_FIXPAGE 0x68u
#define H_FIXREC 0x6Cu
#define H_IMPMOD 0x70u
#define H_NIMPMOD 0x74u
#define H_IMPPROC 0x78u
#define H_DATA_PAGES 0x80u
#define H_NONRES 0x88u
#define H_NONRES_LEN 0x8Cu
#define H_SIZE 0xB0u         /* up to STACKSIZE (A8h + 8) */

#define CPU_386 0x02u
#define CPU_486 0x03u
#define OS_OS2 0x01u
#define MF_NOT_LOADABLE 0x00002000u
#define MF_TYPE_MASK 0x00038000u

/* Objects (LX §2.4, figure 3-8) and pages (LX §2.5, figure 3-9). */
#define OBJ_SIZE 24u
#define O_VSIZE 0x00u
#define O_BASE 0x04u
#define O_FLAGS 0x08u
#define O_PAGE_IDX 0x0Cu
#define O_NPAGES 0x10u
#define PAGE_ENTRY_SIZE 8u

/* Entry table (LX §2.8). */
#define B_UNUSED 0x00u
#define B_16 0x01u
#define B_GATE 0x02u
#define B_32 0x03u
#define B_FWD 0x04u
#define B_PARAM_INFO 0x80u   /* accepted and ignored */

/* --- Bounded reads --------------------------------------------------------- */

/* True if [off, off + n) lies inside the buffer. */
static int cabe(const struct lx_module *m, size_t off, size_t n)
{
    return n <= m->len && off <= m->len - n;
}

static uint32_t rd8(const struct lx_module *m, size_t off)
{
    return m->img[off];
}

static uint32_t rd16(const struct lx_module *m, size_t off)
{
    return (uint32_t)m->img[off] | (uint32_t)m->img[off + 1] << 8;
}

static uint32_t rd32(const struct lx_module *m, size_t off)
{
    return rd16(m, off) | rd16(m, off + 2) << 16;
}

/* Offset relative to the LX header turned absolute, if it lies in the
 * buffer. */
static int desde_hdr(const struct lx_module *m, uint32_t rel, size_t *abs)
{
    if (rel > m->len - m->hdr)
        return LX_E_TRUNC;
    *abs = m->hdr + rel;
    return LX_OK;
}

/* Size in bytes of an entry table bundle with n entries (LX §2.8.1 to
 * §2.8.5), or 0 if the type does not exist. */
static size_t tam_bundle(uint32_t tipo, uint32_t n)
{
    switch (tipo) {
    case B_UNUSED: return 2;
    case B_16: return 4 + (size_t)3 * n;
    case B_GATE: return 4 + (size_t)5 * n;
    case B_32: return 4 + (size_t)5 * n;
    case B_FWD: return 4 + (size_t)7 * n;
    }
    return 0;
}

/* --- Validation (D-72) ----------------------------------------------------- */

/* Name table (LX §2.7): LEN DB, string, ORDINAL DW; LEN 0 ends it. If fin is
 * 0, the table is bounded by the buffer and must end with LEN 0; otherwise it
 * may end at fin. Leaves in *salida the offset right after the end. */
static int validar_nombres(const struct lx_module *m, size_t p, size_t fin, size_t *salida)
{
    size_t limite = fin != 0 ? fin : m->len;

    for (;;) {
        uint32_t l;

        if (fin != 0 && p == fin)
            break;
        if (p >= limite)
            return fin != 0 ? LX_E_CORRUPT : LX_E_TRUNC;
        l = rd8(m, p);
        if (l == 0) {
            p++;
            break;
        }
        if (limite - p < (size_t)1 + l + 2)
            return fin != 0 ? LX_E_CORRUPT : LX_E_TRUNC;
        p += (size_t)1 + l + 2;
    }
    *salida = p;
    return LX_OK;
}

/* Entry table (LX §2.8): bundles until CNT = 0. */
static int validar_entradas(const struct lx_module *m, size_t p, size_t *salida)
{
    for (;;) {
        uint32_t n, tipo;
        size_t tam;

        if (!cabe(m, p, 1))
            return LX_E_TRUNC;
        n = rd8(m, p);
        if (n == 0)
            break;
        if (!cabe(m, p, 2))
            return LX_E_TRUNC;
        tipo = rd8(m, p + 1) & (uint32_t)~B_PARAM_INFO;
        tam = tam_bundle(tipo, n);
        if (tam == 0)
            return LX_E_CORRUPT;
        if (!cabe(m, p, tam))
            return LX_E_TRUNC;
        if (tipo == B_32 && rd16(m, p + 2) > m->nobjs)
            return LX_E_CORRUPT;  /* object 0 = absolute (LX §2.8.4) */
        p += tam;
    }
    *salida = p + 1;
    return LX_OK;
}

static int validar_objetos(const struct lx_module *m)
{
    uint32_t i;

    for (i = 0; i < m->nobjs; i++) {
        size_t o = m->obj_tbl + (size_t)i * OBJ_SIZE;
        uint32_t primera = rd32(m, o + O_PAGE_IDX), n = rd32(m, o + O_NPAGES);

        /* Pages of the object inside the page table (LX §2.4). */
        if (n != 0 && (primera == 0 || primera > m->npages || n > m->npages - primera + 1))
            return LX_E_CORRUPT;
    }
    return LX_OK;
}

/* Fixup page table (LX §2.11): npages + 1 increasing offsets into the record
 * table. */
static int validar_fixups(const struct lx_module *m)
{
    size_t n = (size_t)m->npages + 1;
    uint32_t i, previo = 0;

    if (!cabe(m, m->fixpage_tbl, n * 4))
        return LX_E_TRUNC;
    for (i = 0; i <= m->npages; i++) {
        uint32_t v = rd32(m, m->fixpage_tbl + (size_t)i * 4);

        if (v < previo)
            return LX_E_CORRUPT;
        previo = v;
    }
    if (!cabe(m, m->fixrec_tbl, previo))
        return LX_E_TRUNC;
    return LX_OK;
}

/* Import tables (LX §2.13 and §2.14). */
static int validar_importaciones(const struct lx_module *m)
{
    size_t p = m->impmod;
    uint32_t i;

    for (i = 0; i < m->nimports; i++) {
        if (p >= m->impmod_end)
            return LX_E_CORRUPT;
        if (m->impmod_end - p < (size_t)1 + rd8(m, p))
            return LX_E_CORRUPT;
        p += (size_t)1 + rd8(m, p);
    }
    return LX_OK;
}

/* Zeroes m field by field: a structure copy could compile into a memset
 * call, and lib/lx does not call the C library. */
static void limpiar(struct lx_module *m)
{
    m->img = 0;
    m->len = m->hdr = 0;
    m->flags = m->npages = m->eip_obj = m->eip = m->esp_obj = m->esp = m->shift = m->nobjs = 0;
    m->obj_tbl = m->page_tbl = m->data_pages = m->iter_pages = 0;
    m->fixpage_tbl = m->fixrec_tbl = 0;
    m->nimports = 0;
    m->impmod = m->impmod_end = m->impproc = m->impproc_end = 0;
    m->resname = m->resname_end = m->nonres = m->nonres_end = 0;
    m->entry_tbl = m->entry_end = 0;
}

int lx_open(struct lx_module *m, const void *img, size_t len)
{
    uint32_t tipo, v, nimp;
    int e;

    limpiar(m);
    m->img = img;
    m->len = len;

    /* Optional DOS header (LX §2.1). */
    if (len >= 2 && m->img[0] == 'M' && m->img[1] == 'Z') {
        if (!cabe(m, 0, MZ_LFANEW + 4))
            return LX_E_TRUNC;
        if (rd16(m, MZ_RELOC_OFF) != MZ_RELOC_NEW)
            return LX_E_MAGIC;
        m->hdr = rd32(m, MZ_LFANEW);
    }
    if (!cabe(m, m->hdr, H_SIZE))
        return LX_E_TRUNC;
    if (m->img[m->hdr] != 'L' || m->img[m->hdr + 1] != 'X')
        return LX_E_MAGIC;

    /* Fixed fields (LX §2.2). */
    if (rd8(m, m->hdr + H_BORD) != 0 || rd8(m, m->hdr + H_WORD) != 0 ||
        rd32(m, m->hdr + H_LEVEL) != 0)
        return LX_E_UNSUPPORTED;
    v = rd16(m, m->hdr + H_CPU);
    if (v != CPU_386 && v != CPU_486)
        return LX_E_UNSUPPORTED;
    if (rd16(m, m->hdr + H_OS) != OS_OS2)
        return LX_E_UNSUPPORTED;
    m->flags = rd32(m, m->hdr + H_FLAGS);
    tipo = m->flags & MF_TYPE_MASK;
    if ((tipo != LX_EXE && tipo != LX_DLL) || (m->flags & MF_NOT_LOADABLE) != 0)
        return LX_E_UNSUPPORTED;
    if (rd32(m, m->hdr + H_PAGESIZE) != LX_PAGE_SIZE)
        return LX_E_UNSUPPORTED;
    m->shift = rd32(m, m->hdr + H_SHIFT);
    if (m->shift >= 32)
        return LX_E_CORRUPT;

    m->npages = rd32(m, m->hdr + H_NPAGES);
    m->eip_obj = rd32(m, m->hdr + H_EIP_OBJ);
    m->eip = rd32(m, m->hdr + H_EIP);
    m->esp_obj = rd32(m, m->hdr + H_ESP_OBJ);
    m->esp = rd32(m, m->hdr + H_ESP);
    m->nobjs = rd32(m, m->hdr + H_NOBJS);
    m->data_pages = rd32(m, m->hdr + H_DATA_PAGES);
    m->iter_pages = rd32(m, m->hdr + H_ITER_PAGES);

    /* Objects and pages. */
    if ((e = desde_hdr(m, rd32(m, m->hdr + H_OBJ_TBL), &m->obj_tbl)) != LX_OK)
        return e;
    if (m->nobjs > m->len / OBJ_SIZE || !cabe(m, m->obj_tbl, (size_t)m->nobjs * OBJ_SIZE))
        return LX_E_TRUNC;
    if ((e = desde_hdr(m, rd32(m, m->hdr + H_PAGE_TBL), &m->page_tbl)) != LX_OK)
        return e;
    if (m->npages > m->len / PAGE_ENTRY_SIZE ||
        !cabe(m, m->page_tbl, (size_t)m->npages * PAGE_ENTRY_SIZE))
        return LX_E_TRUNC;
    if ((e = validar_objetos(m)) != LX_OK)
        return e;

    /* EIP and ESP (only required in an EXE). */
    if (tipo == LX_EXE) {
        if (m->eip_obj == 0 || m->eip_obj > m->nobjs || m->esp_obj == 0 || m->esp_obj > m->nobjs)
            return LX_E_CORRUPT;
    } else if (m->eip_obj > m->nobjs) {
        return LX_E_CORRUPT;
    }

    /* Fixups (LX §2.11). */
    v = rd32(m, m->hdr + H_FIXPAGE);
    if (v != 0) {
        if ((e = desde_hdr(m, v, &m->fixpage_tbl)) != LX_OK ||
            (e = desde_hdr(m, rd32(m, m->hdr + H_FIXREC), &m->fixrec_tbl)) != LX_OK)
            return e;
        if ((e = validar_fixups(m)) != LX_OK)
            return e;
    }

    /* Imported procedures (LX §2.14): up to the end of the fixup section. */
    v = rd32(m, m->hdr + H_IMPPROC);
    if (v != 0) {
        uint32_t fixpage = rd32(m, m->hdr + H_FIXPAGE), tam = rd32(m, m->hdr + H_FIXUP_SIZE);

        if ((e = desde_hdr(m, v, &m->impproc)) != LX_OK)
            return e;
        if (fixpage == 0) {
            m->impproc_end = m->impproc;
        } else {
            if ((uint64_t)fixpage + tam > m->len - m->hdr)
                return LX_E_TRUNC;
            m->impproc_end = m->hdr + fixpage + tam;
            if (m->impproc_end < m->impproc)
                return LX_E_CORRUPT;
        }
    }

    /* Imported modules (LX §2.13): they end where the procedure table
     * starts. */
    nimp = rd32(m, m->hdr + H_NIMPMOD);
    if (nimp != 0) {
        v = rd32(m, m->hdr + H_IMPMOD);
        if (v == 0 || m->impproc == 0)
            return LX_E_CORRUPT;
        if ((e = desde_hdr(m, v, &m->impmod)) != LX_OK)
            return e;
        if (m->impmod > m->impproc)
            return LX_E_CORRUPT;
        m->impmod_end = m->impproc;
        m->nimports = nimp;
        if ((e = validar_importaciones(m)) != LX_OK)
            return e;
    }

    /* Resident names (relative to the header) and non-resident ones
     * (relative to the file, with length) (LX §2.2, §2.7). */
    v = rd32(m, m->hdr + H_RESNAME);
    if (v != 0) {
        if ((e = desde_hdr(m, v, &m->resname)) != LX_OK ||
            (e = validar_nombres(m, m->resname, 0, &m->resname_end)) != LX_OK)
            return e;
    }
    v = rd32(m, m->hdr + H_NONRES);
    if (v != 0) {
        uint32_t l = rd32(m, m->hdr + H_NONRES_LEN);

        if (!cabe(m, v, l))
            return LX_E_TRUNC;
        m->nonres = v;
        if ((e = validar_nombres(m, m->nonres, (size_t)v + l, &m->nonres_end)) != LX_OK)
            return e;
    }

    /* Entries (LX §2.8). */
    v = rd32(m, m->hdr + H_ENTRY);
    if (v != 0) {
        if ((e = desde_hdr(m, v, &m->entry_tbl)) != LX_OK ||
            (e = validar_entradas(m, m->entry_tbl, &m->entry_end)) != LX_OK)
            return e;
    }
    return LX_OK;
}

/* --- Module and objects ---------------------------------------------------- */

uint32_t lx_kind(const struct lx_module *m)
{
    return m->flags & MF_TYPE_MASK;
}

uint32_t lx_object_count(const struct lx_module *m)
{
    return m->nobjs;
}

int lx_object(const struct lx_module *m, uint32_t obj, struct lx_object *o)
{
    size_t p;

    if (obj == 0 || obj > m->nobjs)
        return LX_E_RANGE;
    p = m->obj_tbl + (size_t)(obj - 1) * OBJ_SIZE;
    o->vsize = rd32(m, p + O_VSIZE);
    o->base = rd32(m, p + O_BASE);
    o->flags = rd32(m, p + O_FLAGS);
    o->first_page = rd32(m, p + O_PAGE_IDX);
    o->npages = rd32(m, p + O_NPAGES);
    return LX_OK;
}

int lx_start(const struct lx_module *m, struct lx_ref *eip, struct lx_ref *esp)
{
    eip->obj = m->eip_obj;
    eip->off = m->eip;
    if (lx_kind(m) == LX_EXE) {
        esp->obj = m->esp_obj;
        esp->off = m->esp;
    } else {
        esp->obj = 0;
        esp->off = 0;
    }
    return LX_OK;
}

/* --- Pages (LX §2.4, §2.5, §2.17) ----------------------------------------- */

/* Page types (LX §2.5, FLAGS of the entry). */
#define P_LEGAL 0x00u
#define P_ITER 0x01u
#define P_INVALID 0x02u
#define P_ZERO 0x03u
#define P_UNUSED 0x04u
#define P_COMPRESSED 0x05u

/* Iterated record (LX §2.17, figure 3-26). DATA LENGTH may reach the page
 * size: §2.17 limits it to half a page for the compressor, but lxLite writes
 * longer patterns and the loader of ArcaOS accepts them (D-176). */
#define ITER_VECES 2u
#define ITER_HDR 4u
#define ITER_MAX_DATA LX_PAGE_SIZE

static void rellenar(uint8_t *dst, size_t desde)
{
    size_t i;

    for (i = desde; i < LX_PAGE_SIZE; i++)
        dst[i] = 0;
}

static void copiar(uint8_t *dst, const uint8_t *src, size_t n)
{
    size_t i;

    for (i = 0; i < n; i++)
        dst[i] = src[i];
}

/* Entry of the object page table for page, or the last one of the object if
 * page lies after its entries. *implicita flags the second case; *existe = 0
 * if the object has no entries. */
struct pagina {
    uint32_t off, tam, tipo;
    uint32_t logica;    /* index in the page table */
    int implicita;
    int existe;
};

static int buscar_pagina(const struct lx_module *m, uint32_t obj, uint32_t page, struct pagina *p)
{
    struct lx_object o;
    uint64_t vpaginas;
    size_t e;

    if (lx_object(m, obj, &o) != LX_OK || page == 0)
        return LX_E_RANGE;
    vpaginas = ((uint64_t)o.vsize + LX_PAGE_SIZE - 1) / LX_PAGE_SIZE;
    if (page > vpaginas)
        return LX_E_RANGE;
    p->implicita = page > o.npages;
    p->existe = o.npages != 0;
    if (!p->existe)
        return LX_OK;
    p->logica = o.first_page + (p->implicita ? o.npages : page) - 1;
    e = m->page_tbl + (size_t)(p->logica - 1) * PAGE_ENTRY_SIZE;
    p->off = rd32(m, e);
    p->tam = rd16(m, e + 4);
    p->tipo = rd16(m, e + 6);
    return LX_OK;
}

/* Start of the data of a page: base + (offset << shift) (LX §2.5), with tam
 * bytes inside the buffer. base is relative to the file. */
static int datos_pagina(const struct lx_module *m, size_t base, uint32_t off, uint32_t tam, size_t *inicio)
{
    uint64_t d = (uint64_t)off << m->shift;

    if (base > m->len || d > m->len - base || !cabe(m, base + (size_t)d, tam))
        return LX_E_TRUNC;
    *inicio = base + (size_t)d;
    return LX_OK;
}

/* Expands the iterated records of [p, p + tam) into dst (LX §2.17). A
 * #ITERATIONS of 0 ends the records even without DATA LENGTH, and the rest
 * of the page stays zero (D-176). Every record must fit whole in the data of
 * the page and its expansion in what is left of the 4096 bytes. */
static int expandir(const struct lx_module *m, size_t p, uint32_t tam, uint8_t *dst)
{
    size_t fin = p + tam, pos = 0;

    while (p < fin) {
        uint32_t veces, largo, i;

        if (fin - p < ITER_VECES)
            return LX_E_CORRUPT;
        veces = rd16(m, p);
        if (veces == 0)
            break;
        if (fin - p < ITER_HDR)
            return LX_E_CORRUPT;
        largo = rd16(m, p + 2);
        p += ITER_HDR;
        if (largo > ITER_MAX_DATA || fin - p < largo)
            return LX_E_CORRUPT;
        if ((uint64_t)veces * largo > LX_PAGE_SIZE - pos)
            return LX_E_CORRUPT;
        for (i = 0; i < veces; i++) {
            copiar(dst + pos, m->img + p, largo);
            pos += largo;
        }
        p += largo;
    }
    rellenar(dst, pos);
    return LX_OK;
}

/*
 * Expands a compressed page, EXEPACK:2 (D-48, D-177): a sequence of tokens
 * whose two low bits of the first byte give the type; wider headers are
 * little-endian. Literal bytes of a token come right after its header and
 * go before its copy; a copy reads byte by byte from `offset` bytes back in
 * the expanded page (it may overlap what it writes).
 *   00  bits 2-7 = n: n literal bytes (n > 0); n = 0: the second byte is a
 *       count c and, if c > 0, the third byte is repeated c times; c = 0
 *       ends the page (00 00, or the three-byte end code of the article)
 *   01  16 bits: literals in bits 2-3, length bits 4-6 + 3, offset bits 7-15
 *   10  16 bits: length bits 2-3 + 3, offset bits 4-15
 *   11  24 bits: literals in bits 2-5, length bits 6-11 (as is, D-177),
 *       offset bits 12-23
 * The data also end when they run out at a token boundary; the rest of the
 * page stays zero. Limits of D-176: no token reads outside the data of the
 * page, no copy reads before the start of the expanded page (an offset of 0
 * is also corrupt) and nothing writes past the 4096 bytes.
 */
static int descomprimir(const struct lx_module *m, size_t p, uint32_t tam, uint8_t *dst)
{
    const uint8_t *s = m->img;
    size_t fin = p + tam, pos = 0;

    while (p < fin) {
        uint32_t b0 = s[p], cab, w, n, largo, desp, i;

        switch (b0 & 3u) {
        case 0:
            if ((b0 >> 2) != 0) {
                n = b0 >> 2;
                largo = desp = 0;
                cab = 1;
                break;
            }
            if (fin - p < 2)
                return LX_E_CORRUPT;
            if (s[p + 1] == 0)
                goto listo;
            if (fin - p < 3 || s[p + 1] > LX_PAGE_SIZE - pos)
                return LX_E_CORRUPT;
            for (i = 0; i < s[p + 1]; i++)
                dst[pos++] = s[p + 2];
            p += 3;
            continue;
        case 1:
            if (fin - p < 2)
                return LX_E_CORRUPT;
            w = s[p] | (uint32_t)s[p + 1] << 8;
            n = (w >> 2) & 3u;
            largo = ((w >> 4) & 7u) + 3;
            desp = w >> 7;
            cab = 2;
            break;
        case 2:
            if (fin - p < 2)
                return LX_E_CORRUPT;
            w = s[p] | (uint32_t)s[p + 1] << 8;
            n = 0;
            largo = ((w >> 2) & 3u) + 3;
            desp = w >> 4;
            cab = 2;
            break;
        default:
            if (fin - p < 3)
                return LX_E_CORRUPT;
            w = s[p] | (uint32_t)s[p + 1] << 8 | (uint32_t)s[p + 2] << 16;
            n = (w >> 2) & 15u;
            largo = (w >> 6) & 63u;
            desp = w >> 12;
            cab = 3;
            break;
        }
        p += cab;
        if (fin - p < n || n > LX_PAGE_SIZE - pos)
            return LX_E_CORRUPT;
        copiar(dst + pos, s + p, n);
        pos += n;
        p += n;
        if (largo == 0)
            continue;
        if (desp == 0 || desp > pos || largo > LX_PAGE_SIZE - pos)
            return LX_E_CORRUPT;
        for (i = 0; i < largo; i++, pos++)
            dst[pos] = dst[pos - desp];
    }
listo:
    rellenar(dst, pos);
    return LX_OK;
}

int lx_page(const struct lx_module *m, uint32_t obj, uint32_t page, uint8_t dst[LX_PAGE_SIZE])
{
    struct pagina p;
    size_t inicio;
    int e;

    if ((e = buscar_pagina(m, obj, page, &p)) != LX_OK)
        return e;
    if (!p.existe) {
        rellenar(dst, 0);
        return LX_OK;
    }
    if (p.implicita) {
        /* After the entries of the object: zero-filled, or invalid if the
         * last entry is (LX §2.4). */
        if (p.tipo == P_INVALID)
            return LX_E_CORRUPT;
        rellenar(dst, 0);
        return LX_OK;
    }
    switch (p.tipo) {
    case P_LEGAL:
        if (p.tam > LX_PAGE_SIZE)
            return LX_E_CORRUPT;
        if ((e = datos_pagina(m, m->data_pages, p.off, p.tam, &inicio)) != LX_OK)
            return e;
        copiar(dst, m->img + inicio, p.tam);
        rellenar(dst, p.tam);
        return LX_OK;
    case P_ITER:
        if (m->iter_pages == 0)
            return LX_E_CORRUPT;
        if ((e = datos_pagina(m, m->iter_pages, p.off, p.tam, &inicio)) != LX_OK)
            return e;
        return expandir(m, inicio, p.tam, dst);
    case P_INVALID:
        return LX_E_CORRUPT;
    case P_ZERO:
        rellenar(dst, 0);
        return LX_OK;
    case P_COMPRESSED:  /* EXEPACK:2 (D-177), data in the data pages section */
        if ((e = datos_pagina(m, m->data_pages, p.off, p.tam, &inicio)) != LX_OK)
            return e;
        return descomprimir(m, inicio, p.tam, dst);
    case P_UNUSED:
        return LX_E_UNSUPPORTED;
    }
    return LX_E_CORRUPT;
}

/* --- Entries (LX §2.8) ----------------------------------------------------- */

/* Looks up the ordinal entry walking the already validated bundles. */
static int buscar_entrada(const struct lx_module *m, uint32_t ordinal, struct lx_entry *e)
{
    size_t p = m->entry_tbl;
    uint32_t primero = 1;

    if (ordinal == 0 || m->entry_tbl == 0)
        return LX_E_RANGE;
    while (p < m->entry_end) {
        uint32_t n = rd8(m, p), tipo, i;
        size_t q;

        if (n == 0)
            break;
        tipo = rd8(m, p + 1) & (uint32_t)~B_PARAM_INFO;
        if (ordinal >= primero + n) {
            primero += n;
            p += tam_bundle(tipo, n);
            continue;
        }
        i = ordinal - primero;
        switch (tipo) {
        case B_UNUSED:
            return LX_E_RANGE;
        case B_32:
            q = p + 4 + (size_t)5 * i;
            e->type = LX_ENTRY_32;
            e->obj = rd16(m, p + 2);
            e->flags = rd8(m, q);
            e->off = rd32(m, q + 1);
            e->mod = e->value = 0;
            return LX_OK;
        case B_FWD:
            q = p + 4 + (size_t)7 * i;
            e->type = LX_ENTRY_FWD;
            e->flags = rd8(m, q);
            e->mod = rd16(m, q + 1);
            e->value = rd32(m, q + 3);
            e->obj = e->off = 0;
            return LX_OK;
        }
        return LX_E_UNSUPPORTED;  /* 16 bits and call gate (S6a-1) */
    }
    return LX_E_RANGE;
}

/* --- Fixups (LX §2.11, §2.12) ---------------------------------------------- */

/* SRC (LX §2.12). */
#define S_TYPE_MASK 0x0Fu
#define S_PTR1616 0x03u   /* 16:16 Pointer fixup (Spec H6b, R2) */
#define S_PTR1632 0x06u   /* 16:32 Pointer fixup (Spec H6b, R2) */
#define S_OFF32 0x07u
#define S_REL32 0x08u
#define S_ALIAS 0x10u
#define S_LIST 0x20u
/* Target FLAGS (LX §2.12). */
#define T_TYPE_MASK 0x03u
#define T_INTERNAL 0x00u
#define T_ORDINAL 0x01u
#define T_NAME 0x02u
#define T_ENTRY 0x03u
#define T_ADDITIVE 0x04u
#define T_CHAINED 0x08u
#define T_OFF32 0x10u
#define T_ADD32 0x20u
#define T_OBJ16 0x40u
#define T_ORD8 0x80u
#define NAME_LEN_MASK 0x7Fu  /* bit 7 of LEN: Overload bit (LX §2.14) */

/* Read cursor inside the records of a page. */
struct cursor {
    const struct lx_module *m;
    size_t p, fin;
};

static int leer(struct cursor *c, unsigned bytes, uint32_t *v)
{
    if (c->fin - c->p < bytes)
        return LX_E_CORRUPT;
    *v = bytes == 1 ? rd8(c->m, c->p) : bytes == 2 ? rd16(c->m, c->p) : rd32(c->m, c->p);
    c->p += bytes;
    return LX_OK;
}

/* Writes the n bytes of v (little-endian, v holding the low eight) at site
 * off (signed, relative to the page): only the bytes that fall inside dst
 * (LX §2.12, fixups crossing pages). dst null only checks the site. */
static int escribir(uint8_t *dst, int32_t off, uint64_t v, int n)
{
    int i;

    if (off <= -n || off >= (int32_t)LX_PAGE_SIZE)
        return LX_E_CORRUPT;
    for (i = 0; dst != 0 && i < n; i++) {
        int32_t d = off + i;

        if (d >= 0 && d < (int32_t)LX_PAGE_SIZE)
            dst[d] = (uint8_t)(v >> (8 * i));
    }
    return LX_OK;
}

/* Name of the imported procedure table at off (LX §2.14). */
static int nombre_importado(const struct lx_module *m, uint32_t off, const char **nombre, size_t *largo)
{
    size_t p, l;

    if (m->impproc == 0 || off >= m->impproc_end - m->impproc)
        return LX_E_CORRUPT;
    p = m->impproc + off;
    l = rd8(m, p) & NAME_LEN_MASK;
    if (m->impproc_end - p - 1 < l)
        return LX_E_CORRUPT;
    *nombre = (const char *)m->img + p + 1;
    *largo = l;
    return LX_OK;
}

/* Target value of a record (without the additive). *tobj gets the target
 * object of an internal target (0 otherwise) and *imp the imported module of
 * an import (0 otherwise). */
static int destino(struct cursor *c, uint32_t flags, const struct lx_reloc *r, uint32_t *valor, int *resolve_err,
                   uint32_t *tobj, uint32_t *toff, uint32_t *imp)
{
    const struct lx_module *m = c->m;
    unsigned ancho_obj = flags & T_OBJ16 ? 2 : 1, ancho_off = flags & T_OFF32 ? 4 : 2;
    uint32_t obj, off, mod, ord;
    const char *nombre;
    size_t largo;
    struct lx_entry ent;
    int e, err;

    *tobj = *toff = *imp = 0;
    switch (flags & T_TYPE_MASK) {
    case T_INTERNAL:
        if ((e = leer(c, ancho_obj, &obj)) != LX_OK || (e = leer(c, ancho_off, &off)) != LX_OK)
            return e;
        if (obj == 0 || obj > m->nobjs)
            return LX_E_CORRUPT;
        *tobj = obj;
        *toff = off;
        *valor = r->bases[obj - 1] + off;
        return LX_OK;
    case T_ORDINAL:
        if ((e = leer(c, ancho_obj, &mod)) != LX_OK ||
            (e = leer(c, flags & T_ORD8 ? 1 : ancho_off, &ord)) != LX_OK)
            return e;
        if (mod == 0 || mod > m->nimports)
            return LX_E_CORRUPT;
        *imp = mod;
        err = r->resolve(r->arg, mod, 0, 0, ord, valor);
        break;
    case T_NAME:
        if ((e = leer(c, ancho_obj, &mod)) != LX_OK || (e = leer(c, ancho_off, &off)) != LX_OK)
            return e;
        if (mod == 0 || mod > m->nimports)
            return LX_E_CORRUPT;
        *imp = mod;
        if ((e = nombre_importado(m, off, &nombre, &largo)) != LX_OK)
            return e;
        err = r->resolve(r->arg, mod, nombre, largo, 0, valor);
        break;
    default: /* T_ENTRY */
        if ((e = leer(c, ancho_obj, &ord)) != LX_OK)
            return e;
        e = buscar_entrada(m, ord, &ent);
        if (e == LX_E_RANGE)
            return LX_E_CORRUPT;
        if (e != LX_OK)
            return e;
        if (ent.type != LX_ENTRY_32)
            return LX_E_UNSUPPORTED;  /* forwarder: S6b */
        /* Object 0: absolute value (LX §2.8.4). */
        *valor = ent.obj == 0 ? ent.off : r->bases[ent.obj - 1] + ent.off;
        return LX_OK;
    }
    if (err != 0) {
        *resolve_err = err;
        return LX_E_RESOLVE;
    }
    return LX_OK;
}

/* Flags of object obj, or 0 if it does not exist. */
static uint32_t banderas(const struct lx_module *m, uint32_t obj)
{
    struct lx_object o;

    return lx_object(m, obj, &o) == LX_OK ? o.flags : 0;
}

/*
 * Kind of a record (D-69 and D-273): 0 for 07h and 08h, S_PTR1616 for 13h
 * and S_PTR1632 for 06h, after checking the source object and the target
 * type; LX_E_UNSUPPORTED for anything else.
 */
static int clase_fixup(const struct lx_module *m, uint32_t obj, uint32_t src, uint32_t flags, uint32_t *clase)
{
    uint32_t tipo = src & S_TYPE_MASK, objetivo = flags & T_TYPE_MASK;

    if ((flags & T_CHAINED) != 0)
        return LX_E_UNSUPPORTED;
    if ((src & S_ALIAS) == 0 && (tipo == S_OFF32 || tipo == S_REL32)) {
        *clase = 0;
        return LX_OK;
    }
    if ((src & S_ALIAS) != 0 && tipo == S_PTR1616 && (objetivo == T_INTERNAL || objetivo == T_ORDINAL)) {
        *clase = S_PTR1616;
        return LX_OK;
    }
    if ((src & S_ALIAS) == 0 && tipo == S_PTR1632 && objetivo == T_INTERNAL &&
        (banderas(m, obj) & LX_OBJ_ALIAS16) != 0) {
        *clase = S_PTR1632;
        return LX_OK;
    }
    return LX_E_UNSUPPORTED;  /* the rest of 16 bits and 16:16/16:32 (D-02, D-273) */
}

/*
 * The records of page page of object obj: validated and resolved and, with
 * dst not null, written on it. The same walk serves lx_fixups and
 * lx_check_fixups, so that what is checked is what is applied.
 */
static int recorrer(const struct lx_module *m, uint32_t obj, uint32_t page, const struct lx_reloc *r,
                    uint8_t *dst, int *resolve_err)
{
    struct pagina pg;
    struct cursor c;
    uint32_t base_pagina;
    size_t ent;
    int e;

    *resolve_err = 0;
    if ((e = buscar_pagina(m, obj, page, &pg)) != LX_OK)
        return e;
    if (!pg.existe || pg.implicita || m->fixpage_tbl == 0)
        return LX_OK;
    ent = m->fixpage_tbl + (size_t)(pg.logica - 1) * 4;
    c.m = m;
    c.p = m->fixrec_tbl + rd32(m, ent);
    c.fin = m->fixrec_tbl + rd32(m, ent + 4);
    /* Real address of the start of the page, for the relative ones. */
    base_pagina = r->bases[obj - 1] + (page - 1) * LX_PAGE_SIZE;

    while (c.p < c.fin) {
        uint32_t src, flags, n, off = 0, valor = 0, aditivo = 0, i, clase, tobj, toff, imp, selofs = 0;
        size_t lista = 0;

        if ((e = leer(&c, 1, &src)) != LX_OK || (e = leer(&c, 1, &flags)) != LX_OK)
            return e;
        if ((src & (uint32_t)~(S_TYPE_MASK | S_ALIAS | S_LIST)) != 0)
            return LX_E_CORRUPT;
        if ((e = clase_fixup(m, obj, src, flags, &clase)) != LX_OK)
            return e;
        if (src & S_LIST) {
            if ((e = leer(&c, 1, &n)) != LX_OK)
                return e;
        } else {
            n = 1;
            if ((e = leer(&c, 2, &off)) != LX_OK)
                return e;
        }
        if ((e = destino(&c, flags, r, &valor, resolve_err, &tobj, &toff, &imp)) != LX_OK)
            return e;
        if ((flags & T_ADDITIVE) && (e = leer(&c, flags & T_ADD32 ? 4 : 2, &aditivo)) != LX_OK)
            return e;
        if (src & S_LIST) {
            lista = c.p;
            if (c.fin - c.p < (size_t)2 * n)
                return LX_E_CORRUPT;
            c.p += (size_t)2 * n;
        }
        valor += aditivo;
        if (clase == S_PTR1616) {
            /* An internal target must be a 16:16 alias object, below 64 KB
             * (LX §3.12, «Fixup to Alias Flag»; D-273). */
            if (tobj != 0 && ((banderas(m, tobj) & LX_OBJ_ALIAS16) == 0 || toff + aditivo >= 0x10000u))
                return LX_E_UNSUPPORTED;
            if (r->alias16 == 0)
                return LX_E_UNSUPPORTED;
            if ((*resolve_err = r->alias16(r->arg, imp, valor, &selofs)) != 0)
                return LX_E_RESOLVE;
        } else if (clase == S_PTR1632) {
            uint32_t b = banderas(m, tobj);

            if ((b & LX_OBJ_EXEC) == 0 || (b & LX_OBJ_BIG) == 0 || (b & LX_OBJ_ALIAS16) != 0 || r->sel32 == 0)
                return LX_E_UNSUPPORTED;
        }
        for (i = 0; i < n; i++) {
            int32_t sitio;

            if (src & S_LIST)
                off = rd16(m, lista + (size_t)2 * i);
            /* Signed 16 bits (LX §2.12). */
            sitio = off >= 0x8000u ? (int32_t)off - 0x10000 : (int32_t)off;
            if (clase == S_PTR1616)
                e = escribir(dst, sitio, selofs, 4);
            else if (clase == S_PTR1632)
                e = escribir(dst, sitio, (uint64_t)r->sel32 << 32 | valor, 6);
            else if ((src & S_TYPE_MASK) == S_REL32)
                e = escribir(dst, sitio, valor - (base_pagina + (uint32_t)sitio + 4), 4);
            else
                e = escribir(dst, sitio, valor, 4);
            if (e != LX_OK)
                return e;
        }
    }
    return LX_OK;
}

int lx_fixups(const struct lx_module *m, uint32_t obj, uint32_t page, const struct lx_reloc *r,
              uint8_t dst[LX_PAGE_SIZE], int *resolve_err)
{
    return recorrer(m, obj, page, r, dst, resolve_err);
}

int lx_check_fixups(const struct lx_module *m, const struct lx_reloc *r, int *resolve_err, uint32_t *obj,
                    uint32_t *page)
{
    struct lx_object o;
    uint32_t i, k, n;
    int e;

    *resolve_err = 0;
    *obj = *page = 0;
    for (i = 1; i <= m->nobjs; i++) {
        if ((e = lx_object(m, i, &o)) != LX_OK)
            return e;
        n = (uint32_t)(((uint64_t)o.vsize + LX_PAGE_SIZE - 1) / LX_PAGE_SIZE);
        for (k = 1; k <= n; k++) {
            if ((e = recorrer(m, i, k, r, 0, resolve_err)) != LX_OK) {
                *obj = i;
                *page = k;
                return e;
            }
        }
    }
    return LX_OK;
}

/* --- Entries, names and imports (LX §2.7, §2.8, §2.13, §2.14) ------------- */

int lx_entry(const struct lx_module *m, uint32_t ordinal, struct lx_entry *e)
{
    return buscar_entrada(m, ordinal, e);
}

/* Looks up name in an already validated name table (LX §2.7); with saltar,
 * the first entry (the module name) is skipped. */
static int buscar_nombre(const struct lx_module *m, size_t p, size_t fin, int saltar, const char *name, size_t len,
                         uint32_t *ordinal)
{
    while (p < fin) {
        size_t l = rd8(m, p), i;

        if (l == 0)
            break;
        if (!saltar && l == len) {
            for (i = 0; i < l && m->img[p + 1 + i] == (uint8_t)name[i]; i++)
                ;
            if (i == l) {  /* byte by byte: case sensitive (LX §2.7) */
                *ordinal = rd16(m, p + 1 + l);
                return LX_OK;
            }
        }
        saltar = 0;
        p += 1 + l + 2;
    }
    return LX_E_RANGE;
}

int lx_export_by_name(const struct lx_module *m, const char *name, size_t len, uint32_t *ordinal)
{
    if (m->resname != 0 && buscar_nombre(m, m->resname, m->resname_end, 1, name, len, ordinal) == LX_OK)
        return LX_OK;
    if (m->nonres != 0 && buscar_nombre(m, m->nonres, m->nonres_end, 0, name, len, ordinal) == LX_OK)
        return LX_OK;
    return LX_E_RANGE;
}

int lx_module_name(const struct lx_module *m, const char **name, size_t *len)
{
    if (m->resname == 0 || rd8(m, m->resname) == 0)
        return LX_E_RANGE;
    *len = rd8(m, m->resname);
    *name = (const char *)m->img + m->resname + 1;
    return LX_OK;
}

uint32_t lx_import_count(const struct lx_module *m)
{
    return m->nimports;
}

int lx_import_module(const struct lx_module *m, uint32_t idx, const char **name, size_t *len)
{
    size_t p = m->impmod;
    uint32_t i;

    if (idx == 0 || idx > m->nimports)
        return LX_E_RANGE;
    for (i = 1; i < idx; i++)
        p += (size_t)1 + rd8(m, p);
    *len = rd8(m, p);  /* full LEN (LX §2.13) */
    *name = (const char *)m->img + p + 1;
    return LX_OK;
}

int lx_import_proc(const struct lx_module *m, uint32_t off, const char **name, size_t *len, int *overload)
{
    int e = nombre_importado(m, off, name, len);

    if (e == LX_E_CORRUPT)
        return LX_E_RANGE;
    if (e == LX_OK)
        *overload = (rd8(m, m->impproc + off) & ~NAME_LEN_MASK) != 0;
    return e;
}
