/*
 * Host test of the expected context of the gate of H10d (Spec H10, H10d,
 * section 4; test/h10dc/arch/x86_64/esperado.c): values computed by hand at
 * positions of every phase, the detection of a change in each field (the
 * negative control in the host) and the positions that are not checked.
 */

#include <string.h>

#include "esperado.h"
#include "h10dc.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

static const struct cg_estado estado = { { 5, 9, 11, 13 } };

static struct cg_ctx en(unsigned pos)
{
    struct cg_ctx c;
    uint32_t off = invitado_pos[pos];
    int d16 = pos >= POS_D0;

    memset(&c, 0, sizeof c);
    c.cs = d16 ? D_SELECTOR : H10DC_CS_PLANO;
    c.eip = d16 ? off : H10DC_CODIGO + off;
    return c;
}

/* The expected context at pos for a capture whose counter register is already set in c. */
static struct cg_ctx esperado(struct cg_ctx c, int fase, uint32_t medio)
{
    struct cg_ctx e;
    uint32_t m = 99;

    CHECK_EQ(cg_esperado(&c, &estado, &e, &m), fase);
    CHECK_EQ(m, medio);
    CHECK_EQ(e.eip, c.eip);
    CHECK_EQ(e.cs, c.cs);
    return e;
}

static void flags(void)
{
    CHECK_EQ(cg_flags_cmp32(0, H10DC_N_A), 0x287);          /* CF, PF, SF */
    CHECK_EQ(cg_flags_cmp32(H10DC_N_A, H10DC_N_A), 0x246);  /* ZF, PF */
    CHECK_EQ(cg_flags_cmp32(0x80000000u, 1), 0xA16);        /* OF, AF, PF: 0x7FFFFFFF */
    CHECK_EQ(cg_flags_cmp16(0, 0xFFFF), 0x213);             /* CF, AF */
    CHECK_EQ(cg_flags_cmp16(0xFFFF, 0xFFFF), 0x246);
    CHECK_EQ(cg_flags_inc16(0, 1), 0x203);                  /* CF kept */
    CHECK_EQ(cg_flags_inc16(0x7FFF, 0), 0xA96);             /* OF, SF, AF, PF: 0x8000 */
    CHECK_EQ(cg_flags_inc16(0xFFFF, 1), 0x257);             /* ZF, AF, PF, CF */
    CHECK_EQ(h10dc_tabla(0xFF), 0xAD7);
    CHECK_EQ(h10dc_tabla(0), 0x202);
}

