/*
 * Native client of the measurement image h9cm (Spec SC, section 6, 2): the
 * requests of section 2.2 of the spec, in the order of
 * test/files/test_fat16_sectors.c, through objects.open, io.write, io.read and
 * files.list. It does not check contents: the host test does, and
 * scripts/test-h9cm.sh passes the host checker over the image written.
 *
 * Every phase makes requests of one operation only and prints one line on COM2,
 * after its last request:
 *   H9CM <id> op=<open|write|read|list> llamadas=<n> muestras=<n> ciclos=<n>
 * llamadas are the calls of the client; muestras, the requests that files
 * receives (a write of more than one chunk makes several), so that
 * scripts/h9cm.py assigns to each phase its lines «files: medida»; ciclos, the
 * TSC cycles from the first call to the last answer. A call that fails or
 * is short prints «H9CM FALLA <id> estado=<status> n=<n>» and the client stops.
 * At the end it faults at H9CN_DIR_FALLO, which the personality waits for.
 */

#include <sel4/sel4.h>

#include "clock.h"
#include "gen_cspace.h"
#include "gen_files_client.h"
#include "gen_io_client.h"
#include "gen_objects_client.h"
#include "gen_objref_const.h"
#include "h9cn.h"
#include "kal42_boot.h"
#include "objclient.h"

#define CHUNK GEN_WINDOW_BYTES
#define RW (GEN_OBJREF_MODE_READ | GEN_OBJREF_MODE_WRITE)
#define LARGE_FILE 160041u   /* the size of WDUMP.EXE (H10a, report, section 6) */
#define SMALL_FILE 3037u     /* the size of H10AX.EXE */
#define PIECE 440u           /* the reads of the loader (files.read) */
#define NEW_FILES 200u

static uint8_t data[65536];

/* The phase in progress. */
static uint32_t calls, samples;
static uint64_t t0;

static void end_client(void) __attribute__((noreturn));
static void end_client(void)
{
    *(volatile uint32_t *)H9CN_DIR_FALLO = 0;
    __builtin_trap();   /* not reached: the thread is not resumed after the fault */
}

static void number(const char *field, uint64_t v)
{
    kal42_puts(" ");
    kal42_puts(field);
    kal42_puts("=");
    kal42_put_dec(v);
}

static void require(const char *id, enum os_status st, uint64_t n, uint64_t expected)
{
    if (st == OS_OK && n == expected)
        return;
    kal42_puts("H9CM FALLA ");
    kal42_puts(id);
    kal42_puts(" estado=");
    kal42_puts(os_status_name(st));
    number("n", n);
    kal42_puts("\n");
    end_client();
}

static void begin(void)
{
    calls = samples = 0;
    t0 = clock_arch_counter();
}

static void finish(const char *id, const char *op)
{
    uint64_t cycles = clock_arch_counter() - t0;

    kal42_puts("H9CM ");
    kal42_puts(id);
    kal42_puts(" op=");
    kal42_puts(op);
    number("llamadas", calls);
    number("muestras", samples);
    number("ciclos", cycles);
    kal42_puts("\n");
}

static os_handle_t open_call(const char *id, const char *path, uint32_t disposition)
{
    os_handle_t h = os_handle(0);
    uint32_t n = 0, action = 0;

    while (path[n])
        n++;
    require(id, gen_objects_open(GEN_SERVER_FILES, disposition, RW, os_size(0), 0, 0, path, n, &h, &action), 0, 0);
    calls++;
    samples++;
    return h;
}

static os_handle_t open_phase(const char *id, const char *path, uint32_t disposition)
{
    os_handle_t h;

    begin();
    h = open_call(id, path, disposition);
    finish(id, "open");
    return h;
}

static void close_call(const char *id, os_handle_t h)
{
    require(id, gen_objects_close(h), 0, 0);
}

static void write_call(const char *id, os_handle_t h, uint32_t n)
{
    os_size_t done = os_size(0);
    enum os_status st = gen_io_write(os_handle_index(h), data, n, &done);

    require(id, st, os_size_v(done), n);
    calls++;
    samples += (n + CHUNK - 1) / CHUNK;
}

