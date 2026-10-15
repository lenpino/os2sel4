/*
 * Segundo proceso de la imagen S7 (Spec S7, "Procesos de prueba"): escribe
 * 20 líneas «S7 B » en la consola, concurrentes con las de s7test, y al
 * terminar hace ping a memoria para que s7test lo sepa.
 */

#include "gen_console_client.h"
#include "gen_echo_mem_client.h"
#include "os2sel4_boot.h"

#define LINEAS 20
#define LARGO_LINEA 400  /* «S7 B » + 393 × 'B' + «\r\n» */

static void falla(const char *motivo, uint64_t valor) __attribute__((noreturn));
static void falla(const char *motivo, uint64_t valor)
{
    os2sel4_puts("S7 FALLA ");
    os2sel4_puts(motivo);
    os2sel4_puts(" ");
    os2sel4_put_hex(valor);
    os2sel4_puts("\n");
    os2sel4_halt();
}

int main(void)
{
    static uint8_t buf[LARGO_LINEA];
    uint32_t i, escritos, st, echo = 0, kind = 0, pid = 0, tid = 0;

    for (i = 0; i < LARGO_LINEA; i++)
        buf[i] = 'B';
    for (i = 0; i < 5; i++)
        buf[i] = (uint8_t)"S7 B "[i];
    buf[LARGO_LINEA - 2] = '\r';
    buf[LARGO_LINEA - 1] = '\n';
    for (i = 0; i < LINEAS; i++) {
        escritos = 0;
        st = gen_console_write(buf, LARGO_LINEA, &escritos);
        if (st != 0 || escritos != LARGO_LINEA)
            falla("peer write B", (uint64_t)st << 32 | escritos);
    }
    st = gen_echo_mem_ping(0x5A5A0007u, &echo, &kind, &pid, &tid);
    if (st != 0 || echo != 0x5A5A0007u)
        falla("peer ping", st);
    os2sel4_halt();
}
