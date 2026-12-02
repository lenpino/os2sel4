/*
 * The frame of a delivered exception (Spec H7b, R2). See marco.h.
 */

#include "marco.h"

/* Access rights of a segment in the VMCS (Intel SDM, vol. 3C, 24.4.1). */
#define AR_EXPANDE_ABAJO 0x4u   /* data segment: type bit 2 */
#define AR_CODIGO 0x8u
#define AR_B (1u << 14)          /* D/B: the stack uses ESP */
#define AR_INUTILIZABLE (1u << 16)
#define TOPE_16 0xFFFFull
#define TOPE_32 0xFFFFFFFFull
#define MAX_PARAMS 2u           /* the parameters the reply carries */

static void poner32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

int marco_ubicar(const struct ctx_seg *ss, uint32_t esp, uint32_t tam, uint32_t *f)
{
    int b = (ss->ar & AR_B) != 0;
    uint64_t sp = b ? esp : (esp & TOPE_16), tope = b ? TOPE_32 : TOPE_16;
    uint64_t ptr, abajo, n;

    if (ss->ar & AR_INUTILIZABLE)
        return MARCO_SS_INUTILIZABLE;
    ptr = (uint64_t)ss->base + sp;
    if (ptr > TOPE_32 + 1u)
        return MARCO_4G;
    if (ptr < tam)
        return MARCO_SP_CORTO;
    abajo = (ptr - tam) & ~3ull;
    n = ptr - abajo;
    if (sp < n)
        return MARCO_SP_CORTO;
    if (!(ss->ar & AR_CODIGO) && (ss->ar & AR_EXPANDE_ABAJO)) {
        if (sp - n <= ss->limite || sp - 1 > tope)
            return MARCO_LIMITE;
    } else if (sp - 1 > ss->limite) {
        return MARCO_LIMITE;
    }
    *f = (uint32_t)abajo;
    return MARCO_OK;
}

void marco_llenar(uint8_t buf[MARCO_TAM], uint32_t f, const struct ctx_estado *e, uint32_t eip_lineal,
                  uint32_t numero, uint32_t nparam, uint32_t info0, uint32_t info1)
{
    uint8_t *rep = buf + 0x0C, *ctx = buf + 0x0C + MARCO_REP;
    uint32_t i;

    for (i = 0; i < MARCO_TAM; i++)
        buf[i] = 0;
    poner32(buf + 0x04, f + 0x0C);
    poner32(buf + 0x08, f + 0x0C + MARCO_REP);
    poner32(rep + 0x00, numero);
    poner32(rep + 0x0C, eip_lineal);
    poner32(rep + 0x10, nparam);
    if (nparam > 0)
        poner32(rep + 0x14, info0);
    if (nparam > 1)
        poner32(rep + 0x18, info1);
    poner32(ctx + CTX_OFF_FLAGS, CTX_CONTROL | CTX_INTEGER | CTX_SEGMENTS);
    poner32(ctx + CTX_OFF_GS, e->seg[CTX_GS].sel);
    poner32(ctx + CTX_OFF_FS, e->seg[CTX_FS].sel);
    poner32(ctx + CTX_OFF_ES, e->seg[CTX_ES].sel);
    poner32(ctx + CTX_OFF_DS, e->seg[CTX_DS].sel);
    poner32(ctx + CTX_OFF_EDI, e->edi);
    poner32(ctx + CTX_OFF_ESI, e->esi);
    poner32(ctx + CTX_OFF_EAX, e->eax);
    poner32(ctx + CTX_OFF_EBX, e->ebx);
    poner32(ctx + CTX_OFF_ECX, e->ecx);
    poner32(ctx + CTX_OFF_EDX, e->edx);
    poner32(ctx + CTX_OFF_EBP, e->ebp);
    poner32(ctx + CTX_OFF_EIP, e->eip);
    poner32(ctx + CTX_OFF_CS, e->seg[CTX_CS].sel);
    poner32(ctx + CTX_OFF_EFLAGS, e->eflags);
    poner32(ctx + CTX_OFF_ESP, e->esp);
    poner32(ctx + CTX_OFF_SS, e->seg[CTX_SS].sel);
}

int marco_respuesta_valida(uint32_t action, uint32_t number, uint32_t nparam, uint32_t entry, uint32_t limite)
{
    if (action == MARCO_TERMINAR)
        return 1;
    return action == MARCO_ENTREGAR && number != 0 && nparam <= MAX_PARAMS && entry != 0 && entry < limite;
}
