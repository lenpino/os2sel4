/*
 * The expected context of the guest program of the gate (esperado.h). The
 * positions come from invitado_pos[] (invitado.S); the register values
 * follow the instructions of each loop, one by one.
 */

#include "esperado.h"
#include "h10dc.h"

#define FLAGS_FIJOS 0x202u   /* IF and the reserved bit 1 */
#define CF 0x001u
#define PF 0x004u
#define AF 0x010u
#define ZF 0x040u
#define SF 0x080u
#define OF 0x800u

/* PF: 1 if the low byte of r has an even number of set bits. */
static uint32_t paridad(uint32_t r)
{
    r &= 0xFFu;
    r ^= r >> 4;
    r ^= r >> 2;
    r ^= r >> 1;
    return (~r & 1u) ? PF : 0;
}

static uint32_t invertir_bytes(uint32_t v)
{
    return v >> 24 | (v >> 8 & 0xFF00u) | (v << 8 & 0xFF0000u) | v << 24;
}

uint32_t cg_flags_cmp32(uint32_t a, uint32_t b)
{
    uint32_t r = a - b, f = FLAGS_FIJOS | paridad(r);

    if (a < b)
        f |= CF;
    if ((a ^ b ^ r) & 0x10u)
        f |= AF;
    if (r == 0)
        f |= ZF;
    if (r >> 31)
        f |= SF;
    if (((a ^ b) & (a ^ r)) >> 31)
        f |= OF;
    return f;
}

uint32_t cg_flags_cmp16(uint32_t a, uint32_t b)
{
    uint32_t r, f;

    a &= 0xFFFFu;
    b &= 0xFFFFu;
    r = (a - b) & 0xFFFFu;
    f = FLAGS_FIJOS | paridad(r);
    if (a < b)
        f |= CF;
    if ((a ^ b ^ r) & 0x10u)
        f |= AF;
    if (r == 0)
        f |= ZF;
    if (r >> 15)
        f |= SF;
    if (((a ^ b) & (a ^ r)) >> 15 & 1u)
        f |= OF;
    return f;
}

uint32_t cg_flags_inc16(uint32_t a, uint32_t cf)
{
    uint32_t r = (a + 1u) & 0xFFFFu, f = FLAGS_FIJOS | paridad(r) | (cf & CF);

    if ((r & 0xFu) == 0)
        f |= AF;
    if (r == 0)
        f |= ZF;
    if (r >> 15)
        f |= SF;
    if (r == 0x8000u)
        f |= OF;
    return f;
}

/* Registers of loop A once every instruction of the iteration with counter v ran. */
static void base_a(uint32_t v, struct cg_ctx *e)
{
    e->eax = v;
    e->ebx = 3u * v + A_EBX_K;
    e->ecx = ~v;
    e->edx = 4u * v + A_EDX_K;
    e->esi = invertir_bytes(v);
    e->edi = 9u * v + A_EDI_K;
    e->ebp = v;
    e->esp = H10DC_TOPE;
}

/* Limit of loop A while the counter before the increment is p (H10DC_LIMITE grows by N_A per round). */
static uint32_t limite_a(uint32_t p)
{
    return (uint32_t)H10DC_N_A * (p / (uint32_t)H10DC_N_A + 1u);
}

static void fase_a(const struct cg_ctx *c, unsigned k, struct cg_ctx *e)
{
    static const uint32_t pila[21] = {
        [12] = 4, [13] = 8, [14] = 8, [15] = 12, [16] = 8, [17] = 4,
    };
    uint32_t n, p, lim;

    if (k == 0) {
        p = c->ebp;
        base_a(p, e);
        e->eflags = cg_flags_cmp32(p, limite_a(p));
        return;
    }
    n = c->ebp;   /* after A0, EBP is the counter of this iteration */
    p = n - 1u;
    lim = limite_a(p);
    base_a(p, e);
    e->ebp = n;
    e->eflags = cg_flags_cmp32(p, lim);
    if (k >= 2)
        e->eax = n;
    if (k >= 3)
        e->ebx = 3u * n + A_EBX_K;
    if (k == 4)
        e->ecx = n;
    if (k >= 5)
        e->ecx = ~n;
    if (k >= 6)
        e->edx = 4u * n + A_EDX_K;
    if (k == 7)
        e->esi = n;
    if (k >= 8)
        e->esi = invertir_bytes(n);
    if (k >= 9)
        e->edi = 9u * n + A_EDI_K;
    if (k >= 14 && k <= 16)   /* from MOVZX to POP EDI */
        e->edi = n & 0xFFu;
    e->esp = H10DC_TOPE - pila[k];
    if (k >= 16)
        e->eflags = h10dc_tabla(n & 0xFFu);
    if (k >= 19)
        e->eflags = cg_flags_cmp32(n, lim);
}

