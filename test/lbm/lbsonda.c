/*
 * The probe of the image lbm (Spec SB, 3.2 and 3.3): one short operation at
 * every start of a fixed schedule, 20 ms apart. Each operation keeps the
 * number of its start and the counter before and after it. If one ends
 * late, the starts that it covered are skipped here, and the host script counts
 * each one with its own delay. The operation, chosen by the configuration:
 *   s  the wait of time itself (G1)
 *   t  one byte through a pipe of its own, there and back (G1)
 *   r  a read of 512 bytes of a file of ram (G2a)
 *   d  open and close of a file of the root of disk, already in the cache (G2b)
 *   q  io.query of a file of ram, which touches no volume (cost of IPC)
 *   n  none: the probe only waits for its end (G4, the counter alone)
 *   LB P <start> <before> <after>, in hexadecimal; and one line with the base.
 */

#include "gen_io_client.h"
#include "lb.h"
#include "objclient.h"

#define PERIOD_NS (20ull * LB_MS)
#define RECORDS 32768u
#define RAM_BYTES 16384u
#define PIECE 512u
#define RW (GEN_OBJREF_MODE_READ | GEN_OBJREF_MODE_WRITE)
#define CHECK 50u    /* starts between two looks at the signal stop: 1 s */

static struct {
    uint32_t start;
    uint64_t before, after;
} records[RECORDS];
static uint32_t n_records, lost;
static uint8_t data[RAM_BYTES];
static os_handle_t file, pipe_r, pipe_w;
static uint32_t position;

static void require(const char *step, enum os_status st, uint64_t n, uint64_t expected)
{
    if (st != OS_OK)
        lb_fail("sonda", step, st);
    if (n != expected)
        lb_fail("sonda", step, n);
}

static void prepare(char probe)
{
    os_size_t n = os_size(0);

    if (probe == 't')
        require("pipe", gen_objects_create_pair(GEN_SERVER_PIPES, os_size(512), 0, 0, &pipe_r, &pipe_w), 0, 0);
    if (probe == 'r' || probe == 'q') {
        os_offset_t pos = os_offset(0);
        enum os_status st;

        file = lb_open("sonda", "/ram/PS.DAT", GEN_OBJREF_OPEN_CREATE, RW);
        st = gen_io_write(os_handle_index(file), data, sizeof data, &n);
        require("ram", st, os_size_v(n), sizeof data);
        require("ram seek", gen_io_seek(os_handle_index(file), os_offset(0), 0, &pos), 0, 0);
    }
}

static void operate(char probe)
{
    os_size_t n = os_size(0);
    uint32_t class = 0, flags = 0;
    uint8_t byte = 0x5A;
    enum os_status st;

    switch (probe) {
    case 't':
        st = gen_io_write(os_handle_index(pipe_w), &byte, 1, &n);
        require("pipe write", st, os_size_v(n), 1);
        st = gen_io_read(os_handle_index(pipe_r), &byte, 1, &n);
        require("pipe read", st, os_size_v(n), 1);
        break;
    case 'r':
        st = gen_io_read(os_handle_index(file), data, PIECE, &n);
        require("ram read", st, os_size_v(n), PIECE);
        break;
    case 'd':
        gen_objects_close(lb_open("sonda", LB_CONFIG, GEN_OBJREF_OPEN_EXISTING, GEN_OBJREF_MODE_READ));
        break;
    case 'q':
        require("query", gen_io_query(os_handle_index(file), &class, &flags), 0, 0);
        break;
    default:   /* s: the wait is the operation */
        break;
    }
}

/* Outside the stamps: the next read of ram starts again at 0. */
static void after(char probe)
{
    os_offset_t pos = os_offset(0);

    if (probe != 'r' || (position += PIECE) < RAM_BYTES)
        return;
    position = 0;
    require("ram seek", gen_io_seek(os_handle_index(file), os_offset(0), 0, &pos), 0, 0);
}

int main(void)
{
    static struct objclient_ent routes[GEN_MAX_HANDLES];
    struct lb_config c;
    uint64_t base_ns = 0, base = 0, closest = ~0ull, hz = lb_hz();
    uint32_t i = 1, checked = 0, k;

    objclient_init(routes, GEN_MAX_HANDLES, gen_objects_query);
    lb_config("sonda", &c);
    if (c.probe != 'n') {
        prepare(c.probe);
        /* The instant and the counter of the base, read together: the closest of 16 pairs. */
        for (k = 0; k < 16; k++) {
            uint64_t a = clock_arch_counter(), ns = lb_now_ns("sonda"), b = clock_arch_counter();

            if (b - a < closest) {
                closest = b - a;
                base_ns = ns;
                base = a + (b - a) / 2;
            }
        }
        for (;;) {
            uint64_t before, end_ns;

            if (i - checked >= CHECK) {
                checked = i;
                if (lb_signal(LB_HANDLE_STOP))
                    break;
            }
            before = clock_arch_counter();
            gen_time_wait_until(os_instant(base_ns + i * PERIOD_NS));
            if (c.probe != 's')
                before = clock_arch_counter();
            operate(c.probe);
            if (n_records < RECORDS) {
                records[n_records].start = i;
                records[n_records].before = before;
                records[n_records++].after = clock_arch_counter();
            } else {
                lost++;
            }
            after(c.probe);
            /* The next start not yet covered. */
            end_ns = lb_now_ns("sonda") - base_ns;
            k = (uint32_t)(end_ns / PERIOD_NS) + 1u;
            i = k > i ? k : i + 1u;
        }
    } else {
        base = clock_arch_counter();
        while (!lb_signal(LB_HANDLE_STOP))
            gen_time_wait_for(os_duration(1000u * LB_MS));
    }
    gen_objects_close(lb_open("sonda", LB_STOP_COUNTER, GEN_OBJREF_OPEN_CREATE, RW));
    lb_wait_print();
    kal42_puts("LB P inicio sonda=");
    {
        char s[2] = { c.probe, 0 };

        kal42_puts(s);
    }
    lb_dec("base", base);
    lb_dec("hz", hz);
    lb_dec("periodo_us", PERIOD_NS / 1000u);
    kal42_puts("\n");
    for (k = 0; k < n_records; k++) {
        uint64_t v[3] = { records[k].start, records[k].before, records[k].after };

        lb_line("LB P", v, 3);
    }
    kal42_puts("LB P fin");
    lb_dec("n", n_records);
    lb_dec("perdidos", lost);
    kal42_puts("\n");
    lb_end();
}
