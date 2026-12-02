/*
 * Tests with the example map of test/host/ejemplo/ (Spec S2, R6 and R7;
 * amendment S8): constant table and on_bad_pointer = "exception".
 */

#include <string.h>

#include "falso_guest.h"
#include "falso_objclient.h"
#include "falso_transporte.h"
#include "gen_constants.h"
#include "gen_dispatch.h"
#include "gen_errors.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

#define EJEMPLO 9u
#define ARGS 0x00100000u
#define SALIDA 0x00200000u

static int n_excepciones;
static uint32_t dir_excepcion;

void gen_log_unknown(uint32_t id_dll, uint32_t ordinal)
{
    (void)id_dll;
    (void)ordinal;
}

/* Local action monitor.yield (Spec ST); this map does not use it. */
void gen_monitor_yield(void)
{
}

bool gen_monitor_tick_deadline(uint32_t msec, gen_word_t *out)
{
    (void)msec;
    (void)out;
    return false;
}

bool gen_monitor_sem_deadline(uint32_t ms, gen_word_t *out)
{
    (void)ms;
    (void)out;
    return false;
}

void gen_log_late_fault(uint32_t id_dll, uint32_t ordinal)
{
    (void)id_dll;
    (void)ordinal;
}

uint32_t gen_raise_exception(uint32_t id_dll, uint32_t ordinal, uint32_t addr, uint32_t escribe, uint32_t selofs)
{
    (void)escribe;
    (void)selofs;
    if (id_dll == EJEMPLO && ordinal == 2)
        n_excepciones++;
    dir_excepcion = addr;
    return 0xDEADu;
}

uint32_t gen_internal_error(uint32_t id_dll, uint32_t ordinal, uint32_t status)
{
    (void)id_dll;
    (void)ordinal;
    (void)status;
    return 0xBEEFu;
}

static void constante(void)
{
    uint32_t v = 0;

    CHECK_EQ(gen_dll_id("EJEMPLO", 7), EJEMPLO);
    CHECK_EQ(gen_dll_id("EJEMPL", 6), 0);
    CHECK_EQ(gen_constant_lookup(EJEMPLO, 1, &v), 1);
    CHECK_EQ(v, 0x12345678u);
    /* A remote one is not in the table. */
    CHECK_EQ(gen_constant_lookup(EJEMPLO, 2, &v), 0);
}

static void excepcion(void)
{
    const uint32_t args[3] = { 5, 0, SALIDA };

    fg_reiniciar();
    ft_reiniciar();
    fo_reiniciar();
    fo_instalar(5, GEN_SERVER_CONSOLE, 1);
    fg_mapear(ARGS, 0x1000, 0);
    fg_mapear(SALIDA, 0x1000, 1);
    memcpy(fg_ptr(ARGS), args, sizeof args);
    n_excepciones = 0;
    CHECK_EQ(gen_dispatch(NULL, (EJEMPLO << 16) | 2, ARGS), 0xDEADu);
    CHECK_EQ(n_excepciones, 1);
    CHECK_EQ(dir_excepcion, 0);
    CHECK_EQ(ft_n, 0);
}

int main(void)
{
    PRUEBA(constante);
    PRUEBA(excepcion);
    return PRUEBA_FIN();
}
