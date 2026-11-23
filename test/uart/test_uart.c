/*
 * Host tests of the receive path of lib/uart (Spec H6, R6; D-271, 6): a
 * simulated 16550 with a receive FIFO of 16 bytes, its LSR bits and failing
 * reads. The cases of the spec: a FIFO with several bytes, an overrun, a full
 * queue of keys (lib/textses) and an interrupt with the FIFO empty.
 */

#include <stdint.h>
#include <string.h>

#include "prueba.h"
#include "textses.h"
#include "uart_rx.h"

int prueba_fallas;
int prueba_checks;

/* Simulated UART: FIFO of received bytes, pending LSR error bits (cleared by
 * reading LSR, as in the 16550) and the read that fails (0: none). */
static struct {
    uint8_t fifo[64];
    uint32_t ini, n;
    uint8_t errores;
    uint32_t lecturas, falla_en;
    int dr_pegado;   /* data ready never clears */
    int sin_thre;    /* the transmitter never empties */
} u;

static int leer(void *arg, uint32_t reg, uint8_t *v)
{
    (void)arg;
    if (++u.lecturas == u.falla_en)
        return 1;
    if (reg == UART_RX_REG_LSR) {
        *v = (uint8_t)((u.n > 0 || u.dr_pegado ? UART_RX_LSR_DR : 0) | (u.sin_thre ? 0 : UART_RX_LSR_THRE) |
                       u.errores);
        u.errores = 0;
        return 0;
    }
    if (reg == UART_RX_REG_RBR) {
        *v = u.n > 0 ? u.fifo[u.ini] : 0;
        if (u.n > 0) {
            u.ini = (u.ini + 1) % sizeof u.fifo;
            u.n--;
        }
        return 0;
    }
    return 1;
}

static void llegan(const char *t)
{
    for (; *t; t++) {
        u.fifo[(u.ini + u.n) % sizeof u.fifo] = (uint8_t)*t;
        u.n++;
    }
}

static uint8_t recibido[256];
static uint32_t largo, entregas;
static struct textses s;

static void a_buffer(void *arg, const uint8_t *p, uint32_t n)
{
    (void)arg;
    memcpy(recibido + largo, p, n);
    largo += n;
    entregas++;
}

static void a_textses(void *arg, const uint8_t *p, uint32_t n)
{
    (void)arg;
    textses_entrada(&s, p, n, 5);
    entregas++;
}

static void reiniciar(void)
{
    memset(&u, 0, sizeof u);
    largo = entregas = 0;
}

/* A FIFO with several bytes: all of them, in order, in one delivery. */
static void varios(void)
{
    struct uart_rx_cont c = { 0 };
    uint8_t lsr = 0;

    reiniciar();
    llegan("hola mundo\r");
    CHECK_EQ(uart_rx_drenar(leer, NULL, a_buffer, NULL, &c, &lsr), 11);
    CHECK_EQ(largo, 11);
    CHECK_EQ(memcmp(recibido, "hola mundo\r", 11), 0);
    CHECK_EQ(entregas, 1);
    CHECK_EQ(c.bytes, 11);
    CHECK_EQ(c.vacias, 0);
    CHECK_EQ(lsr & UART_RX_LSR_DR, 0);
    CHECK(lsr & UART_RX_LSR_THRE);   /* the transmitter wait sees THRE in the same read */
}

/* An overrun: the bytes in the FIFO arrive and the loss is counted once. */
static void desborde(void)
{
    struct uart_rx_cont c = { 0 };
    uint8_t lsr = 0;

    reiniciar();
    llegan("abc");
    u.errores = UART_RX_LSR_OE;
    CHECK_EQ(uart_rx_drenar(leer, NULL, a_buffer, NULL, &c, &lsr), 3);
    CHECK_EQ(c.desbordes, 1);
    CHECK_EQ(c.errores, 0);
    u.errores = 0x08u;   /* framing */
    llegan("d");
    CHECK_EQ(uart_rx_drenar(leer, NULL, a_buffer, NULL, &c, &lsr), 1);
    CHECK_EQ(c.errores, 1);
    CHECK_EQ(c.desbordes, 1);
    CHECK_EQ(c.bytes, 4);
}

/* A full queue of keys: textses keeps TEXTSES_COLA keys and counts the rest. */
static void cola_llena(void)
{
    struct uart_rx_cont c = { 0 };
    struct textses_tecla t;
    uint8_t lsr = 0;
    uint32_t i, n = 0;

    reiniciar();
    textses_init(&s);
    for (i = 0; i < TEXTSES_COLA + 8; i += 10) {
        llegan("0123456789");
        CHECK_EQ(uart_rx_drenar(leer, NULL, a_textses, NULL, &c, &lsr), 10);
    }
    CHECK_EQ(c.bytes, 40);
    CHECK_EQ(s.teclas_perdidas, 40 - TEXTSES_COLA);
    while (textses_tecla_sacar(&s, &t))
        n++;
    CHECK_EQ(n, TEXTSES_COLA);
}

