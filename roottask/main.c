/*
 * Root task de humo de S1 (R4).
 *
 * Imprime por seL4_DebugPutChar la línea «S1 OK <config>» con la versión del
 * kernel y el número de untypeds recibidos. En B corre además la sonda VT-x
 * (R5). Luego se suspende.
 */

#include <sel4/sel4.h>
#include <sel4runtime.h>

#include "debug.h"
#include "vtx_probe.h"

int main(void)
{
    seL4_BootInfo *bi = sel4runtime_bootinfo();
    seL4_Word untypeds = bi->untyped.end - bi->untyped.start;

    put_str("S1 OK " OS2SEL4_CONFIG " seL4=" OS2SEL4_KERNEL_VERSION " untypeds=");
    put_dec(untypeds);
    put_str("\n");

#ifdef CONFIG_VTX
    vtx_probe(bi);
#endif

    seL4_TCB_Suspend(seL4_CapInitThreadTCB);
    return 0;
}
