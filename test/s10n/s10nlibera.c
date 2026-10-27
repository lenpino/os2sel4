/*
 * Native process of the S10N image (Spec S10, R1; D-107): commits one page
 * with vm, writes and reads it, releases it with vm.release and reads the
 * same address again. The second read must fault (s10ntest waits for the
 * VMFault at that address): the native path, where unmapping in the host
 * VSpace (unmapPage) flushes the host TLB, with no sentinel (D-212 is for
 * guest spaces only). «S10N libera FALLA <paso> <valor>» if a step fails
 * before it and «S10N libera despues» if the read completes.
 */

#include "gen_vm_client.h"
#include "kal42_boot.h"
#include "s10n.h"

static void falla(const char *paso, uint64_t valor)
{
    kal42_puts("S10N libera FALLA ");
    kal42_puts(paso);
    kal42_puts(" ");
    kal42_put_hex(valor);
    kal42_puts("\n");
}

int main(void)
{
    volatile uint64_t *p = (volatile uint64_t *)S10N_NATIVO;
    os_vaddr_t base = os_vaddr(0);
    enum os_status st;
    uint64_t v;

    if ((st = gen_vm_reserve(os_vaddr(S10N_NATIVO), os_size(0x1000), os_size(0x1000), S10N_PROT_R | S10N_PROT_W,
                             S10N_EXACT | S10N_COMMIT, &base)) != OS_OK) {
        falla("vm.reserve", st);
        return 1;
    }
    p[0] = 0x5A5A5A5Au;
    if ((v = p[0]) != 0x5A5A5A5Au) {
        falla("lectura", v);
        return 1;
    }
    if ((st = gen_vm_release(base)) != OS_OK) {
        falla("vm.release", st);
        return 1;
    }
    v = p[0];   /* must fault: the page was released */
    kal42_puts("S10N libera despues ");
    kal42_put_hex(v);
    kal42_puts("\n");
    return 1;
}
