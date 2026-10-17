/*
 * Console echo server (Spec S3, R8): writes to COM1 with its I/O port cap,
 * checks that task.create is denied to it and serves ping. Since S7 the
 * kernel no longer initializes COM1 (D-61): the echo programs it with the
 * D-65 sequence before writing.
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_echo_con_demux.h"
#include "gen_task_client.h"
#include "os2sel4_boot.h"
#include "srvloop.h"
#include "uart.h"

static void com1(const char *s)
{
    for (; *s != '\0'; s++)
        uart_putc(GEN_SLOT_IOPORT, UART_COM1, (uint8_t)*s);
}

enum os_status echo_con_ping(const struct gen_caller *caller, uint32_t x, uint32_t *echo, uint32_t *kind,
                             uint32_t *pid, uint32_t *tid)
{
    *echo = x;
    *kind = caller->kind;
    *pid = caller->pid;
    *tid = caller->tid;
    return OS_OK;
}

static const struct srv_service servicios[] = {
    { 251, gen_echo_con_demux },
};

int main(void)
{
    os_procid_t proc;

    uart_init(GEN_SLOT_IOPORT, UART_COM1);
    com1("S3 COM1 OK\r\n");
    if (gen_task_create(GEN_KIND_NATIVE, "s3child", 7, &proc) == OS_ACCESS_DENIED)
        os2sel4_puts("S3 permiso OK\n");
    else
        os2sel4_puts("S3 FALLA permiso: task.create no devolvió ACCESS_DENIED\n");
    gen_task_ready();
    srv_loop(servicios, 1);
}
