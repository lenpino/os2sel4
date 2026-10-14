/* La tabla de constantes del mapa real se genera aunque esté vacía (Spec S2, R6). */

#include "gen_constants.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

static void tabla_real(void)
{
    uint32_t v = 0xEEu;

    CHECK_EQ(gen_constants[0].dll, 0);  /* sin entradas const en api/ */
    CHECK_EQ(gen_constant_lookup(1, 419, &v), 0);
    CHECK_EQ(v, 0xEEu);
    CHECK_EQ(gen_dll_id("DOSCALLS", 8), 1);
    CHECK_EQ(gen_dll_id("NLS", 3), 2);
}

int main(void)
{
    PRUEBA(tabla_real);
    return PRUEBA_FIN();
}
