/*
 * Native reader of the image h10cn (Spec H10, H10c, criterion 4; D-347, 9;
 * D-101): reads lines of the console with io.read of the generated native
 * client, without the facade, by the message (a buffer up to the threshold of
 * D-222) and by the transfer window (a larger buffer). The keys come from the
 * test (scripts/h10cn.py). Every case writes on COM2 its marker
 * «H10CN <case> cb=<n>» before the read and then
 * «H10CN <case> st=<status> n=<n> bytes="<hex>"», with neutral statuses
 * (os_status_name). The cases without keys read what is left of the line
 * before. First line «H10CN inicio», last «H10CN fin»; then the client
 * faults at H9CN_DIR_FALLO, which the personality h10cnper (test/h9cn/
 * h9cnper.c, with the READ right) waits for.
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_io_client.h"
#include "gen_objects_client.h"
#include "gen_vm_client.h"
#include "h9cn.h"
#include "kal42_boot.h"
#include "objclient.h"

#define FILLER 0xEEu
#define WINDOW_CASE 2000u   /* above the threshold: by the window */

static const char hex[] = "0123456789ABCDEF";
static struct objclient_ent routes[GEN_MAX_HANDLES];

static void put_bytes(const uint8_t *b, uint32_t n)
{
    char t[4];
    uint32_t i;

    kal42_puts("\"");
    for (i = 0; i < n; i++) {
        t[0] = hex[b[i] >> 4];
        t[1] = hex[b[i] & 0xFu];
        t[2] = i + 1 < n ? ' ' : 0;
        t[3] = 0;
        kal42_puts(t);
    }
    kal42_puts("\"");
}

static void read_case(const char *id, uint32_t cb)
{
    uint8_t *buf = (uint8_t *)H9CN_BUF;
    os_size_t n = os_size(0xEEEEEEEEu);
    enum os_status st;
    uint32_t i, got;

    for (i = 0; i < cb + 16u && i < H9CN_BUF_TAM; i++)
        buf[i] = FILLER;
    kal42_puts("H10CN ");
    kal42_puts(id);
    kal42_puts(" cb=");
    kal42_put_dec(cb);
    kal42_puts("\n");
    st = gen_io_read(H9CN_HANDLE_CONSOLA, buf, cb, &n);
    got = (uint32_t)os_size_v(n);
    kal42_puts("H10CN ");
    kal42_puts(id);
    kal42_puts(" st=");
    kal42_puts(os_status_name(st));
    kal42_puts(" n=");
    kal42_put_dec(got);
    kal42_puts(" bytes=");
    put_bytes(buf, got <= cb ? got : 0);
    kal42_puts(" after=");
    kal42_put_hex(got < H9CN_BUF_TAM ? buf[got] : 0);
    kal42_puts("\n");
}

int main(void)
{
    os_vaddr_t base = os_vaddr(0);
    enum os_status st;

    objclient_init(routes, GEN_MAX_HANDLES, gen_objects_query);
    st = gen_vm_reserve(os_vaddr(H9CN_BUF), os_size(H9CN_BUF_TAM), os_size(0x1000), H9CN_PROT_RW,
                        H9CN_EXACT | H9CN_COMMIT, &base);
    if (st != OS_OK) {
        kal42_puts("H10CN FALLA vm.reserve ");
        kal42_put_hex(st);
        kal42_puts("\n");
    } else {
        kal42_puts("H10CN inicio\n");
        read_case("n1.message", 128);          /* keys: abc Enter */
        read_case("n2.window", WINDOW_CASE);   /* keys: 300 times x, Enter */
        read_case("n3.short", 3);              /* keys: abcdefgh Enter */
        read_case("n3.next", 128);             /* no keys */
        read_case("n4.zero", 0);               /* keys: z Enter */
        read_case("n4.next", WINDOW_CASE);     /* no keys */
        read_case("n5.ctrlz", 128);            /* keys: abc Ctrl+Z def Enter */
        read_case("n6.limit", WINDOW_CASE);    /* keys: 438 times a, Enter */
        kal42_puts("H10CN fin\n");
    }
    *(volatile uint32_t *)H9CN_DIR_FALLO = 0;   /* ends the client: the fault the personality waits for */
    return 0;
}
