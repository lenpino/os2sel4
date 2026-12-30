/* Common part of the native programs of the baseline (see lb.h). */

#include "lb.h"

#include "gen_io_client.h"

void lb_dec(const char *field, uint64_t v)
{
    kal42_puts(" ");
    kal42_puts(field);
    kal42_puts("=");
    kal42_put_dec(v);
}

void lb_line(const char *prefix, const uint64_t *v, uint32_t n)
{
    static const char digits[] = "0123456789abcdef";
    char line[120];
    uint32_t i, k = 0;

    for (i = 0; i < n; i++) {
        uint32_t s = 60;

        line[k++] = ' ';
        while (s > 0 && (v[i] >> s) == 0)
            s -= 4;
        for (;; s -= 4) {
            line[k++] = digits[(v[i] >> s) & 0xFu];
            if (s == 0)
                break;
        }
    }
    line[k++] = '\n';
    line[k] = 0;
    kal42_puts(prefix);
    kal42_puts(line);
}

void lb_fail(const char *who, const char *step, uint64_t v)
{
    kal42_puts("LB FALLA ");
    kal42_puts(who);
    kal42_puts(" ");
    kal42_puts(step);
    kal42_puts(" ");
    kal42_put_dec(v);
    kal42_puts("\n");
    lb_end();
}

void lb_end(void)
{
    *(volatile uint32_t *)LB_FAULT = 0;
    __builtin_trap();   /* not reached: the thread is not resumed after the fault */
}

uint64_t lb_hz(void)
{
    return ((const volatile struct clock_page *)KAL42_CLOCK_PAGE)->counter_hz;
}

uint64_t lb_now_ns(const char *who)
{
    os_instant_t now = os_instant(0);
    enum os_status st = clock_now(&now);

    if (st != OS_OK)
        lb_fail(who, "clock", st);
    return os_instant_v(now);
}

int lb_signal(uint32_t index)
{
    os_handle_t h = os_handle(0);
    uint32_t owner = 0, rights = 0, attrs = 0;

    return gen_objects_query(index, &h, &owner, &rights, &attrs) == OS_OK;
}

int lb_exists(const char *path, uint32_t len)
{
    uint32_t attr = 0, valid = 0;
    uint64_t size = 0, allocated = 0, created = 0, accessed = 0, written = 0;

    return gen_files_stat(GEN_SERVER_FILES, path, len, &attr, &valid, &size, &allocated, &created, &accessed,
                          &written) == OS_OK;
}

os_handle_t lb_open(const char *who, const char *path, uint32_t disposition, uint32_t mode)
{
    os_handle_t h = os_handle(0);
    uint32_t n = 0, action = 0;
    enum os_status st;

    while (path[n])
        n++;
    st = gen_objects_open(GEN_SERVER_FILES, disposition, mode, os_size(0), 0, 0, path, n, &h, &action);
    if (st != OS_OK)
        lb_fail(who, path, st);
    return h;
}

static uint32_t number(const char **p)
{
    uint32_t v = 0;

    while (**p == ' ')
        (*p)++;
    while (**p >= '0' && **p <= '9')
        v = v * 10u + (uint32_t)(*(*p)++ - '0');
    return v;
}

void lb_config(const char *who, struct lb_config *c)
{
    static char text[64];
    const char *p = text + 1;
    os_size_t n = os_size(0);
    os_handle_t h = lb_open(who, LB_CONFIG, GEN_OBJREF_OPEN_EXISTING, GEN_OBJREF_MODE_READ);
    enum os_status st = gen_io_read(os_handle_index(h), text, sizeof text - 1, &n);

    if (st != OS_OK || os_size_v(n) == 0)
        lb_fail(who, "config", st);
    gen_objects_close(h);
    c->probe = text[0];
    c->idle_s = number(&p);
    c->writes = number(&p);
    c->reads = number(&p);
}

void lb_wait_print(void)
{
    while (!lb_signal(LB_HANDLE_PRINT))
        gen_time_wait_for(os_duration(100u * LB_MS));
}
