/*
 * Proceso de prueba de la imagen S7 (Spec S7, "Procesos de prueba"): llama
 * al servicio console con su badge de proceso nativo, espera a que s7peer
 * termine y termina con «S7 OK <config>» o «S7 FALLA <motivo>» en COM2.
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_console_client.h"
#include "gen_echo_mem_client.h"
#include "gen_errors.h"
#include "os2sel4_boot.h"

#define LINEAS 20
#define LARGO_LINEA 400  /* «S7 A » + 393 × 'A' + «\r\n» */
#define LARGO_MAX 440    /* max de console.write */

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

/* write de n bytes que debe devolver estado 0 y written = n. */
static void escribir(const char *motivo, const uint8_t *buf, uint32_t n)
{
    uint32_t escritos = 0xFFFFFFFFu, st = gen_console_write(buf, n, &escritos);

    if (st != 0 || escritos != n)
        falla(motivo, (uint64_t)st << 32 | escritos);
}

/* Verdadero si algún proceso distinto de este hizo ping a memoria: en la
 * imagen S7 solo s7peer lo hace, al terminar. */
static int peer_termino(void)
{
    uint32_t pid, propio = os2sel4_boot()->pid;

    for (pid = 1; pid < GEN_MAX_TASKS; pid++) {
        uint32_t kind = 0;

        if (pid != propio && gen_echo_mem_seen(pid, 1, &kind) == 0 && kind == GEN_KIND_NATIVE)
            return 1;
    }
    return 0;
}

int main(void)
{
    static uint8_t buf[LARGO_MAX + 1];
    uint32_t flags = 0, escritos = 0, st, i;

    /* 1. Propiedades del dispositivo. */
    st = gen_console_query(&flags);
    if (st != 0 || flags != 0x3)
        falla("query", (uint64_t)st << 32 | flags);

    /* 2 y 3. Una línea corta y un write vacío. */
    escribir("write hola", (const uint8_t *)"S7 hola\r\n", 9);
    escribir("write vacio", buf, 0);

    /* 4. Línea de 440 bytes: «S7 L440 », 'x' hasta el byte 437 y «\r\n». */
    for (i = 0; i < LARGO_MAX; i++)
        buf[i] = 'x';
    for (i = 0; i < 8; i++)
        buf[i] = (uint8_t)"S7 L440 "[i];
    buf[LARGO_MAX - 2] = '\r';
    buf[LARGO_MAX - 1] = '\n';
    escribir("write 440", buf, LARGO_MAX);

    /* 5. 441 bytes: el stub lo rechaza sin llamar (S2, decisión 6). */
    st = gen_console_write(buf, LARGO_MAX + 1, &escritos);
    if (st != ERROR_INVALID_PARAMETER)
        falla("write 441", st);

    /* 6. 20 líneas «S7 A ». */
    for (i = 0; i < LARGO_LINEA; i++)
        buf[i] = 'A';
    for (i = 0; i < 5; i++)
        buf[i] = (uint8_t)"S7 A "[i];
    buf[LARGO_LINEA - 2] = '\r';
    buf[LARGO_LINEA - 1] = '\n';
    for (i = 0; i < LINEAS; i++)
        escribir("write A", buf, LARGO_LINEA);

    /* 7. Espera a s7peer. */
    while (!peer_termino())
        seL4_Yield();

    /* 8. */
    os2sel4_puts("S7 OK " OS2SEL4_CONFIG "\n");
    os2sel4_halt();
}
