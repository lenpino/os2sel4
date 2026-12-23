/*
 * Native client of the image h10dn (Spec H10, H10d, d2, part 1c;
 * test/h10dn/README.md). Thread 1 waits in console, pipes and time while the
 * personality h10dnper, at each break key, calls interrupt.raise or
 * interrupt.clear on it. Every case writes on COM2 its marker
 * «H10DN <case> wait=1» before the call, when the case needs a key, and then
 * «H10DN <case> st=<status> n=<n> bytes="<hex>"» with neutral statuses
 * (os_status_name). First line «H10DN inicio», last «H10DN fin»; then
 * thread 1 faults at H9CN_DIR_FALLO, which the personality waits for.
 *
 * Thread 2 exists only from step 5: the personality starts it, and it writes
 * one byte to the pipe that thread 1 reads in p5.
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_io_client.h"
#include "gen_objects_client.h"
#include "gen_time_client.h"
#include "gen_vm_client.h"
#include "h10dn.h"
#include "kal42_boot.h"
#include "objclient.h"

#define FILLER 0xEEu
#define ONE_MS 1000000ull

static const char hex[] = "0123456789ABCDEF";
static struct objclient_ent routes[GEN_MAX_HANDLES];
static uint32_t pipe_r, pipe_w;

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

static void marker(const char *id)
{
    kal42_puts("H10DN ");
    kal42_puts(id);
    kal42_puts(" wait=1\n");
}

static void result(const char *id, enum os_status st, const uint8_t *b, uint32_t n)
{
    kal42_puts("H10DN ");
    kal42_puts(id);
    kal42_puts(" st=");
    kal42_puts(os_status_name(st));
    kal42_puts(" n=");
    kal42_put_dec(n);
    kal42_puts(" bytes=");
    put_bytes(b, b ? n : 0);
    kal42_puts("\n");
}

/* A read of handle h into a buffer of cb bytes, with its marker first if key. */
static void read_case(const char *id, uint32_t h, uint32_t cb, int key)
{
    uint8_t *buf = (uint8_t *)H9CN_BUF;
    os_size_t n = os_size(0);
    enum os_status st;
    uint32_t i, got;

    for (i = 0; i < cb + 16u; i++)
        buf[i] = FILLER;
    if (key)
        marker(id);
    st = gen_io_read(h, buf, cb, &n);
    got = (uint32_t)os_size_v(n);
    result(id, st, buf, got <= cb ? got : 0);
}

static void wait_case(const char *id, uint64_t ms, int key)
{
    if (key)
        marker(id);
    result(id, gen_time_wait_for(os_duration(ms * ONE_MS)), 0, 0);
}

/* Thread 2 (step 5): one byte to the pipe. It writes nothing on COM2 unless
 * the write fails, so that its line cannot cut a line of thread 1. */
void kal42_thread_main(uint32_t tid)
{
    static const uint8_t x = 'x';
    os_size_t w = os_size(0);
    enum os_status st;

    if (tid != H10DN_WRITER_TID)
        return;
    st = gen_io_write(pipe_w, &x, 1, &w);
    if (st != OS_OK || os_size_v(w) != 1) {
        kal42_puts("H10DN FALLA writer ");
        kal42_put_hex(st);
        kal42_puts("\n");
    }
}

int main(void)
{
    os_vaddr_t base = os_vaddr(0);
    os_handle_t hr = os_handle(0), hw = os_handle(0);
    enum os_status st;

    objclient_init(routes, GEN_MAX_HANDLES, gen_objects_query);
    st = gen_vm_reserve(os_vaddr(H9CN_BUF), os_size(H9CN_BUF_TAM), os_size(0x1000), H9CN_PROT_RW,
                        H9CN_EXACT | H9CN_COMMIT, &base);
    if (st == OS_OK)
        st = gen_objects_create_pair(GEN_SERVER_PIPES, os_size(H10DN_PIPE_SIZE), 0, 0, &hr, &hw);
    if (st != OS_OK) {
        kal42_puts("H10DN FALLA preparar ");
        kal42_put_hex(st);
        kal42_puts("\n");
    } else {
        pipe_r = os_handle_index(hr);
        pipe_w = os_handle_index(hw);
        kal42_puts("H10DN inicio\n");
        read_case("p1.console", H10DN_HANDLE_CONSOLE, 128, 1);   /* key 1: raise in console */
        read_case("p2.pipes", pipe_r, 16, 1);                    /* key 2: raise in pipes */
        wait_case("p3.time", 30000, 1);                          /* key 3: raise in time */
        read_case("p4.console", H10DN_HANDLE_CONSOLE, 128, 1);   /* key 4: clear in time; then ok Enter */
        wait_case("p4.time", 10, 0);                             /* no key: it must finish */
        read_case("p5.pipes", pipe_r, 16, 1);                    /* key 5: the writer gives one byte */
        read_case("p6.console", H10DN_HANDLE_CONSOLE, 128, 1);   /* Ctrl+C Enter, without subscriber */
        kal42_puts("H10DN fin\n");
    }
    *(volatile uint32_t *)H9CN_DIR_FALLO = 0;   /* ends the client: the fault the personality waits for */
    return 0;
}
