/*
 * Boot process of the S3 image (Spec S3, R8): checks the three echo servers
 * and the task life cycle, and ends with «S3 OK <config>» or
 * «S3 FALLA <motivo>».
 */

#include "arch.h"
#include "gen_echo_con_client.h"
#include "gen_echo_mem_client.h"
#include "gen_echo_os2_client.h"
#include "os2sel4_boot.h"

/* The core/ pings return a status and the os2/ one an APIRET: 0 in both. */
typedef uint32_t (*ping_fn)(uint32_t x, uint32_t *echo, uint32_t *kind, uint32_t *pid, uint32_t *tid);

static uint32_t ping_mem(uint32_t x, uint32_t *echo, uint32_t *kind, uint32_t *pid, uint32_t *tid)
{
    return gen_echo_mem_ping(x, echo, kind, pid, tid);
}

static uint32_t ping_con(uint32_t x, uint32_t *echo, uint32_t *kind, uint32_t *pid, uint32_t *tid)
{
    return gen_echo_con_ping(x, echo, kind, pid, tid);
}

static void falla(const char *motivo, uint64_t valor) __attribute__((noreturn));
static void falla(const char *motivo, uint64_t valor)
{
    os2sel4_puts("S3 FALLA ");
    os2sel4_puts(motivo);
    os2sel4_puts(" ");
    os2sel4_put_hex(valor);
    os2sel4_puts("\n");
    os2sel4_halt();
}

static void ping(const char *servidor, ping_fn fn, uint32_t x)
{
    uint32_t echo = 0, kind = 0, pid = 0, tid = 0, st = fn(x, &echo, &kind, &pid, &tid);

    if (st != 0 || echo != x)
        falla(servidor, st);
    if (kind != GEN_KIND_NATIVE || pid != os2sel4_boot()->pid || tid != 1)
        falla("llamador", (uint64_t)kind << 32 | pid << 16 | tid);
}

static void ciclo(uint32_t n, uint32_t kind, uint32_t done, uint32_t error)
{
    os_size_t fuga = os_size(1);
    uint32_t d = 0, e = 0, st = gen_echo_os2_cycle(n, kind, &d, &e, &fuga);

    if (st != 0)
        falla("cycle", st);
    if (d != done || e != error)
        falla(kind == GEN_KIND_OS2 ? "cycle os2 done/first_error" : "cycle nativo done/first_error",
              (uint64_t)d << 32 | e);
    if (os_size_v(fuga) != 0)
        falla("fuga de bytes", os_size_v(fuga));
}

int main(void)
{
    os_size_t bytes = os_size(0);
    uint32_t count = 0;

    ping("ping memory", ping_mem, 0x5A5A0001u);
    ping("ping console", ping_con, 0x5A5A0002u);
    ping("ping os2", gen_echo_os2_ping, 0x5A5A0003u);
    if (gen_echo_mem_pool(&count, &bytes) != OS_OK || count == 0 || os_size_v(bytes) == 0)
        falla("pool", count);
    ciclo(50, GEN_KIND_NATIVE, 50, 0);
    /* Guests depend on the root task architecture (Spec SP, R7). */
    if (arch_guest_supported())
        ciclo(10, GEN_KIND_OS2, 10, 0);
    else
        ciclo(1, GEN_KIND_OS2, 0, OS_NOT_SUPPORTED);   /* no VT-x (amendment S8) */
    os2sel4_puts("S3 OK " OS2SEL4_CONFIG "\n");
    os2sel4_halt();
}
