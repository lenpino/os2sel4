/*
 * The load of the image lbm (Spec SB, 3.2): an idle time, one growing write
 * apart (the scan of the FAT after the mount), the writes of 65 536 bytes in new
 * files of 1 MB, and the reads of 16 384 bytes of a file of 4 MB from start to
 * end. Each call keeps its two readings of the counter; they are written when
 * the probe and the counter have ended.
 *   LB L <operation> <bytes> <start> <end>, in hexadecimal; the operation is the
 *   code of its letter: i idle, o open, p first write, w write, c close,
 *   k seek, r read.
 */

#include "gen_io_client.h"
#include "lb.h"
#include "objclient.h"

#define WRITE_BYTES 65536u
#define READ_BYTES 16384u
#define FILE_WRITES 16u     /* 1 MB */
#define FILE_READS 256u     /* 4 MB: R4MB.DAT, of the host script */
#define RECORDS 2048u
#define RW (GEN_OBJREF_MODE_READ | GEN_OBJREF_MODE_WRITE)

static struct {
    uint64_t op, bytes, start, end;
} records[RECORDS];
static uint32_t n_records, lost;
static uint8_t data[WRITE_BYTES];

static void record(char op, uint64_t bytes, uint64_t start)
{
    uint64_t end = clock_arch_counter();

    if (n_records == RECORDS) {
        lost++;
        return;
    }
    records[n_records].op = (uint8_t)op;
    records[n_records].bytes = bytes;
    records[n_records].start = start;
    records[n_records++].end = end;
}

static os_handle_t open_file(const char *path, uint32_t disposition, uint32_t mode)
{
    uint64_t t = clock_arch_counter();
    os_handle_t h = lb_open("carga", path, disposition, mode);

    record('o', 0, t);
    return h;
}

static void close_file(os_handle_t h)
{
    uint64_t t = clock_arch_counter();
    enum os_status st = gen_objects_close(h);

    record('c', 0, t);
    if (st != OS_OK)
        lb_fail("carga", "close", st);
}

static void write_call(os_handle_t h, char op)
{
    os_size_t n = os_size(0);
    uint64_t t = clock_arch_counter();
    enum os_status st = gen_io_write(os_handle_index(h), data, sizeof data, &n);

    record(op, sizeof data, t);
    if (st != OS_OK || os_size_v(n) != sizeof data)
        lb_fail("carga", "write", st);
}

static void read_call(os_handle_t h)
{
    os_size_t n = os_size(0);
    uint64_t t = clock_arch_counter();
    enum os_status st = gen_io_read(os_handle_index(h), data, READ_BYTES, &n);

    record('r', READ_BYTES, t);
    if (st != OS_OK || os_size_v(n) != READ_BYTES)
        lb_fail("carga", "read", st);
}

static void idle(uint64_t ms)
{
    uint64_t t = clock_arch_counter();

    gen_time_wait_for(os_duration(ms * LB_MS));
    record('i', 0, t);
}

int main(void)
{
    static struct objclient_ent routes[GEN_MAX_HANDLES];
    static char path[] = "/disk/W00.DAT";
    struct lb_config c;
    os_handle_t h;
    uint32_t i;

    objclient_init(routes, GEN_MAX_HANDLES, gen_objects_query);
    for (i = 0; i < sizeof data; i++)
        data[i] = (uint8_t)(i % 251u + 1u);
    lb_config("carga", &c);
    idle(c.idle_s * 1000ull);

    h = open_file("/disk/P.DAT", GEN_OBJREF_OPEN_CREATE, RW);
    write_call(h, 'p');
    close_file(h);
    idle(1000);
    for (i = 0; i < c.writes; i++) {
        if (i % FILE_WRITES == 0) {
            if (i != 0)
                close_file(h);
            path[7] = (char)('0' + i / FILE_WRITES / 10u % 10u);
            path[8] = (char)('0' + i / FILE_WRITES % 10u);
            h = open_file(path, GEN_OBJREF_OPEN_CREATE, RW);
        }
        write_call(h, 'w');
    }
    if (c.writes != 0)
        close_file(h);
    idle(1000);

    h = open_file("/disk/R4MB.DAT", GEN_OBJREF_OPEN_EXISTING, GEN_OBJREF_MODE_READ);
    for (i = 0; i < c.reads; i++) {
        if (i != 0 && i % FILE_READS == 0) {
            os_offset_t pos = os_offset(0);
            uint64_t t = clock_arch_counter();
            enum os_status st = gen_io_seek(os_handle_index(h), os_offset(0), 0, &pos);

            record('k', 0, t);
            if (st != OS_OK)
                lb_fail("carga", "seek", st);
        }
        read_call(h);
    }
    close_file(h);
    idle(1000);

    gen_objects_close(lb_open("carga", LB_LOAD_DONE, GEN_OBJREF_OPEN_CREATE, RW));
    lb_wait_print();
    for (i = 0; i < n_records; i++) {
        uint64_t v[4] = { records[i].op, records[i].bytes, records[i].start, records[i].end };

        lb_line("LB L", v, 4);
    }
    kal42_puts("LB L fin");
    lb_dec("n", n_records);
    lb_dec("perdidos", lost);
    kal42_puts("\n");
    lb_end();
}
