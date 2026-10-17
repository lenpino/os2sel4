/*
 * Servidor de consola sobre COM1 (Spec S7, R4; D-61 a D-65). Programa el
 * UART al arrancar, escribe «S7 consola», avisa a la root task y atiende el
 * servicio console. Un solo hilo y un mensaje a la vez: cada write sale
 * completo, sin intercalarse con otro (D-63). Sin traducción de bytes ni
 * estado por PID (D-63, D-66).
 */

#include <sel4/sel4.h>

#include "gen_console_demux.h"
#include "gen_cspace.h"
#include "gen_task_client.h"
#include "os2sel4_boot.h"
#include "srvloop.h"
#include "uart.h"

/* Propiedades neutras de console.query (D-60). */
#define FLAG_CARACTERES 0x1u
#define FLAG_SALIDA 0x2u
#define FLAG_ENTRADA 0x4u  /* sin entrada en el MVP (D-64) */

/* Escribe n bytes en COM1. Devuelve los escritos antes del primer error. */
static uint32_t escribir(const uint8_t *buf, uint32_t n, seL4_Error *err)
{
    uint32_t i;

    *err = seL4_NoError;
    for (i = 0; i < n; i++) {
        *err = uart_putc(GEN_SLOT_IOPORT, UART_COM1, buf[i]);
        if (*err != seL4_NoError)
            break;
    }
    return i;
}

/* El error del UART se registra en COM2 (seL4_DebugPutChar). */
static void registrar_error(const char *donde, seL4_Error err)
{
    os2sel4_puts("consola: error de seL4 ");
    os2sel4_put_dec(err);
    os2sel4_puts(" en ");
    os2sel4_puts(donde);
    os2sel4_puts("\n");
}

enum os_status console_write(const struct gen_caller *caller, const uint8_t *buf, uint32_t buf_len,
                             uint32_t *written)
{
    seL4_Error err;

    (void)caller;
    *written = escribir(buf, buf_len, &err);
    if (err != seL4_NoError) {
        registrar_error("console.write", err);
        return OS_IO_ERROR;   /* falla del UART (decisión 22 de S8) */
    }
    return OS_OK;
}

enum os_status console_query(const struct gen_caller *caller, uint32_t *flags)
{
    (void)caller;
    *flags = FLAG_CARACTERES | FLAG_SALIDA;
    return OS_OK;
}

/* Referencias de objref; R5 las registra. Hasta entonces, ninguna. */
enum os_status console_stats(const struct gen_caller *caller, uint32_t *refs)
{
    (void)caller;
    *refs = 0;
    return OS_OK;
}

static const struct srv_service servicios[] = {
    { 6, gen_console_demux },
};

int main(void)
{
    static const char saludo[] = "S7 consola\r\n";
    seL4_Error err;

    err = uart_init(GEN_SLOT_IOPORT, UART_COM1);
    if (err != seL4_NoError)
        registrar_error("uart_init", err);
    escribir((const uint8_t *)saludo, sizeof saludo - 1, &err);
    if (err != seL4_NoError)
        registrar_error("saludo", err);
    gen_task_ready();
    srv_loop(servicios, 1);
}
