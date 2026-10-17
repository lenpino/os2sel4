/*
 * OS/2 test task, B only (Spec S3, R8). The threads have a vCPU, but they do
 * not run seL4_VMEnter. Thread 2 pings memory and blocks; thread 1 pings,
 * waits until memory has seen thread 2 and writes to address 0.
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
