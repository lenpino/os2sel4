/*
 * Host tests of the alarm slots of the time server (Spec SM, R1; D-218):
 * replacement, cancellation, instant already reached, one slot per server,
 * order of expiry, and a property check against a reference model with a
 * fixed seed: each arming signals at most once, and the next instant is
 * always the earliest one pending.
 */

#include "alarmas.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

static struct alarmas a;

static void reemplazo(void)
{
    uint64_t v = 0;
    uint32_t s = 99;

    alarmas_init(&a);
    CHECK_EQ(alarmas_proxima(&a, &v), 0);
    CHECK_EQ(alarmas_armar(&a, 3, 500, 100), 0);
    CHECK_EQ(alarmas_proxima(&a, &v), 1);
    CHECK_EQ(v, 500);
    /* Every call replaces the alarm in force, earlier or later. */
    CHECK_EQ(alarmas_armar(&a, 3, 900, 100), 0);
    CHECK_EQ(alarmas_proxima(&a, &v), 1);
    CHECK_EQ(v, 900);
    CHECK_EQ(alarmas_armar(&a, 3, 200, 100), 0);
    CHECK_EQ(alarmas_proxima(&a, &v), 1);
    CHECK_EQ(v, 200);
    CHECK_EQ(alarmas_sacar_vencida(&a, 199, &s), 0);
    CHECK_EQ(alarmas_sacar_vencida(&a, 200, &s), 1);
    CHECK_EQ(s, 3);
    /* It signals once: the slot is empty after expiring. */
    CHECK_EQ(alarmas_sacar_vencida(&a, ~0ull, &s), 0);
    CHECK_EQ(alarmas_proxima(&a, &v), 0);
}

static void cancelacion(void)
{
    uint64_t v = 0;
    uint32_t s = 99;

    alarmas_init(&a);
    CHECK_EQ(alarmas_armar(&a, 1, 500, 100), 0);
    CHECK_EQ(alarmas_armar(&a, 1, 0, 100), 0);
    CHECK_EQ(alarmas_proxima(&a, &v), 0);
    CHECK_EQ(alarmas_sacar_vencida(&a, ~0ull, &s), 0);
    /* Cancelling with nothing armed is harmless. */
    CHECK_EQ(alarmas_armar(&a, 1, 0, 100), 0);
    CHECK_EQ(alarmas_proxima(&a, &v), 0);
}

static void instante_pasado(void)
{
    uint64_t v = 0;

    alarmas_init(&a);
    CHECK_EQ(alarmas_armar(&a, 2, 500, 100), 0);
    /* An instant already reached (also equal to now) signals at once, is not
     * stored and replaces the alarm in force. */
    CHECK_EQ(alarmas_armar(&a, 2, 100, 100), 1);
    CHECK_EQ(alarmas_proxima(&a, &v), 0);
    CHECK_EQ(alarmas_armar(&a, 2, 1, 100), 1);
    CHECK_EQ(alarmas_proxima(&a, &v), 0);
}

static void una_ranura_por_servidor(void)
{
    uint64_t v = 0;
    uint32_t s = 99;

    alarmas_init(&a);
    CHECK_EQ(alarmas_armar(&a, 1, 300, 0), 0);
    CHECK_EQ(alarmas_armar(&a, 5, 200, 0), 0);
    CHECK_EQ(alarmas_armar(&a, 9, 200, 0), 0);
    /* Replacing the alarm of one server does not touch another's. */
    CHECK_EQ(alarmas_armar(&a, 1, 100, 0), 0);
    CHECK_EQ(alarmas_proxima(&a, &v), 1);
    CHECK_EQ(v, 100);
    CHECK_EQ(alarmas_sacar_vencida(&a, 250, &s), 1);
    CHECK_EQ(s, 1);
    /* Equal instants: the lowest server id first. */
    CHECK_EQ(alarmas_sacar_vencida(&a, 250, &s), 1);
    CHECK_EQ(s, 5);
    CHECK_EQ(alarmas_sacar_vencida(&a, 250, &s), 1);
    CHECK_EQ(s, 9);
    CHECK_EQ(alarmas_sacar_vencida(&a, 250, &s), 0);
    /* A server without a slot. */
    CHECK_EQ(alarmas_armar(&a, ALARMAS_MAX, 300, 0), -1);
    CHECK_EQ(alarmas_proxima(&a, &v), 0);
}

static uint64_t semilla = 12345;

static uint32_t azar(uint32_t n)
{
    semilla = semilla * 6364136223846793005ull + 1442695040888963407ull;
    return (uint32_t)(semilla >> 33) % n;
}

/*
 * Random sequences of arm, cancel, replace, advance and expire against a
 * reference model (the instant in force per server, 0 = none). After every
 * step: proxima is the minimum of the model; every alarm taken out was due
 * and was in force in the model; and each arming signals at most once (a
 * server whose slot expired has no alarm until it arms again).
 */
static void propiedad(void)
{
    unsigned seq, paso;

    for (seq = 0; seq < 20000; seq++) {
        uint64_t modelo[ALARMAS_MAX] = { 0 }, ahora = 1000, v, minimo;
        unsigned i, hay;

        alarmas_init(&a);
        for (paso = 0; paso < 40; paso++) {
            uint32_t s = azar(ALARMAS_MAX), sale;

            switch (azar(4)) {
            case 0: {   /* arm at an instant before, at or after now */
                uint64_t t = ahora - 20 + azar(80);
                int r = alarmas_armar(&a, s, t, ahora);

                CHECK_EQ(r, t <= ahora ? 1 : 0);
                modelo[s] = t <= ahora ? 0 : t;
                break;
            }
            case 1:     /* cancel */
                CHECK_EQ(alarmas_armar(&a, s, 0, ahora), 0);
                modelo[s] = 0;
                break;
            case 2:     /* time passes */
                ahora += azar(50);
                break;
            default:    /* expire everything due */
                while (alarmas_sacar_vencida(&a, ahora, &sale)) {
                    if (sale >= ALARMAS_MAX) {
                        CHECK(0);   /* a slot that does not exist */
                        break;
                    }
                    CHECK(modelo[sale] != 0 && modelo[sale] <= ahora);
                    modelo[sale] = 0;
                }
                for (i = 0; i < ALARMAS_MAX; i++)
                    CHECK(modelo[i] == 0 || modelo[i] > ahora);
                break;
            }
            minimo = 0;
            hay = 0;
            for (i = 0; i < ALARMAS_MAX; i++) {
                if (modelo[i] != 0 && (!hay || modelo[i] < minimo)) {
                    minimo = modelo[i];
                    hay = 1;
                }
            }
            CHECK_EQ(alarmas_proxima(&a, &v), hay);
            if (hay)
                CHECK_EQ(v, minimo);
        }
    }
}

int main(void)
{
    PRUEBA(reemplazo);
    PRUEBA(cancelacion);
    PRUEBA(instante_pasado);
    PRUEBA(una_ranura_por_servidor);
    PRUEBA(propiedad);
    return PRUEBA_FIN();
}
