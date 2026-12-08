/*
 * Native process of the PS/2 keyboard image (Spec H8, R4; D-309, D-316,
 * D-317). It writes «H8T listo» on COM2 and reads H8T_TECLAS keys with
 * text.key_read (wait), the keys that scripts/h8t_qemu.py sends with QMP
 * send-key. For each one it writes on COM2 «H8T tecla n=<i> caracter=<c>
 * unicode=<u> scan=<s> estado=<e> ext=<x>», the outputs of key_read from
 * which TEXT32 builds KBDKEYINFO (api/text32.toml); the driver compares them
 * with the values observed in ArcaOS. Then it calls text.key_stats (console
 * writes its counters, «consola ps2 …») and writes «H8T fin». «H8T FALLA
 * <step> <value>» if a call fails.
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_objects_client.h"
#include "gen_text_client.h"
#include "kal42_boot.h"
#include "objclient.h"
#include "h8t.h"

static struct objclient_ent rutas[GEN_MAX_HANDLES];
static int fallo;

static void falla(const char *paso, uint64_t valor)
{
    if (fallo)
        return;
    fallo = 1;
    kal42_puts("H8T FALLA ");
    kal42_puts(paso);
    kal42_puts(" ");
    kal42_put_hex(valor);
    kal42_puts("\n");
}

static void campo(const char *nombre, uint64_t v)
{
    kal42_puts(" ");
    kal42_puts(nombre);
    kal42_puts("=");
    kal42_put_hex(v);
}

int main(void)
{
    uint32_t i, x[7], k[7];

    objclient_init(rutas, GEN_MAX_HANDLES, gen_objects_query);
    kal42_puts("H8T listo\n");
    for (i = 0; i < H8T_TECLAS && !fallo; i++) {
        uint32_t st = gen_text_key_read(1, &x[0], &x[1], &x[2], &x[3], &x[4], &x[5], &x[6]);

        if (st != OS_OK || x[0] != 1) {
            falla("text.key_read", (uint64_t)st << 32 | x[0]);
            break;
        }
        kal42_puts("H8T tecla n=");
        kal42_put_dec(i);
        campo("caracter", x[1]);
        campo("unicode", x[2]);
        campo("scan", x[3]);
        campo("estado", x[4]);
        campo("ext", x[5]);
        kal42_puts("\n");
    }
    if (gen_text_key_stats(&k[0], &k[1], &k[2], &k[3], &k[4], &k[5], &k[6]) != OS_OK)
        falla("text.key_stats", 0);
    kal42_puts("H8T estadisticas bytes=");
    kal42_put_dec(k[0]);
    kal42_puts(" perdidas=");
    kal42_put_dec(k[3]);
    kal42_puts(" descartadas=");
    kal42_put_dec(k[4]);
    kal42_puts(" irq_vacias=");
    kal42_put_dec(k[5]);
    kal42_puts("\n");
    kal42_puts(fallo ? "H8T fin con falla\n" : "H8T fin\n");
    *(volatile uint32_t *)H8T_DIR_FALLO = 0;   /* ends the process: the fault h8ttest waits for */
    return 0;
}
