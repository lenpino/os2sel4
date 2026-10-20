/*
 * Native child of the S9 image (Spec S9, R5). Created with the priority of
 * its parent (s9test), it yields once so that the parent blocks in proc.wait
 * on it; then it asks s9srv to cancel that wait (proc.cancel, INTERRUPTED)
 * and ends with proc.exit(7).
 */

#include <sel4/sel4.h>

#include "gen_proc_client.h"
#include "gen_s9ctl_client.h"
#include "os2sel4_boot.h"

int main(void)
{
    uint32_t st = 0;

    seL4_Yield();
    if (gen_s9ctl_cancelar(&st) != 0 || st != OS_OK)
        os2sel4_puts("S9 FALLA s9ctl.cancelar\n");
    gen_proc_exit(7);
    os2sel4_halt();
}
