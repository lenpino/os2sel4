/*
 * Native client without a memory space nor a transfer window (Spec S11, R4;
 * decisions of 9 November 2026): a write larger than GEN_MAX_BYTES gives
 * INVALID_ARGUMENT; one that fits in the message still works.
 */

#include "gen_cspace.h"
#include "gen_io_client.h"
#include "gen_objects_client.h"
#include "gen_transport.h"
#include "kal42_boot.h"
#include "objclient.h"
#include "s11n.h"

static uint8_t buf[GEN_MAX_BYTES + 1];

static void falla(const char *paso, uint64_t valor)
{
    kal42_puts("S11N FALLA ");
    kal42_puts(paso);
    kal42_puts(" ");
    kal42_put_hex(valor);
    kal42_puts("\n");
}

static struct objclient_ent rutas[GEN_MAX_HANDLES];

int main(void)
{
    os_size_t n = os_size(0);
    enum os_status st;

    objclient_init(rutas, GEN_MAX_HANDLES, gen_objects_query);
    st = gen_io_write(S11N_HANDLE_SINK, buf, GEN_MAX_BYTES + 1, &n);
    if (st != OS_INVALID_ARGUMENT) {
        falla("escritura grande sin ventana", st);
        return 1;
    }
    st = gen_io_write(S11N_HANDLE_SINK, buf, GEN_MAX_BYTES, &n);
    if (st != OS_OK || os_size_v(n) != GEN_MAX_BYTES) {
        falla("escritura en el mensaje", st);
        return 1;
    }
    kal42_puts("S11N sin espacio OK\n");
    *(volatile uint32_t *)S11N_DIR_FALLO = 0;   /* ends the process: the fault s11ntest waits for */
    return 0;
}