static void fase_a(void)
{
    struct cg_ctx c, e;

    /* A0 before the first iteration: every register as set up, EFLAGS of cmp 0, N_A. */
    c = en(POS_A0);
    e = esperado(c, FASE_A, 0);
    CHECK_EQ(e.eax, 0);
    CHECK_EQ(e.ebx, 0x11);
    CHECK_EQ(e.ecx, 0xFFFFFFFFu);
    CHECK_EQ(e.edx, 0x1234);
    CHECK_EQ(e.esi, 0);
    CHECK_EQ(e.edi, 7);
    CHECK_EQ(e.ebp, 0);
    CHECK_EQ(e.esp, H10DC_TOPE);
    CHECK_EQ(e.eflags, 0x287);

    /* A5 of the iteration 7: EAX, EBX and ECX already of 7; EDX, ESI and EDI still of 6. */
    c = en(POS_A0 + 5);
    c.ebp = 7;
    e = esperado(c, FASE_A, 0);
    CHECK_EQ(e.eax, 7);
    CHECK_EQ(e.ebx, 0x26);
    CHECK_EQ(e.ecx, 0xFFFFFFF8u);
    CHECK_EQ(e.edx, 0x124C);
    CHECK_EQ(e.esi, 0x06000000u);
    CHECK_EQ(e.edi, 0x3D);
    CHECK_EQ(e.ebp, 7);
    CHECK_EQ(e.esp, H10DC_TOPE);
    CHECK_EQ(e.eflags, cg_flags_cmp32(6, H10DC_N_A));

    /* A4: ECX holds the counter before NOT. */
    c = en(POS_A0 + 4);
    c.ebp = 7;
    CHECK_EQ(esperado(c, FASE_A, 0).ecx, 7);

    /* A15 of 0x1FF: three pushes, EDI = the low byte, EFLAGS not yet loaded. */
    c = en(POS_A0 + 15);
    c.ebp = 0x1FF;
    e = esperado(c, FASE_A, 0);
    CHECK_EQ(e.esp, H10DC_TOPE - 12);
    CHECK_EQ(e.edi, 0xFF);
    CHECK_EQ(e.eflags, cg_flags_cmp32(0x1FE, H10DC_N_A));
    CHECK_EQ(e.esi, 0xFF010000u);

    /* A16: after POPFD, the value of the table. */
    c = en(POS_A0 + 16);
    c.ebp = 0x1FF;
    e = esperado(c, FASE_A, 0);
    CHECK_EQ(e.eflags, 0xAD7);
    CHECK_EQ(e.esp, H10DC_TOPE - 8);
    CHECK_EQ(e.edi, 0xFF);

    /* A17: EDI restored. */
    c = en(POS_A0 + 17);
    c.ebp = 0x1FF;
    e = esperado(c, FASE_A, 0);
    CHECK_EQ(e.edi, 9u * 0x1FF + 7);
    CHECK_EQ(e.esp, H10DC_TOPE - 4);

    /* A19 and the exit, at the end of round 1: CMP gives ZF. */
    c = en(POS_A0 + 19);
    c.ebp = H10DC_N_A;
    CHECK_EQ(esperado(c, FASE_A, 0).eflags, 0x246);
    c = en(POS_A_SALIDA);
    c.ebp = H10DC_N_A;
    e = esperado(c, FASE_A, 0);
    CHECK_EQ(e.eflags, 0x246);
    CHECK_EQ(e.eax, H10DC_N_A);
    CHECK_EQ(e.esp, H10DC_TOPE);

    /* A0 at the start of round 2: the limit is 2 N_A. */
    c = en(POS_A0);
    c.ebp = H10DC_N_A;
    CHECK_EQ(esperado(c, FASE_A, 0).eflags, cg_flags_cmp32(H10DC_N_A, 2u * H10DC_N_A));
}

static void fases_rep(void)
{
    struct cg_ctx c, e;

    c = en(POS_B_REP);
    c.ecx = H10DC_N_B / 2;
    e = esperado(c, FASE_B, 1);
    CHECK_EQ(e.esi, H10DC_FUENTE + 2u * H10DC_N_B);
    CHECK_EQ(e.edi, H10DC_DESTINO + 2u * H10DC_N_B);
    CHECK_EQ(e.ecx, H10DC_N_B / 2);
    CHECK_EQ(e.eax, B_EAX);
    CHECK_EQ(e.ebx, 9);
    CHECK_EQ(e.edx, B_EDX);
    CHECK_EQ(e.ebp, B_EBP);
    CHECK_EQ(e.eflags, B_FLAGS);

    /* Not started yet: not in the middle. */
    c.ecx = H10DC_N_B;
    CHECK_EQ(esperado(c, FASE_B, 0).esi, H10DC_FUENTE);
    /* ECX = 0 cannot be at the REP: a difference in ECX. */
    c.ecx = 0;
    e = esperado(c, FASE_B, 0);
    CHECK(cg_diferencias(&c, &e) & CG_ECX);

    c = en(POS_C_REP);
    c.ecx = 1;
    e = esperado(c, FASE_C, 1);
    CHECK_EQ(e.esi, H10DC_FUENTE);
    CHECK_EQ(e.edi, H10DC_DESTINO2);
    CHECK_EQ(e.eflags, C_FLAGS);
    CHECK_EQ(e.ebx, 11);
    CHECK_EQ(e.eax, C_EAX);
    CHECK_EQ(e.ebp, C_EBP);
}

