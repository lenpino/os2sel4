/*
 * Native child of the ST image (Spec ST, R4): waits 10 s with time.wait_for
 * and ends with proc.exit(status of the wait). sttest cancels the wait of one
 * (INTERRUPTED, 9) and has stsrv end another while it waits.
 */

#include "gen_proc_client.h"
#include "gen_time_client.h"
#include "os2sel4_boot.h"

#define ESPERA_NS 10000000000ull

int main(void)
{
    gen_proc_exit(gen_time_wait_for(os_duration(ESPERA_NS)));
    os2sel4_halt();
}
