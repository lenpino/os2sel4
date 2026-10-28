/*
 * Unit tests of lib/epoch (Spec S10, R5a; D-213): the initial page, the
 * operations of the reader and the collector, the clearing of a slot by the
 * owner of the space (B2) and the reclamation condition (E).
 */

#include <string.h>

#include "epoch.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

static struct epoch_page pagina;

static void reiniciar(void)
{
    memset(&pagina, 0xAB, sizeof pagina);
    epoch_init(&pagina);
}

static void inicial(void)
{
    uint32_t k, activas = 0;

    reiniciar();
    CHECK_EQ(atomic_load(&pagina.g), EPOCH_INITIAL);
    for (k = 0; k < EPOCH_SLOTS; k++)
        activas += atomic_load(&pagina.s[k]) != 0;
    CHECK_EQ(activas, 0);
    CHECK_EQ(sizeof pagina, 4096);
    CHECK_EQ(EPOCH_INITIAL, 1);   /* an active slot is never 0 */
}

static void lector(void)
{
    reiniciar();
    CHECK_EQ(epoch_enter(&pagina, 3), 1);
    CHECK_EQ(atomic_load(&pagina.s[3]), 1);
    CHECK_EQ(atomic_load(&pagina.s[2]), 0);
    epoch_exit(&pagina, 3);
    CHECK_EQ(atomic_load(&pagina.s[3]), 0);
    /* The last slot of the page. */
    CHECK_EQ(epoch_enter(&pagina, EPOCH_SLOTS - 1), 1);
    epoch_exit(&pagina, EPOCH_SLOTS - 1);
}

static void retiro(void)
{
    reiniciar();
    CHECK_EQ(epoch_retire(&pagina), 2);
    CHECK_EQ(epoch_retire(&pagina), 3);
    CHECK_EQ(atomic_load(&pagina.g), 3);
    /* A reader that enters after the retirement publishes the new epoch. */
    CHECK_EQ(epoch_enter(&pagina, 0), 3);
}

static void condicion(void)
{
    uint64_t t;

    reiniciar();
    CHECK(epoch_reclaimable(&pagina, 2, EPOCH_SLOTS));   /* every slot quiescent */
    epoch_enter(&pagina, 5);                              /* ACTIVE(1) */
    t = epoch_retire(&pagina);                            /* RETIRED(2) */
    CHECK(!epoch_reclaimable(&pagina, t, EPOCH_SLOTS));   /* 1 < 2: the reader may hold the frame */
    CHECK(epoch_reclaimable(&pagina, t, 5));              /* slot 5 outside the n slots evaluated */
    epoch_enter(&pagina, 7);                              /* ACTIVE(2) = t: entered after the retirement */
    CHECK(!epoch_reclaimable(&pagina, t, EPOCH_SLOTS));   /* slot 5 still blocks */
    epoch_exit(&pagina, 5);
    CHECK(epoch_reclaimable(&pagina, t, EPOCH_SLOTS));    /* 0 or >= t everywhere */
    /* n beyond the page is clamped. */
    CHECK(epoch_reclaimable(&pagina, t, 100000));
}

static void dueno(void)
{
    uint64_t t;

    reiniciar();
    epoch_enter(&pagina, 9);    /* the TCB of slot 9 is then stopped for good */
    t = epoch_retire(&pagina);
    CHECK(!epoch_reclaimable(&pagina, t, EPOCH_SLOTS));
    epoch_clear(&pagina, 9);    /* B2: only the owner of the space, after stopping it */
    CHECK_EQ(atomic_load(&pagina.s[9]), 0);
    CHECK(epoch_reclaimable(&pagina, t, EPOCH_SLOTS));
    /* The reused slot starts quiescent and publishes the current epoch. */
    CHECK_EQ(epoch_enter(&pagina, 9), t);
}

int main(void)
{
    PRUEBA(inicial);
    PRUEBA(lector);
    PRUEBA(retiro);
    PRUEBA(condicion);
    PRUEBA(dueno);
    return PRUEBA_FIN();
}
