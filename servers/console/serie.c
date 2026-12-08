/*
 * Serial backend of the console on COM1 (Spec H8, R2). See serie.h.
 *
 * Output: every byte waits for LSR.THRE with a bounded wait that drains the
 * receive FIFO meanwhile (D-271, 6), with no translation. Input: the bytes of
 * the FIFO go to the translator of the terminal of the active session,
 * through the router.
 */

#include "serie.h"

#include "gen_cspace.h"
#include "clock.h"
#include "kal42_boot.h"
#include "uart.h"

/* COM1 with the I/O port cap of servers.toml (D-61). */
static const struct uart_dev uart = { GEN_SLOT_IOPORT, UART_COM1 };

static const struct consola *consola;

struct uart_rx_cont serie_rx;
uint32_t serie_tx_agotadas;

void serie_registrar_error(const char *donde, seL4_Error err)
{
    kal42_puts("consola: error de seL4 ");
    kal42_put_dec(err);
    kal42_puts(" en ");
    kal42_puts(donde);
    kal42_puts("\n");
}

/* --- The UART: a single receive path and the bounded wait (D-271, 6) ------------------ */

/* Limit of the wait for LSR.THRE before one byte (not observed: a choice of
 * os2sel4, about 115 bytes at 115 200 baud; a 16550 that works empties its
 * holding register in 87 µs). Beyond it, IO_ERROR (decision 22 of S8). */
#define ESPERA_TX_MAX_NS 10000000ull

static seL4_Error rx_err;   /* error of the last register read that failed */

static int leer_registro(void *arg, uint32_t reg, uint8_t *v)
{
    seL4_Error err = uart_leer(&uart, reg, v);

    (void)arg;
    if (err != seL4_NoError)
        rx_err = err;
    return err != seL4_NoError;
}

/* The bytes of the terminal go to the active session (D-306). */
static void entregar(void *arg, const uint8_t *p, uint32_t n)
{
    os_instant_t t = os_instant(0);

    (void)arg;
    clock_now(&t);
    consola_entrada_terminal(consola, p, n, clock_ms_count(t));
}

seL4_Error serie_drenar(uint8_t *lsr)
{
    rx_err = seL4_NoError;
    return uart_rx_drenar(leer_registro, 0, entregar, 0, &serie_rx, lsr) < 0 ? rx_err : seL4_NoError;
}

/* One burst: bytes sent, the first UART error, whether the wait of the
 * transmitter reached its limit, with the time it measured, and whether the
 * clock failed during it. */
struct rafaga {
    uint32_t n;
    seL4_Error err;
    int agotada;
    uint64_t agotada_us;
    int sin_reloj;
};

/* The first and the last reading of the clock in one wait of the transmitter:
 * only for the line of an exhausted wait (docs/incidencias.md, I-2). */
struct lecturas {
    int hay;
    uint64_t primera, ultima;
};

static int reloj_ns(void *arg, uint64_t *ns)
{
    struct lecturas *l = arg;
    os_instant_t t = os_instant(0);

    if (clock_now(&t) != OS_OK)
        return 1;
    *ns = os_instant_v(t);
    if (!l->hay)
        l->primera = *ns;
    l->hay = 1;
    l->ultima = *ns;
    return 0;
}

/* Waits for THRE draining the receive FIFO meanwhile (D-271, 6), with a limit
 * that holds whatever the clock does (lib/uart, BUG-009), and writes c. */
static void enviar(struct rafaga *r, uint8_t c)
{
    struct lecturas l = { 0, 0, 0 };

    rx_err = seL4_NoError;
    switch (uart_tx_esperar(leer_registro, 0, entregar, 0, &serie_rx, reloj_ns, &l, ESPERA_TX_MAX_NS)) {
    case UART_TX_LISTO:
        break;
    case UART_TX_FALLA_UART:
        r->err = rx_err;
        return;
    case UART_TX_AGOTADA:
        r->agotada = 1;
        r->agotada_us = (l.ultima - l.primera) / 1000u;
        serie_tx_agotadas++;
        return;
    case UART_TX_FALLA_RELOJ:
        r->sin_reloj = 1;
        return;
    }
    r->err = uart_escribir_thr(&uart, c);
    if (r->err == seL4_NoError)
        r->n++;
}

static void emitir(void *arg, const uint8_t *p, uint32_t n)
{
    struct rafaga *r = arg;
    uint32_t i;

    for (i = 0; i < n && r->err == seL4_NoError && !r->agotada && !r->sin_reloj; i++)
        enviar(r, p[i]);
}

/* The failure of a burst, on COM2: the seL4 error or the exhausted wait. */
static int fallo_rafaga(const struct rafaga *r, const char *donde)
{
    if (r->agotada) {
        kal42_puts("consola: espera del transmisor agotada en ");
        kal42_puts(donde);
        kal42_puts(" us=");
        kal42_put_dec(r->agotada_us);
        kal42_puts("\n");
        return 1;
    }
    if (r->sin_reloj) {
        kal42_puts("consola: reloj fallido en la espera del transmisor en ");
        kal42_puts(donde);
        kal42_puts("\n");
        return 1;
    }
    if (r->err != seL4_NoError) {
        serie_registrar_error(donde, r->err);
        return 1;
    }
    return 0;
}

/* --- Output contract ------------------------------------------------------------------- */

/* Bytes that reach COM1 without the buffer: in screen mode the terminal no
 * longer matches it, so the next drawing is a full redraw (decision C of the
 * IDL of R5 of H6); in stream mode nothing changes. */
static struct consola_res directo(void *ctx, struct textses *s, const uint8_t *p, uint32_t n, const char *donde)
{
    struct rafaga r = { 0, seL4_NoError, 0, 0, 0 };
    struct consola_res res;

    (void)ctx;
    emitir(&r, p, n);
    res.enviados = r.n;
    res.falla = fallo_rafaga(&r, donde);
    textses_desalinear(s);
    return res;
}

/* The pending changes in a single burst (nothing in stream mode). If the UART
 * fails, the buffer keeps the change and the next full redraw sends it. */
static struct consola_res dibujar(void *ctx, struct textses *s, const char *donde)
{
    struct rafaga r = { 0, seL4_NoError, 0, 0, 0 };
    struct consola_res res;

    (void)ctx;
    textses_dibujar(s, emitir, &r);
    res.enviados = r.n;
    res.falla = fallo_rafaga(&r, donde);
    if (res.falla)
        textses_desalinear(s);
    return res;
}

const struct consola_salida serie_salida = { 0, directo, dibujar };

/* --- Start ------------------------------------------------------------------------------ */

void serie_init(const struct consola *c)
{
    seL4_Error err;

    consola = c;
    err = uart_init(&uart);
    if (err != seL4_NoError)
        serie_registrar_error("uart_init", err);
}

void serie_rx_activar(void)
{
    seL4_Error err = uart_rx_activar(&uart);

    if (err != seL4_NoError)
        serie_registrar_error("uart_rx_activar", err);
}