/* B and C: the dwords already copied follow from ECX; out of [1, N_B] ECX itself is wrong. */
static void fase_rep(const struct cg_ctx *c, const struct cg_estado *s, int fase, struct cg_ctx *e, uint32_t *medio)
{
    uint32_t hecho = 0;

    e->ecx = c->ecx;
    if (c->ecx >= 1u && c->ecx <= (uint32_t)H10DC_N_B)
        hecho = (uint32_t)H10DC_N_B - c->ecx;
    else
        e->ecx = (uint32_t)H10DC_N_B;
    *medio = hecho > 0;
    e->edx = B_EDX;
    e->esp = H10DC_TOPE;
    e->ebx = s->rondas[fase];
    if (fase == FASE_B) {
        e->eax = B_EAX;
        e->ebp = B_EBP;
        e->eflags = B_FLAGS;
        e->esi = H10DC_FUENTE + 4u * hecho;
        e->edi = H10DC_DESTINO + 4u * hecho;
    } else {
        e->eax = C_EAX;
        e->ebp = C_EBP;
        e->eflags = C_FLAGS;
        e->esi = H10DC_FUENTE + 4u * ((uint32_t)H10DC_N_B - 1u) - 4u * hecho;
        e->edi = H10DC_DESTINO2 + 4u * ((uint32_t)H10DC_N_B - 1u) - 4u * hecho;
    }
}

/* D: SI counts the iterations of the 16-bit loop; j is the position from D0. */
static void fase_d(const struct cg_ctx *c, const struct cg_estado *s, unsigned j, struct cg_ctx *e)
{
    uint32_t si = c->esi & 0xFFFFu, p = j == 0 ? si : (si - 1u) & 0xFFFFu, n = (p + 1u) & 0xFFFFu, ax;
    uint32_t cf = cg_flags_cmp16(p, D_ECX) & CF;

    e->ebx = s->rondas[FASE_D];
    e->ecx = D_ECX;
    e->edx = B_EDX;
    e->edi = D_EDI;
    e->ebp = D_EBP;
    e->esp = H10DC_TOPE;
    if (j == 0) {
        e->esi = D_ESI_ALTO | p;
        e->eax = D_EAX_ALTO | (~p & 0xFFFFu);
        e->eflags = cg_flags_cmp16(p, D_ECX);
        return;
    }
    e->esi = D_ESI_ALTO | n;
    ax = j == 1 ? ~p : j == 2 ? n : ~n;
    e->eax = D_EAX_ALTO | (ax & 0xFFFFu);
    e->eflags = j >= 4 ? cg_flags_cmp16(n, D_ECX) : cg_flags_inc16(p, cf);
}

int cg_esperado(const struct cg_ctx *c, const struct cg_estado *s, struct cg_ctx *e, uint32_t *medio)
{
    unsigned k, desde, hasta;
    uint32_t off;

    *medio = 0;
    if (c->cs == H10DC_CS_PLANO) {
        if (c->eip < H10DC_CODIGO)
            return CG_FUERA;
        off = c->eip - H10DC_CODIGO;
        desde = POS_A0;
        hasta = POS_C_REP;
    } else if (c->cs == D_SELECTOR) {
        off = c->eip;
        desde = POS_D0;
        hasta = POS_D_SALIDA;
    } else {
        return CG_FUERA;
    }
    for (k = desde; k <= hasta; k++)
        if (invitado_pos[k] == off)
            break;
    if (k > hasta)
        return CG_FUERA;
    *e = *c;
    if (k <= POS_A_SALIDA) {
        fase_a(c, k - POS_A0, e);
        return FASE_A;
    }
    if (k == POS_B_REP || k == POS_C_REP) {
        fase_rep(c, s, k == POS_B_REP ? FASE_B : FASE_C, e, medio);
        return k == POS_B_REP ? FASE_B : FASE_C;
    }
    fase_d(c, s, k - POS_D0, e);
    return FASE_D;
}

uint32_t cg_diferencias(const struct cg_ctx *a, const struct cg_ctx *b)
{
    return (a->eax != b->eax ? CG_EAX : 0) | (a->ebx != b->ebx ? CG_EBX : 0) | (a->ecx != b->ecx ? CG_ECX : 0) |
           (a->edx != b->edx ? CG_EDX : 0) | (a->esi != b->esi ? CG_ESI : 0) | (a->edi != b->edi ? CG_EDI : 0) |
           (a->ebp != b->ebp ? CG_EBP : 0) | (a->esp != b->esp ? CG_ESP : 0) |
           (a->eflags != b->eflags ? CG_EFLAGS : 0) | (a->eip != b->eip ? CG_EIP : 0) | (a->cs != b->cs ? CG_CS : 0);
}