static void fase_d(void)
{
    struct cg_ctx c, e;

    c = en(POS_D0);
    c.esi = D_ESI_ALTO;
    e = esperado(c, FASE_D, 0);
    CHECK_EQ(e.eax, D_EAX_ALTO | 0xFFFF);
    CHECK_EQ(e.eflags, 0x213);
    CHECK_EQ(e.ebx, 13);
    CHECK_EQ(e.ecx, D_ECX);

    c = en(POS_D0 + 1);
    c.esi = D_ESI_ALTO | 1;
    e = esperado(c, FASE_D, 0);
    CHECK_EQ(e.eflags, 0x203);
    CHECK_EQ(e.eax, D_EAX_ALTO | 0xFFFF);
    CHECK_EQ(e.esi, D_ESI_ALTO | 1);

    /* D1 to D3 of the iteration 0x1234: AX is ~0x1233 before MOV, 0x1234 before NOT and ~0x1234 after. */
    c = en(POS_D0 + 1);
    c.esi = D_ESI_ALTO | 0x1234;
    CHECK_EQ(esperado(c, FASE_D, 0).eax, D_EAX_ALTO | 0xEDCC);
    c = en(POS_D0 + 2);
    c.esi = D_ESI_ALTO | 0x1234;
    CHECK_EQ(esperado(c, FASE_D, 0).eax, D_EAX_ALTO | 0x1234);
    c = en(POS_D0 + 3);
    c.esi = D_ESI_ALTO | 0x1234;
    CHECK_EQ(esperado(c, FASE_D, 0).eax, D_EAX_ALTO | 0xEDCB);
    c = en(POS_D0 + 4);
    c.esi = D_ESI_ALTO | 0x1234;
    e = esperado(c, FASE_D, 0);
    CHECK_EQ(e.eax, D_EAX_ALTO | 0xEDCB);
    CHECK_EQ(e.eflags, cg_flags_cmp16(0x1234, 0xFFFF));
    c = en(POS_D_SALIDA);
    c.esi = D_ESI_ALTO | 0xFFFF;
    CHECK_EQ(esperado(c, FASE_D, 0).eflags, 0x246);
}

/* Every field altered alone, at every checked position, gives exactly its bit. */
static void alteraciones(void)
{
    unsigned pos, f;

    for (pos = 0; pos < POS_N; pos++) {
        struct cg_ctx c = en(pos), e;
        uint32_t m;
        int fase;

        c.ebp = 0x12345;
        c.ecx = 100;
        c.esi = D_ESI_ALTO | 0x77;
        fase = cg_esperado(&c, &estado, &e, &m);
        CHECK(fase != CG_FUERA);
        c = e;   /* a correct capture */
        CHECK_EQ(cg_esperado(&c, &estado, &e, &m), fase);
        CHECK_EQ(cg_diferencias(&c, &e), 0);
        for (f = 0; f < 9; f++) {   /* EIP and CS change the position */
            struct cg_ctx a;
            uint32_t v[sizeof c / sizeof(uint32_t)];

            memcpy(v, &c, sizeof c);
            v[f] ^= 1u << (f * 3 % 32);
            memcpy(&a, v, sizeof a);
            if (cg_esperado(&a, &estado, &e, &m) == CG_FUERA) {
                CHECK(0);
                continue;
            }
            /* The counter register carries the position: changing it changes the others too. */
            if ((fase == FASE_A && f == 6) || ((fase == FASE_B || fase == FASE_C) && f == 2) ||
                (fase == FASE_D && f == 4)) {
                CHECK(cg_diferencias(&a, &e) != 0);
                continue;
            }
            CHECK_EQ(cg_diferencias(&a, &e), 1u << f);
        }
    }
}

static void fuera(void)
{
    struct cg_ctx c = en(POS_A0), e;
    uint32_t m;

    c.eip += 1;   /* inside A0, not at an instruction boundary of the table */
    CHECK_EQ(cg_esperado(&c, &estado, &e, &m), CG_FUERA);
    c = en(POS_A0);
    c.cs = 0x63;
    CHECK_EQ(cg_esperado(&c, &estado, &e, &m), CG_FUERA);
    c = en(POS_D0);
    c.cs = H10DC_CS_PLANO;   /* the offset of D0 as a flat EIP is below the code */
    CHECK_EQ(cg_esperado(&c, &estado, &e, &m), CG_FUERA);
    c = en(POS_A0);
    c.cs = D_SELECTOR;
    c.eip = invitado_pos[POS_A0];   /* a 32-bit position seen through the 16-bit selector */
    CHECK_EQ(cg_esperado(&c, &estado, &e, &m), CG_FUERA);
}

int main(void)
{
    PRUEBA(flags);
    PRUEBA(fase_a);
    PRUEBA(fases_rep);
    PRUEBA(fase_d);
    PRUEBA(alteraciones);
    PRUEBA(fuera);
    printf("%d comprobaciones, %d fallas\n", prueba_checks, prueba_fallas);
    return prueba_fallas != 0;
}
