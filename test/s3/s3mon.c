/*
 * Tarea OS/2 de prueba, solo en B (Spec S3, R8). Los hilos tienen vCPU, pero
 * no ejecutan seL4_VMEnter. El hilo 2 hace ping a memoria y se bloquea; el
 * hilo 1 hace ping, espera a que memoria haya visto al hilo 2 y escribe en la
 * dirección 0.
 */

#include <sel4/sel4.h>

#include "gen_echo_mem_client.h"
#include "os2sel4_boot.h"

void os2sel4_thread_main(uint32_t tid)
{
    uint32_t e, k, p, t;

    (void)tid;
    gen_echo_mem_ping(2, &e, &k, &p, &t);
    os2sel4_halt();
}

int main(void)
{
    uint32_t e, k, p, t, visto = 0;

    gen_echo_mem_ping(1, &e, &k, &p, &t);
    while (gen_echo_mem_seen(os2sel4_boot()->pid, 2, &visto) == 0 && visto != 1)
        seL4_Yield();
    *(volatile uint32_t *)0 = 0;
    return 0;
}
