/*
 * Bank of deferred replies of a server (Spec S9, R2; D-200). See srvloop.h
 * and gen_transport.h.
 *
 * gen_defer_save moves the reply cap of the request in progress into a free
 * slot of the bank with seL4_CNode_SaveCaller (seL4 Reference Manual 16.0.0,
 * §3.1.2 and §4.2.4); the token carries the slot index (bits 0-31) and its
 * generation (bits 32-63, never 0). gen_defer_reply answers through that
 * slot and frees it; a token whose generation does not match (already
 * answered, or never handed out) is an internal error that is logged.
 * gen_defer_drop (Spec ST, precision of D-200) frees a slot without
 * answering: the time server drops the waits of an ended process.
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "kal42_boot.h"
#include "srvloop.h"
#include "transport_sel4.h"

static uint32_t n_ranuras;
static uint32_t generacion[GEN_DEFERRED_MAX];   /* current generation, 0 = never used */
static uint8_t ocupada[GEN_DEFERRED_MAX];
static int diferida;   /* the handler in progress saved its caller */
#ifdef OS2_PRUEBA_SENAL
/* Counters of the test image h10de (Spec H10, H10d, section 5, level 3). */
static uint32_t c_diferidas, c_respondidas, c_descartadas;

void srv_defer_report(const char *srv, uint32_t marks)
{
    kal42_puts(srv);
    kal42_puts(": prueba diferidas=");
    kal42_put_dec(c_diferidas);
    kal42_puts(" respondidas=");
    kal42_put_dec(c_respondidas);
    kal42_puts(" descartadas=");
    kal42_put_dec(c_descartadas);
    kal42_puts(" pendientes=");
    kal42_put_dec(kal42_defer_in_use());
    kal42_puts(" marcas=");
    kal42_put_dec(marks);
    kal42_puts("\n");
}
#endif

void srv_defer_init(uint32_t slots)
{
    n_ranuras = slots < GEN_DEFERRED_MAX ? slots : GEN_DEFERRED_MAX;
}

uint32_t kal42_defer_in_use(void)
{
    uint32_t i, n = 0;

    for (i = 0; i < n_ranuras; i++)
        n += ocupada[i];
    return n;
}

gen_token_t gen_defer_save(const struct gen_caller *caller)
{
    uint32_t i;

    (void)caller;   /* the kernel keeps the caller in the reply cap */
    for (i = 0; i < n_ranuras && ocupada[i]; i++)
        ;
    if (i == n_ranuras)
        return 0;
    if (seL4_CNode_SaveCaller(GEN_SLOT_CNODE, GEN_SLOT_DEFERRED(i), seL4_WordBits) != seL4_NoError) {
        kal42_puts("srvloop: SaveCaller falló en la ranura ");
        kal42_put_dec(i);
        kal42_puts("\n");
        return 0;
    }
    if (++generacion[i] == 0)
        generacion[i] = 1;
    ocupada[i] = 1;
    diferida = 1;
#ifdef OS2_PRUEBA_SENAL
    c_diferidas++;
#endif
    return (gen_token_t)generacion[i] << 32 | i;
}

int gen_defer_taken(void)
{
    int r = diferida;

    diferida = 0;
    return r;
}

void gen_defer_reply(gen_token_t token, const struct gen_msg *rep)
{
    uint32_t i = (uint32_t)token, g = (uint32_t)(token >> 32);

    if (i >= n_ranuras || !ocupada[i] || g == 0 || generacion[i] != g) {
        kal42_puts("srvloop: ficha vencida ");
        kal42_put_hex(token);
        kal42_puts("\n");
        return;
    }
    transport_reply_saved(GEN_SLOT_DEFERRED(i), rep);
    /* The send uses up the reply cap; if it was not sent, nothing is left. */
    seL4_CNode_Delete(GEN_SLOT_CNODE, GEN_SLOT_DEFERRED(i), seL4_WordBits);
    ocupada[i] = 0;
#ifdef OS2_PRUEBA_SENAL
    c_respondidas++;
#endif
}

void gen_defer_drop(gen_token_t token)
{
    uint32_t i = (uint32_t)token, g = (uint32_t)(token >> 32);

    /* An old token or an empty slot: no effect (idempotent). */
    if (i >= n_ranuras || !ocupada[i] || g == 0 || generacion[i] != g)
        return;
    seL4_CNode_Delete(GEN_SLOT_CNODE, GEN_SLOT_DEFERRED(i), seL4_WordBits);
    /* The token of this save can no longer answer through the slot. */
    if (++generacion[i] == 0)
        generacion[i] = 1;
    ocupada[i] = 0;
#ifdef OS2_PRUEBA_SENAL
    c_descartadas++;
#endif
}
