/*
 * Console echo server (Spec S3, R8): writes to COM1 with its I/O port cap,
 * checks that task.create is denied to it and serves ping. Since S7 the
 * kernel no longer initializes COM1 (D-61): the echo programs it with the
 * D-65 sequence before writing.
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_echo_con_demux.h"
#include "gen_proclife_demux.h"
#include "gen_xfer_demux.h"
#include "gen_task_client.h"
#include "kal42_boot.h"
#include "srvloop.h"
#include "uart.h"

/* COM1 with the I/O port cap of servers.toml (D-61). */
static const struct uart_dev uart = { GEN_SLOT_IOPORT, UART_COM1 };

static void com1(const char *s)
{
    for (; *s != '\0'; s++)
        uart_putc(&uart, (uint8_t)*s);
}

enum os_status kal42_ipc_echo_con_ping(const struct gen_caller *caller, uint32_t x, uint32_t *echo, uint32_t *kind,
                                       uint32_t *pid, uint32_t *tid)
{
    *echo = x;
    *kind = caller->kind;
    *pid = caller->pid;
    *tid = caller->tid;
    return OS_OK;
}

/* Spec S11 (D-223): this echo holds no window state; both operations are nominal. */
enum os_status kal42_ipc_xfer_drain(const struct gen_caller *caller, os_procid_t proc, uint32_t slot)
{
    (void)caller;
    (void)proc;
    (void)slot;
    return OS_OK;
}

enum os_status kal42_ipc_proclife_exit(const struct gen_caller *caller, os_procid_t proc)
{
    (void)caller;
    (void)proc;
    return OS_OK;
}

static const struct srv_service servicios[] = {
    { 251, gen_echo_con_demux },
    { 13, gen_proclife_demux },
    { 16, gen_xfer_demux },
};

int main(void)
{
    os_procid_t proc;

    uart_init(&uart);
    com1("S3 COM1 OK\r\n");
    if (gen_task_create(GEN_KIND_NATIVE, "s3child", 7, GEN_SERVER_CONSOLE, &proc) == OS_ACCESS_DENIED)
        kal42_puts("S3 permiso OK\n");
    else
        kal42_puts("S3 FALLA permiso: task.create no devolvió ACCESS_DENIED\n");
    gen_task_ready();
    srv_loop(servicios, sizeof servicios / sizeof servicios[0]);
}
