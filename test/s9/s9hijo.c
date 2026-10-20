/* Native child of the S9 image (Spec S9, R5): ends with proc.exit(42). */

#include "gen_proc_client.h"
#include "os2sel4_boot.h"

int main(void)
{
    gen_proc_exit(42);
    os2sel4_halt();
}
