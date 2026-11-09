/*
 * Native client with a transfer window (Spec S11, R3 and R4; D-101): writes 64
 * KB and 1 MB to sink through its window; sink checks the sum of the bytes.
 * It links lib/transport-sel4/ventana_nativa.c, the window of its thread.
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_io_client.h"
#include "gen_objects_client.h"
#include "gen_vm_client.h"
#include "kal42_boot.h"
#include "objclient.h"
#include "s11n.h"

#define MAX_TAM 0x100000u

static void falla(const char *paso, uint64_t valor)
{
    kal42_puts("S11N FALLA ");
    kal42_puts(paso);
    kal42_puts(" ");
    kal42_put_hex(valor);
    kal42_puts("\n");
}

static int control(int64_t accion, uint64_t *valor)
{
    os_offset_t pos = os_offset(0);
    enum os_status st = gen_io_seek(S11N_HANDLE_SINK, os_offset(accion), 0, &pos);

    if (st != OS_OK) {
        falla("io.seek", st);
        return 0;
    }
    *valor = (uint64_t)os_offset_v(pos);
    return 1;
}

static int escribir(const char *nombre, const uint8_t *p, uint32_t tam)
{
    uint64_t obtenida = 0, v = 0, esperada = 0;
    os_size_t n = os_size(0);
    enum os_status st;
    uint32_t i;

    for (i = 0; i < tam; i++)
        esperada += p[i];
    if (!control(S11N_CTL_SUMA_SI, &v) || !control(S11N_CTL_RESET, &v))
        return 0;
    st = gen_io_write(S11N_HANDLE_SINK, p, tam, &n);
    if (st != OS_OK || os_size_v(n) != tam) {
        falla(nombre, st);
        return 0;
    }
    if (!control(S11N_CTL_SUMA, &obtenida))
        return 0;
    if (obtenida != esperada) {
        falla(nombre, obtenida);
        return 0;
    }
    kal42_puts("S11N nativo ");
    kal42_puts(nombre);
    kal42_puts(" OK\n");
    return 1;
}

static struct objclient_ent rutas[GEN_MAX_HANDLES];

int main(void)
{
    uint8_t *p = (uint8_t *)S11N_NATIVO;
    os_vaddr_t base = os_vaddr(0);
    enum os_status st;
    uint32_t i;

    objclient_init(rutas, GEN_MAX_HANDLES, gen_objects_query);
    st = gen_vm_reserve(os_vaddr(S11N_NATIVO), os_size(MAX_TAM), os_size(0x1000), S11N_PROT_RW,
                        S11N_EXACT | S11N_COMMIT, &base);
    if (st != OS_OK) {
        falla("vm.reserve", st);
        return 1;
    }
    for (i = 0; i < MAX_TAM; i++)
        p[i] = (uint8_t)(i * 7u + 3u);
    if (!escribir("64K", p, 0x10000u) || !escribir("1M", p, MAX_TAM))
        return 1;
    *(volatile uint32_t *)S11N_DIR_FALLO = 0;   /* ends the process: the fault s11ntest waits for */
    return 0;
}
