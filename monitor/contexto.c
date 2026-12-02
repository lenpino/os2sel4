/*
 * Loading of a CONTEXTRECORD (Spec H7b, R1, implementation decision 2). See
 * contexto.h.
 */

#include "contexto.h"

/* Descriptor fields (Intel SDM, vol. 3A, section 3.4.5). */
#define D_TIPO_ACCEDIDO (1ull << 40)
#define D_TIPO_ESCRIBIBLE (1ull << 41)   /* data: writable; code: readable */
#define D_TIPO_CODIGO (1ull << 43)
#define D_S (1ull << 44)
#define D_DPL(d) ((uint32_t)((d) >> 45) & 3u)
#define D_P (1ull << 47)
#define D_G (1ull << 55)

#define RPL(sel) ((sel) & 3u)
#define ANILLO_3 3u

static uint32_t leer32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* Base, limit and VMCS access rights of a descriptor. The accessed bit is set,
 * as the CPU does when it loads the segment (VM entry requires it, vol. 3C,
 * 26.3.1.2) [PROPIA]. */
static struct ctx_seg seg_de(uint32_t sel, uint64_t d)
{
    struct ctx_seg s;
    uint32_t lim = (uint32_t)(d & 0xFFFFu) | (uint32_t)((d >> 32) & 0xF0000u);

    s.sel = sel & 0xFFFFu;
    s.base = (uint32_t)((d >> 16) & 0xFFFFFFu) | (uint32_t)((d >> 56) & 0xFFu) << 24;
    s.limite = (d & D_G) ? (lim << 12) | 0xFFFu : lim;
    s.ar = ((uint32_t)(d >> 40) & 0xFFu) | ((uint32_t)(d >> 52) & 0xFu) << 12 | 1u;
    return s;
}

struct ctx_seg contexto_segmento(uint32_t sel, uint64_t d)
{
    return seg_de(sel, d);
}

/* A present segment descriptor of ring 3, selected with RPL 3. */
static int de_anillo3(uint32_t sel, uint64_t d)
{
    return d != 0 && (d & D_S) && (d & D_P) && D_DPL(d) == ANILLO_3 && RPL(sel) == ANILLO_3;
}

static int seg_valido(int s, uint32_t sel, ctx_descriptor_fn desc, void *arg, struct ctx_seg *out)
{
    uint64_t d;

    sel &= 0xFFFFu;
    if ((sel & ~3u) == 0) {
        /* The null selector: only DS, ES, FS and GS, as an unusable segment. */
        if (s == CTX_CS || s == CTX_SS)
            return 0;
        out->sel = sel;
        out->base = out->limite = 0;
        out->ar = CTX_AR_INUTILIZABLE;
        return 1;
    }
    d = desc(arg, sel);
    if (!de_anillo3(sel, d))
        return 0;
    switch (s) {
    case CTX_CS:
        if (!(d & D_TIPO_CODIGO))
            return 0;
        break;
    case CTX_SS:
        if ((d & D_TIPO_CODIGO) || !(d & D_TIPO_ESCRIBIBLE))
            return 0;
        break;
    default:
        /* Data, or readable code. */
        if ((d & D_TIPO_CODIGO) && !(d & D_TIPO_ESCRIBIBLE))
            return 0;
        break;
    }
    *out = seg_de(sel, d);
    return 1;
}

int contexto_construir(const uint8_t r[CTX_TAM], const struct ctx_estado *actual, ctx_descriptor_fn desc, void *arg,
                       struct ctx_estado *nuevo)
{
    static const struct {
        int seg;
        uint32_t off, parte;
    } segs[] = {
        { CTX_CS, CTX_OFF_CS, CTX_CONTROL }, { CTX_SS, CTX_OFF_SS, CTX_CONTROL },
        { CTX_DS, CTX_OFF_DS, CTX_SEGMENTS }, { CTX_ES, CTX_OFF_ES, CTX_SEGMENTS },
        { CTX_FS, CTX_OFF_FS, CTX_SEGMENTS }, { CTX_GS, CTX_OFF_GS, CTX_SEGMENTS },
    };
    struct ctx_estado n = *actual;
    uint32_t flags = leer32(r + CTX_OFF_FLAGS), i;

    /* (b) Every selector that ContextFlags asks for, before anything else. */
    for (i = 0; i < sizeof segs / sizeof segs[0]; i++) {
        if (!(flags & segs[i].parte))
            continue;
        if (!seg_valido(segs[i].seg, leer32(r + segs[i].off), desc, arg, &n.seg[segs[i].seg]))
            return CTX_RECHAZO + segs[i].seg;
    }
    /* (c) The rest of the state; EFLAGS is normalized and never rejects. */
    if (flags & CTX_CONTROL) {
        n.ebp = leer32(r + CTX_OFF_EBP);
        n.eip = leer32(r + CTX_OFF_EIP);
        n.esp = leer32(r + CTX_OFF_ESP);
        n.eflags = (actual->eflags & ~EFL_DEL_CONTEXTO) | (leer32(r + CTX_OFF_EFLAGS) & EFL_DEL_CONTEXTO);
    }
    if (flags & CTX_INTEGER) {
        n.eax = leer32(r + CTX_OFF_EAX);
        n.ebx = leer32(r + CTX_OFF_EBX);
        n.ecx = leer32(r + CTX_OFF_ECX);
        n.edx = leer32(r + CTX_OFF_EDX);
        n.esi = leer32(r + CTX_OFF_ESI);
        n.edi = leer32(r + CTX_OFF_EDI);
    }
    *nuevo = n;
    return CTX_OK;
}

const char *contexto_nombre_seg(int s)
{
    static const char *const nombres[CTX_NSEG] = { "es", "cs", "ss", "ds", "fs", "gs" };

    return s >= 0 && s < CTX_NSEG ? nombres[s] : "?";
}
