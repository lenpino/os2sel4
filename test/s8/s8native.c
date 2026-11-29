/*
 * Native process of the S8 image (Spec S8, «Imagen S8»; D-101): client of
 * objects, io and vm without the OS/2 facade. Walks steps 1 to 6 of the
 * spec, prints «S8 nativo OK» or «S8 nativo FALLA <paso> <valor>» on COM2
 * and ends with a deliberate fault (step 7), which s8test waits for.
 */

#include "gen_console_client.h"
#include "gen_cspace.h"
#include "gen_io_client.h"
#include "gen_objects_client.h"
#include "gen_vm_client.h"
#include "objclient.h"
#include "kal42_boot.h"
#include "s8.h"

static struct objclient_ent rutas[GEN_MAX_HANDLES];

static uint64_t fallo_valor;

/* Records the value explaining the failure and returns the step number. */
static int falla(int paso, uint64_t valor)
{
    fallo_valor = valor;
    return paso;
}

/* Returns 0 if everything matches, or the number of the first failing step. */
static int probar(void)
{
    static const char linea[] = "S8 nativo\n";
    os_handle_t h = os_handle(0);
    os_size_t n = os_size(0);
    os_offset_t pos = os_offset(0);
    os_vaddr_t base = os_vaddr(0);
    uint32_t owner = 0, rights = 0, attrs = 0, clase = 0, flags = 0, escritos = 0, i;
    enum os_status st;
    volatile uint64_t *p;

    /* 1. objects.query(1): console owner; io.write goes out on COM1. */
    if ((st = gen_objects_query(1, &h, &owner, &rights, &attrs)) != OS_OK || owner != GEN_SERVER_CONSOLE ||
        rights != (S8_WRITE | S8_QUERY) || os_handle_index(h) != 1)
        return falla(1, st);
    if ((st = gen_io_write(1, linea, sizeof linea - 1, &n)) != OS_OK || os_size_v(n) != sizeof linea - 1)
        return falla(1, st);
    /* 2. query, seek and flush. */
    if ((st = gen_io_query(1, &clase, &flags)) != OS_OK || clase != 2 || flags != 0x3)
        return falla(2, (uint64_t)st << 32 | clase);
    if ((st = gen_io_seek(1, os_offset(0), 0, &pos)) != OS_NOT_SUPPORTED)
        return falla(2, st);
    if ((st = gen_io_flush(1)) != OS_OK)
        return falla(2, st);
    /* 3. Index 7, no entry. */
    if ((st = gen_io_write(7, linea, 1, &n)) != OS_INVALID_HANDLE)
        return falla(3, st);
    /* 4. close(2) and then io.write(2). */
    if ((st = gen_objects_query(2, &h, &owner, &rights, &attrs)) != OS_OK || (st = gen_objects_close(h)) != OS_OK)
        return falla(4, st);
    if ((st = gen_io_write(2, linea, 1, &n)) != OS_INVALID_HANDLE)
        return falla(4, st);
    /* 5. Direct console.write: natives are still clients. */
    if ((st = gen_console_write("S8 nativo directo\n", 18, &escritos)) != OS_OK || escritos != 18)
        return falla(5, st);
    /* 6. vm: committed reservation in the native range, zeroed, writable. */
    if ((st = gen_vm_reserve(os_vaddr(S8_NATIVO), os_size(0x3000), os_size(0x1000), S8_PROT_R | S8_PROT_W,
                             S8_EXACT | S8_COMMIT, &base)) != OS_OK || os_vaddr_v(base) != S8_NATIVO)
        return falla(6, st);
    p = (volatile uint64_t *)S8_NATIVO;
    for (i = 0; i < 0x3000 / 8; i++) {
        if (p[i] != 0)
            return falla(6, i);
        p[i] = 0x5A5A0000u + i;
    }
    for (i = 0; i < 0x3000 / 8; i++) {
        if (p[i] != 0x5A5A0000u + i)
            return falla(6, i);
    }
    if ((st = gen_vm_release(base)) != OS_OK || (st = gen_vm_release(base)) != OS_INVALID_ADDRESS)
        return falla(6, st);
    if ((st = gen_vm_reserve(os_vaddr(0x10000), os_size(0x1000), os_size(0x1000), S8_PROT_R, S8_EXACT, &base)) !=
        OS_INVALID_ADDRESS)
        return falla(6, st);
    return 0;
}

int main(void)
{
    int paso;

    objclient_init(rutas, GEN_MAX_HANDLES, gen_objects_query);
    paso = probar();
    if (paso == 0) {
        kal42_puts("S8 nativo OK\n");
    } else {
        kal42_puts("S8 nativo FALLA ");
        kal42_put_dec((uint64_t)paso);
        kal42_puts(" ");
        kal42_put_hex(fallo_valor);
        kal42_puts("\n");
    }
    /* 7. Deliberate fault: the root task notifies s8test. */
    *(volatile uint32_t *)0 = 0;
    return 0;
}
