/*
 * Proceso nativo de prueba (Spec S3, R8): hace ping a memoria y consola y
 * escribe en la dirección 0.
 */

#include "gen_echo_con_client.h"
#include "gen_echo_mem_client.h"

int main(void)
{
    uint32_t e, k, p, t;

    gen_echo_mem_ping(1, &e, &k, &p, &t);
    gen_echo_con_ping(2, &e, &k, &p, &t);
    *(volatile uint32_t *)0 = 0;
    return 0;
}
