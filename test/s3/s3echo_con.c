/*
 * Servidor de eco de consola (Spec S3, R8): escribe en COM1 con su cap de
 * puertos E/S, comprueba que task.create le está negado y atiende ping.
 * Desde S7 el kernel ya no inicializa COM1 (D-61): el eco lo programa con la
 * secuencia de D-65 antes de escribir.
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_echo_con_demux.h"
#include "gen_errors.h"
#include "gen_task_client.h"
#include "os2sel4_boot.h"
#include "srvloop.h"
#include "uart.h"

static void com1(const char *s)
{
    for (; *s != '\0'; s++)
        uart_putc(GEN_SLOT_IOPORT, UART_COM1, (uint8_t)*s);
}

uint32_t echo_con_ping(const struct gen_caller *caller, uint32_t x, uint32_t *echo, uint32_t *kind, uint32_t *pid,
                       uint32_t *tid)
{
    *echo = x;
    *kind = caller->kind;
    *pid = caller->pid;
    *tid = caller->tid;
    return 0;
}

static const struct srv_service servicios[] = {
    { 251, gen_echo_con_demux },
};

int main(void)
{
    uint32_t pid = 0;

    uart_init(GEN_SLOT_IOPORT, UART_COM1);
    com1("S3 COM1 OK\r\n");
    if (gen_task_create(GEN_KIND_NATIVE, "s3child", 7, &pid) == ERROR_ACCESS_DENIED)
        os2sel4_puts("S3 permiso OK\n");
    else
        os2sel4_puts("S3 FALLA permiso: task.create no devolvió ERROR_ACCESS_DENIED\n");
    gen_task_ready();
    srv_loop(servicios, 1);
}