/* An interrupt with the FIFO empty: no error, nothing delivered, counted. */
static void irq_vacia(void)
{
    struct uart_rx_cont c = { 0 };
    uint8_t lsr = 0;

    reiniciar();
    CHECK_EQ(uart_rx_drenar(leer, NULL, a_buffer, NULL, &c, &lsr), 0);
    CHECK_EQ(entregas, 0);
    CHECK_EQ(c.vacias, 1);
    CHECK_EQ(c.fallas, 0);
}

/* A stuck data-ready bit: the drain stops at UART_RX_MAX_DRENAJE bytes. */
static void limite(void)
{
    struct uart_rx_cont c = { 0 };
    uint8_t lsr = 0;

    reiniciar();
    u.dr_pegado = 1;
    CHECK_EQ(uart_rx_drenar(leer, NULL, a_buffer, NULL, &c, &lsr), UART_RX_MAX_DRENAJE);
    CHECK_EQ(c.bytes, UART_RX_MAX_DRENAJE);
}

/* A failed read: counted, the bytes read before it are delivered. */
static void falla(void)
{
    struct uart_rx_cont c = { 0 };
    uint8_t lsr = 0;

    reiniciar();
    u.falla_en = 1;
    CHECK_EQ(uart_rx_drenar(leer, NULL, a_buffer, NULL, &c, &lsr), -1);
    CHECK_EQ(c.fallas, 1);
    CHECK_EQ(c.vacias, 0);
    reiniciar();
    llegan("xyz");
    u.falla_en = 4;   /* LSR, RBR, LSR, then the second RBR fails */
    CHECK_EQ(uart_rx_drenar(leer, NULL, a_buffer, NULL, &c, &lsr), -1);
    CHECK_EQ(largo, 1);
    CHECK_EQ(recibido[0], 'x');
    CHECK_EQ(c.fallas, 2);
}

/* --- The wait of the transmitter (BUG-009; D-271, 6) ----------------------------------- */

#define LIMITE 1000u
#define VUELTAS_MAX 100000u   /* the test gives up: an unbounded wait */

/* Simulated clock: each reading advances paso; the readings from falla_desde
 * on (counted from 1; 0: none) fail. */
static struct {
    uint64_t t, paso;
    uint32_t lecturas, falla_desde;
} r;

static int reloj(void *arg, uint64_t *ns)
{
    (void)arg;
    r.lecturas++;
    if (r.falla_desde != 0 && r.lecturas >= r.falla_desde)
        return 1;
    *ns = r.t;
    r.t += r.paso;
    return 0;
}

/* A drain counter that gives up after VUELTAS_MAX drains: a wait that never ends. */
static int leer_contado(void *arg, uint32_t reg, uint8_t *v)
{
    if (reg == UART_RX_REG_LSR && u.lecturas > VUELTAS_MAX) {
        *v = UART_RX_LSR_THRE;   /* let the wait end so that the test can report it */
        return 0;
    }
    return leer(arg, reg, v);
}

static enum uart_tx_fin esperar(uint64_t t0, uint64_t paso, uint32_t falla_desde)
{
    struct uart_rx_cont c;

    memset(&u, 0, sizeof u);
    memset(&c, 0, sizeof c);
    u.sin_thre = 1;
    r.t = t0;
    r.paso = paso;
    r.lecturas = 0;
    r.falla_desde = falla_desde;
    largo = 0;
    return uart_tx_esperar(leer_contado, 0, a_buffer, 0, &c, reloj, 0, LIMITE);
}

static void espera_transmisor(void)
{
    struct uart_rx_cont c;

    /* THRE set: no clock needed. */
    memset(&u, 0, sizeof u);
    memset(&c, 0, sizeof c);
    r.lecturas = 0;
    r.falla_desde = 1;
    CHECK_EQ(uart_tx_esperar(leer, 0, a_buffer, 0, &c, reloj, 0, LIMITE), UART_TX_LISTO);
    /* A clock that starts at 0 is a valid start: the limit passes. */
    CHECK_EQ(esperar(0, 100, 0), UART_TX_AGOTADA);
    CHECK(u.lecturas < VUELTAS_MAX);
    CHECK(r.t > LIMITE && r.t <= LIMITE + 300);
    /* The clock fails at the start, and always: the wait ends at once. */
    CHECK_EQ(esperar(5000, 100, 1), UART_TX_FALLA_RELOJ);
    CHECK(u.lecturas < VUELTAS_MAX);
    CHECK_EQ(r.lecturas, 1);
    /* The clock fails in the middle: the wait ends there, without a
     * premature exhaustion from a wrong subtraction. */
    CHECK_EQ(esperar(5000, 100, 3), UART_TX_FALLA_RELOJ);
    CHECK_EQ(r.lecturas, 3);
    /* A failing UART ends the wait too. */
    memset(&u, 0, sizeof u);
    memset(&c, 0, sizeof c);
    u.sin_thre = 1;
    u.falla_en = 1;
    CHECK_EQ(uart_tx_esperar(leer, 0, a_buffer, 0, &c, reloj, 0, LIMITE), UART_TX_FALLA_UART);
}

int main(void)
{
    PRUEBA(varios);
    PRUEBA(desborde);
    PRUEBA(cola_llena);
    PRUEBA(irq_vacia);
    PRUEBA(limite);
    PRUEBA(falla);
    PRUEBA(espera_transmisor);
    return PRUEBA_FIN();
}
