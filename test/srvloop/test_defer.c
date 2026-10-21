/*
 * Host tests of the bank of deferred replies (lib/srvloop/defer.c; Spec S9,
 * D-200) and of gen_defer_drop (Spec ST, R3, precision of D-200): after a
 * drop a late reply with the same token has no effect, the drop is
 * idempotent and the slot goes back to the bank.
 */

#include <string.h>

#include "gen_cspace.h"
#include "prueba.h"
#include "srvloop.h"
#include "transport_sel4.h"

int prueba_fallas;
int prueba_checks;

/* --- Fakes of seL4, the transport and the debug output ---------------------------- */

static uint8_t guardada[GEN_DEFERRED_MAX];   /* the slot holds a reply cap */
static unsigned borrados, respuestas;
static seL4_CPtr ultima_respuesta;
static char registro[512];

seL4_Error seL4_CNode_SaveCaller(seL4_CPtr root, seL4_Word index, uint8_t depth)
{
    (void)root;
    (void)depth;
    guardada[index - GEN_SLOT_DEFERRED(0)] = 1;
    return seL4_NoError;
}

seL4_Error seL4_CNode_Delete(seL4_CPtr root, seL4_Word index, uint8_t depth)
{
    (void)root;
    (void)depth;
    borrados++;
    guardada[index - GEN_SLOT_DEFERRED(0)] = 0;
    return seL4_NoError;
}

void transport_reply_saved(seL4_CPtr cap, const struct gen_msg *m)
{
    (void)m;
    if (guardada[cap - GEN_SLOT_DEFERRED(0)]) {
        respuestas++;
        ultima_respuesta = cap;
    }
}

void os2sel4_puts(const char *s)
{
    strncat(registro, s, sizeof registro - strlen(registro) - 1);
}

void os2sel4_put_hex(uint64_t n)
{
    (void)n;
    os2sel4_puts("<hex>");
}

void os2sel4_put_dec(uint64_t n)
{
    (void)n;
    os2sel4_puts("<dec>");
}

static const struct gen_caller llamador = { GEN_KIND_NATIVE, 3, 1 };
static const struct gen_msg respuesta;

/* The bank is static in defer.c: every test leaves it empty. */
static void reiniciar(void)
{
    borrados = respuestas = 0;
    ultima_respuesta = 0;
    registro[0] = 0;
}

static void guardar_y_responder(void)
{
    gen_token_t f;

    reiniciar();
    srv_defer_init(2);
    f = gen_defer_save(&llamador);
    CHECK(f != 0);
    CHECK_EQ(gen_defer_taken(), 1);
    CHECK_EQ(gen_defer_taken(), 0);
    gen_defer_reply(f, &respuesta);
    CHECK_EQ(respuestas, 1);
    CHECK_EQ(ultima_respuesta, GEN_SLOT_DEFERRED((uint32_t)f));
    CHECK_EQ(borrados, 1);
    /* A drop after the reply has no effect. */
    gen_defer_drop(f);
    CHECK_EQ(borrados, 1);
    CHECK_EQ(registro[0], 0);
}

static void soltar_sin_responder(void)
{
    gen_token_t f, g;

    reiniciar();
    srv_defer_init(2);
    f = gen_defer_save(&llamador);
    gen_defer_taken();
    gen_defer_drop(f);
    CHECK_EQ(borrados, 1);
    CHECK_EQ(respuestas, 0);
    CHECK_EQ(guardada[(uint32_t)f], 0);
    /* Idempotent: a second drop of the same token does nothing. */
    gen_defer_drop(f);
    CHECK_EQ(borrados, 1);
    /* A late reply with the same token has no effect (it is logged as stale). */
    gen_defer_reply(f, &respuesta);
    CHECK_EQ(respuestas, 0);
    CHECK(strstr(registro, "srvloop: ficha vencida") != NULL);
    /* The slot is back in the bank, with another generation. */
    g = gen_defer_save(&llamador);
    gen_defer_taken();
    CHECK_EQ((uint32_t)g, (uint32_t)f);
    CHECK(g != f);
    /* The old token cannot drop the new save. */
    gen_defer_drop(f);
    CHECK_EQ(borrados, 1);
    CHECK_EQ(guardada[(uint32_t)g], 1);
    gen_defer_reply(g, &respuesta);
    CHECK_EQ(respuestas, 1);
}

static void banco_lleno(void)
{
    gen_token_t a, b;

    reiniciar();
    srv_defer_init(2);
    a = gen_defer_save(&llamador);
    b = gen_defer_save(&llamador);
    gen_defer_taken();
    CHECK(a != 0 && b != 0);
    CHECK_EQ(gen_defer_save(&llamador), 0);
    gen_defer_drop(a);
    a = gen_defer_save(&llamador);
    gen_defer_taken();
    CHECK(a != 0);
    gen_defer_drop(a);
    gen_defer_drop(b);
    CHECK_EQ(borrados, 3);
    CHECK_EQ(respuestas, 0);
}

static void fichas_invalidas(void)
{
    reiniciar();
    srv_defer_init(2);
    gen_defer_drop(0);
    gen_defer_drop((gen_token_t)1 << 32 | 1);    /* empty slot */
    gen_defer_drop((gen_token_t)1 << 32 | 999);  /* outside the bank */
    CHECK_EQ(borrados, 0);
    CHECK_EQ(registro[0], 0);
}

int main(void)
{
    PRUEBA(guardar_y_responder);
    PRUEBA(soltar_sin_responder);
    PRUEBA(banco_lleno);
    PRUEBA(fichas_invalidas);
    return PRUEBA_FIN();
}
