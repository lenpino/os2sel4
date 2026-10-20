/* Native child of the S9 image (Spec S9, R5): ends with a fault (VMFault at 0). */

#include <stdint.h>

#include "os2sel4_boot.h"

int main(void)
{
    *(volatile uint32_t *)0 = 1;
    os2sel4_halt();
}
