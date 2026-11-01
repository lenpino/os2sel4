/*
 * Unit tests of lib/epoch (Spec S10, R5a and R5b; D-213): the initial pages,
 * the operations of the reader and the collector, the clearing of a slot by
 * the owner of the space (B2), the reclamation condition (E) over the whole
 * page of slots, the index outside the page (k = 512) and the value that
 * epoch_retire returns (t of D-213, after the increment).
 */

#include <string.h>

#include "epoch.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

static struct epoch_global global;
static struct epoch_slots ranuras;

static void reiniciar(void)
{
    memset(&global, 0xAB, sizeof global);
    memset(&ranuras, 0xAB, sizeof ranuras);
    epoch_init(&global, &ranuras);
}

static void inicial(void)
{
    uint32_t k, activas = 0;

    reiniciar();
    CHECK_EQ(atomic_load(&global.g), EPOCH_INITIAL);
    for (k = 0; k < EPOCH_SLOTS; k++)
        activas += atomic_load(&ranuras.s[k]) != 0;
    CHECK_EQ(activas, 0);
    CHECK_EQ(sizeof ranuras, 4096);
    CHECK_EQ(EPOCH_INITIAL, 1);   /* an active slot is never 0 */
}

static void lector(void)
{
    reiniciar();
    CHECK_EQ(epoch_enter(&global, &ranuras, 3), 1);
    CHECK_EQ(atomic_load(&ranuras.s[3]), 1);
    CHECK_EQ(atomic_load(&ranuras.s[2]), 0);
    epoch_exit(&ranuras, 3);
    CHECK_EQ(atomic_load(&ranuras.s[3]), 0);
    CHECK_EQ(atomic_load(&global.g), 1);   /* the reader never writes G */
}

/* k = 511 is the last slot of the page; k = 512 is outside and touches nothing. */
static void limites(void)
{
    struct epoch_slots copia;

    reiniciar();
    CHECK_EQ(EPOCH_SLOTS, 512);
    CHECK_EQ(epoch_enter(&global, &ranuras, 511), 1);
    CHECK_EQ(atomic_load(&ranuras.s[511]), 1);
    CHECK(epoch_exit(&ranuras, 511));
    CHECK_EQ(atomic_load(&ranuras.s[511]), 0);
    epoch_enter(&global, &ranuras, 511);
    CHECK(epoch_clear(&ranuras, 511));
    CHECK_EQ(atomic_load(&ranuras.s[511]), 0);
    memcpy(&copia, &ranuras, sizeof copia);
    CHECK_EQ(epoch_enter(&global, &ranuras, 512), 0);
    CHECK(!epoch_exit(&ranuras, 512));
    CHECK(!epoch_clear(&ranuras, 512));
    CHECK(!epoch_exit(&ranuras, 0xFFFFFFFFu));
    CHECK_EQ(memcmp(&copia, &ranuras, sizeof copia), 0);
}

/* epoch_retire returns the value after the increment (t of D-213) and leaves it in G. */
static void retiro(void)
{
    reiniciar();
    CHECK_EQ(epoch_retire(&global), 2);
    CHECK_EQ(atomic_load(&global.g), 2);
    CHECK_EQ(epoch_retire(&global), 3);
    CHECK_EQ(atomic_load(&global.g), 3);
    /* A reader that enters after the retirement publishes the new epoch. */
    CHECK_EQ(epoch_enter(&global, &ranuras, 0), 3);
}

static void condicion(void)
{
    uint64_t t;

    reiniciar();
    CHECK(epoch_reclaimable(&ranuras, 2));   /* every slot quiescent */
    epoch_enter(&global, &ranuras, 5);       /* ACTIVE(1) */
    t = epoch_retire(&global);               /* RETIRED(2) */
    CHECK(!epoch_reclaimable(&ranuras, t));  /* 1 < 2: the reader may hold the frame */
    epoch_enter(&global, &ranuras, 7);       /* ACTIVE(2) = t: entered after the retirement */
    CHECK(!epoch_reclaimable(&ranuras, t));  /* slot 5 still blocks */
    epoch_exit(&ranuras, 5);
    CHECK(epoch_reclaimable(&ranuras, t));   /* 0 or >= t everywhere */
    /* The last slot of the page is evaluated too. */
    atomic_store(&ranuras.s[511], 1);
    CHECK(!epoch_reclaimable(&ranuras, t));
}

static void dueno(void)
{
    uint64_t t;

    reiniciar();
    epoch_enter(&global, &ranuras, 9);   /* the TCB of slot 9 is then stopped for good */
    t = epoch_retire(&global);
    CHECK(!epoch_reclaimable(&ranuras, t));
    epoch_clear(&ranuras, 9);            /* B2: only the owner of the space, after stopping it */
    CHECK_EQ(atomic_load(&ranuras.s[9]), 0);
    CHECK(epoch_reclaimable(&ranuras, t));
    /* The reused slot starts quiescent and publishes the current epoch. */
    CHECK_EQ(epoch_enter(&global, &ranuras, 9), t);
}

/* Spec S10, R9: kal42_epoch_slot reads S[k]; UINT64_MAX outside the page. */
static void valor_de_ranura(void)
{
    reiniciar();
    CHECK_EQ(kal42_epoch_slot(&ranuras, 7), 0);
    CHECK_EQ(epoch_enter(&global, &ranuras, 7), 1);
    CHECK_EQ(kal42_epoch_slot(&ranuras, 7), 1);
    epoch_exit(&ranuras, 7);
    CHECK_EQ(kal42_epoch_slot(&ranuras, 7), 0);
    CHECK_EQ(kal42_epoch_slot(&ranuras, EPOCH_SLOTS - 1), 0);
    CHECK_EQ(kal42_epoch_slot(&ranuras, EPOCH_SLOTS), UINT64_MAX);
}

int main(void)
{
    PRUEBA(inicial);
    PRUEBA(lector);
    PRUEBA(limites);
    PRUEBA(retiro);
    PRUEBA(condicion);
    PRUEBA(dueno);
    PRUEBA(valor_de_ranura);
    return PRUEBA_FIN();
}