/* times calls of n bytes each. */
static void write_phase(const char *id, os_handle_t h, uint32_t n, uint32_t times)
{
    begin();
    while (times-- > 0)
        write_call(id, h, n);
    finish(id, "write");
}

/* The whole file of size bytes, by PIECE; the last read is short. */
static void read_phase(const char *id, os_handle_t h, uint32_t size)
{
    uint64_t sum = 0, n;

    begin();
    do {
        os_size_t done = os_size(0);

        require(id, gen_io_read(os_handle_index(h), data, PIECE, &done), 0, 0);
        n = os_size_v(done);
        sum += n;
        calls++;
        samples++;
    } while (n == PIECE);
    finish(id, "read");
    require(id, OS_OK, sum, size);
}

/* files.list of the root until its end, which is one more request. */
static void list_phase(const char *id)
{
    static const char dir[] = "/disk";
    uint32_t cursor = 0, end = 0;

    begin();
    while (!end) {
        uint32_t next = 0, attr, valid, len;
        uint64_t size, allocated, written;
        char name[64];

        require(id, gen_files_list(GEN_SERVER_FILES, os_procid(0), 0, cursor, dir, sizeof dir - 1, &next, &end, &attr, &size,
                                   &allocated, &valid, &written, name, sizeof name, &len), 0, 0);
        cursor = next;
        calls++;
        samples++;
    }
    finish(id, "list");
}

/* « /disk/F<i>.DAT », i < 1000. */
static void new_name(char *path, uint32_t i)
{
    static const char prefix[] = "/disk/F", suffix[] = ".DAT";
    uint32_t k, n = 0;

    for (k = 0; prefix[k]; k++)
        path[n++] = prefix[k];
    if (i >= 100)
        path[n++] = (char)('0' + i / 100);
    if (i >= 10)
        path[n++] = (char)('0' + i / 10 % 10);
    path[n++] = (char)('0' + i % 10);
    for (k = 0; suffix[k]; k++)
        path[n++] = suffix[k];
    path[n] = 0;
}

static void create_phase(const char *id)
{
    os_handle_t h;
    char path[24];
    uint32_t i;

    begin();
    for (i = 0; i < NEW_FILES; i++) {
        new_name(path, i);
        h = open_call(id, path, GEN_OBJREF_OPEN_CREATE);
        close_call(id, h);
    }
    finish(id, "open");
}

int main(void)
{
    static struct objclient_ent routes[GEN_MAX_HANDLES];
    os_handle_t h;
    uint32_t i;

    objclient_init(routes, GEN_MAX_HANDLES, gen_objects_query);
    for (i = 0; i < sizeof data; i++)
        data[i] = (uint8_t)(i % 251u + 1u);
    kal42_puts("H9CM inicio\n");
    h = open_phase("crea", "/disk/W.DAT", GEN_OBJREF_OPEN_CREATE);
    write_phase("escribe512.primera", h, 512, 1);
    write_phase("escribe512.dentro", h, 512, 1);
    write_phase("prep.completa", h, 1024, 1);   /* the cluster is full: call 0 of the sequence takes one */
    write_phase("escribe512.secuencia", h, 512, 120);
    write_phase("escribe65536", h, 65536, 1);
    close_call("cierra", h);

    h = open_phase("prep.crea_grande", "/disk/L.EXE", GEN_OBJREF_OPEN_CREATE);
    write_phase("prep.escribe_grande", h, 65536, 2);
    write_phase("prep.escribe_grande_resto", h, LARGE_FILE - 2u * 65536u, 1);
    close_call("cierra", h);
    h = open_phase("prep.crea_pequeno", "/disk/S.EXE", GEN_OBJREF_OPEN_CREATE);
    write_phase("prep.escribe_pequeno", h, SMALL_FILE, 1);
    close_call("cierra", h);

    h = open_phase("abre", "/disk/L.EXE", GEN_OBJREF_OPEN_EXISTING);
    read_phase("lee160041", h, LARGE_FILE);
    close_call("cierra", h);
    h = open_phase("prep.abre_pequeno", "/disk/S.EXE", GEN_OBJREF_OPEN_EXISTING);
    read_phase("lee3037", h, SMALL_FILE);
    close_call("cierra", h);

    create_phase("crea200");
    list_phase("lista");
    kal42_puts("H9CM fin\n");
    end_client();
}
