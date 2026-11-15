/*
 * Native process of the text session image (Spec H6, R5; D-263, D-271,
 * decisions 3 and 8 and decisions A to C of the IDL of R5). It calls the text
 * service of console through the generated client and reads text.stats
 * before and after each step: requests, bytes of COM1 and full redraws. It
 * links the window of its thread (lib/transport-sel4/ventana_nativa.c).
 * «H6S caso <n> <name> OK», «H6S med …» (measurements of D-271, 7, without a
 * threshold) or «H6S FALLA <step> <value>» on COM2.
 */

#include <sel4/sel4.h>

#include "clock.h"
#include "gen_console_client.h"
#include "gen_cspace.h"
#include "gen_io_client.h"
#include "gen_objects_client.h"
#include "gen_text_client.h"
#include "gen_time_client.h"
#include "kal42_boot.h"
#include "objclient.h"
#include "h6s.h"

#define FILAS 25u
#define COLUMNAS 80u
#define LARGO_TTY (16384u + 3u)   /* one window and 3 bytes: two chunks */

struct est {
    uint32_t pet, com1, rafaga, ocupado, red;
};

static struct objclient_ent rutas[GEN_MAX_HANDLES];
static uint8_t largo[LARGO_TTY];
static uint8_t pantalla[FILAS * COLUMNAS * 2];
static int fallo;

static void falla(const char *paso, uint64_t valor)
{
    if (fallo)
        return;
    fallo = 1;
    kal42_puts("H6S FALLA ");
    kal42_puts(paso);
    kal42_puts(" ");
    kal42_put_hex(valor);
    kal42_puts("\n");
}

static void exigir(const char *paso, uint64_t obtenido, uint64_t esperado)
{
    if (obtenido != esperado)
        falla(paso, obtenido);
}

static void caso(unsigned n, const char *nombre)
{
    if (fallo)
        return;
    kal42_puts("H6S caso ");
    kal42_put_dec(n);
    kal42_puts(" ");
    kal42_puts(nombre);
    kal42_puts(" OK\n");
}

static void leer(struct est *e)
{
    exigir("text.stats", gen_text_stats(&e->pet, &e->com1, &e->rafaga, &e->ocupado, &e->red), OS_OK);
}

static uint64_t ahora_ns(void)
{
    os_instant_t t = os_instant(0);

    return clock_now(&t) == OS_OK ? os_instant_v(t) : 0;
}

/* «H6S med <name> bytes=<COM1> us=<client>»: one operation, without a threshold. */
static void medida(const char *nombre, const struct est *a, const struct est *b, uint64_t t0, uint64_t t1)
{
    kal42_puts("H6S med ");
    kal42_puts(nombre);
    kal42_puts(" bytes=");
    kal42_put_dec(b->com1 - a->com1);
    kal42_puts(" us=");
    kal42_put_dec((t1 - t0) / 1000u);
    kal42_puts("\n");
}

/* The cell (character << 8 | attribute) at (f, c). */
static uint32_t celda(uint32_t f, uint32_t c)
{
    uint8_t b[2] = { 0, 0 };
    uint32_t n = 0;

    exigir("text.read_cells", gen_text_read_cells(f, c, b, 2, &n), OS_OK);
    exigir("read_cells n", n, 2);
    return (uint32_t)b[0] << 8 | b[1];
}

/* 1. Stream mode: io.write goes to COM1 unchanged and to the buffer (decision 3). */
static void flujo(void)
{
    static const char t[] = "H6S flujo\r\n";
    os_size_t n = os_size(0);
    struct est a, b;

    leer(&a);
    exigir("io.write", gen_io_write(H6S_HANDLE_CONSOLA, t, sizeof t - 1, &n), OS_OK);
    exigir("io.write n", os_size_v(n), sizeof t - 1);
    leer(&b);
    exigir("flujo com1", b.com1 - a.com1, sizeof t - 1);
    exigir("flujo peticiones", b.pet - a.pet, 0);
    exigir("flujo redibujos", b.red - a.red, 0);
    exigir("flujo celda", celda(0, 4), 'f' << 8 | 0x07u);
    caso(1, "flujo");
}

/* 2. Queries: one request each, nothing to COM1, still stream mode. */
static void consultas(void)
{
    uint32_t f = 9, c = 9, on = 9;
    struct est a, b;

    leer(&a);
    exigir("text.mode", gen_text_mode(&f, &c, &on), OS_OK);
    exigir("filas", f, FILAS);
    exigir("columnas", c, COLUMNAS);
    exigir("bytes del buffer", on, FILAS * COLUMNAS * 2u);
    exigir("text.cursor_get", gen_text_cursor_get(&f, &c), OS_OK);
    exigir("cursor", (uint64_t)f << 32 | c, (uint64_t)1 << 32);   /* after «H6S flujo» CR LF: (1, 0) */
    exigir("text.ansi_get", gen_text_ansi_get(&on), OS_OK);
    exigir("ansi", on, 1);
    leer(&b);
    exigir("consultas peticiones", b.pet - a.pet, 3);
    exigir("consultas com1", b.com1 - a.com1, 0);
    exigir("consultas redibujos", b.red - a.red, 0);
    caso(2, "consultas");
}

/* 3. The first VIO call that moves the cursor: one full redraw (decisions 3 and 8). */
static void redibujo(void)
{
    struct est a, b;
    uint64_t t0, t1;

    leer(&a);
    t0 = ahora_ns();
    exigir("text.cursor_set", gen_text_cursor_set(2, 0), OS_OK);
    t1 = ahora_ns();
    leer(&b);
    exigir("redibujo peticiones", b.pet - a.pet, 1);
    exigir("redibujo redibujos", b.red - a.red, 1);
    if (b.com1 - a.com1 < FILAS * COLUMNAS)
        falla("redibujo com1", b.com1 - a.com1);
    medida("redibujo", &a, &b, t0, t1);
    kal42_puts("H6S med redibujo ocupado_max_us=");
    kal42_put_dec(b.ocupado);
    kal42_puts(" rafaga_max=");
    kal42_put_dec(b.rafaga);
    kal42_puts("\n");
    caso(3, "redibujo");
}

/* 4. One request per call (D-271, 1): twelve calls, twelve requests; the bytes
 * of COM1 and the time of the client of each one. The keyboard ones do not
 * wait (no key has come yet). */
static void una_peticion(void)
{
    static const uint8_t celdas[4] = { 'C', 0x1E, 'D', 0x1E };
    static const uint8_t relleno[2] = { ' ', 0x07 };
    uint8_t b6[6];
    uint32_t f, c, on, n, x[7];
    os_size_t w = os_size(0);
    struct est ini, a, b;
    uint64_t t0, t1;
    unsigned paso;

    leer(&ini);
    for (paso = 0; paso < 12; paso++) {
        enum os_status st = OS_OK, esperado = OS_OK;
        const char *nombre = "";

        leer(&a);
        t0 = ahora_ns();
        switch (paso) {
        case 0: nombre = "cursor_get"; st = gen_text_cursor_get(&f, &c); break;
        case 1: nombre = "cursor_set"; st = gen_text_cursor_set(5, 0); break;
        case 2: nombre = "write_chars"; st = gen_text_write_chars(3, 0, "abc", 3); break;
        case 3: nombre = "write_cells"; st = gen_text_write_cells(4, 0, celdas, sizeof celdas); break;
        case 4: nombre = "read_cells"; st = gen_text_read_cells(3, 0, b6, sizeof b6, &n); break;
        case 5: nombre = "scroll_up"; st = gen_text_scroll_up(10, 0, 12, 79, 1, relleno, 2); break;
        case 6: nombre = "tty"; st = gen_text_tty("x\r\n", 3, &w); break;
        case 7: nombre = "ansi_set"; st = gen_text_ansi_set(1); break;
        case 8: nombre = "ansi_get"; st = gen_text_ansi_get(&on); break;
        case 9: nombre = "mode"; st = gen_text_mode(&f, &c, &n); break;
        case 10:
            nombre = "key_read";
            st = gen_text_key_read(0, &x[0], &x[1], &x[2], &x[3], &x[4], &x[5], &x[6]);
            break;
        default:
            nombre = "key_peek";
            st = gen_text_key_peek(&x[0], &x[1], &x[2], &x[3], &x[4], &x[5], &x[6]);
            break;
        }
        t1 = ahora_ns();
        leer(&b);
        exigir(nombre, st, esperado);
        exigir("una peticion", b.pet - a.pet, 1);
        medida(nombre, &a, &b, t0, t1);
    }
    exigir("doce peticiones", b.pet - ini.pet, 12);
    exigir("leidas", (uint32_t)b6[0] << 8 | b6[2], 'a' << 8 | 'b');
    caso(4, "una_peticion");
}

/* 5. D-271 (3): writing the same content again sends nothing. */
static void sin_cambio(void)
{
    struct est a, b;

    leer(&a);
    exigir("text.write_chars", gen_text_write_chars(3, 0, "abc", 3), OS_OK);
    leer(&b);
    exigir("sin cambio com1", b.com1 - a.com1, 0);
    caso(5, "sin_cambio");
}

/* 6. D-271 (3): one changed cell is a short burst (position, character, cursor). */
static void una_celda(void)
{
    struct est a, b;

    leer(&a);
    exigir("text.write_chars", gen_text_write_chars(3, 1, "Q", 1), OS_OK);
    leer(&b);
    if (b.com1 - a.com1 == 0 || b.com1 - a.com1 > 24)
        falla("una celda com1", b.com1 - a.com1);
    exigir("una celda", celda(3, 1), 'Q' << 8 | 0x07u);
    caso(6, "una_celda");
}

/* 7. Decision B: a tty longer than the window goes in two chunks and a
 * sequence cut at the border is completed by the second one. */
static void tty_largo(void)
{
    os_size_t w = os_size(0);
    uint32_t f = 0, c = 0, i;
    struct est a, b;
    uint64_t t0, t1;

    for (i = 0; i < 16384u - 5u; i++)
        largo[i] = 'a';
    for (i = 0; i < 8; i++)
        largo[16384u - 5u + i] = (uint8_t)"\x1b[1;31mZ"[i];
    leer(&a);
    t0 = ahora_ns();
    exigir("text.tty", gen_text_tty(largo, LARGO_TTY, &w), OS_OK);
    t1 = ahora_ns();
    leer(&b);
    exigir("tty n", os_size_v(w), LARGO_TTY);
    exigir("tty peticiones", b.pet - a.pet, 2);
    medida("tty_16k", &a, &b, t0, t1);
    exigir("text.cursor_get", gen_text_cursor_get(&f, &c), OS_OK);
    if (c == 0)
        falla("tty cursor", c);
    else
        exigir("tty Z", celda(f, c - 1), 'Z' << 8 | 0x0Cu);
    caso(7, "tty_largo");
}

/* 8. Decision 3: in screen mode io.write goes to the buffer and is drawn. */
static void io_pantalla(void)
{
    os_size_t n = os_size(0);
    uint32_t f = 0, c = 0;
    struct est a, b;

    exigir("text.cursor_set", gen_text_cursor_set(20, 10), OS_OK);
    leer(&a);
    exigir("io.write", gen_io_write(H6S_HANDLE_CONSOLA, "io", 2, &n), OS_OK);
    leer(&b);
    exigir("io peticiones", b.pet - a.pet, 0);
    if (b.com1 - a.com1 == 0 || b.com1 - a.com1 > 40)
        falla("io com1", b.com1 - a.com1);
    exigir("text.cursor_get", gen_text_cursor_get(&f, &c), OS_OK);
    exigir("io cursor", (uint64_t)f << 32 | c, (uint64_t)20 << 32 | 12);
    exigir("io celda", celda(20, 11) >> 8, 'o');
    caso(8, "io_pantalla");
}

/* 9. Decision A: row and column out of range, nothing to COM1. */
static void errores(void)
{
    struct est a, b;

    leer(&a);
    exigir("fila", gen_text_cursor_set(FILAS, 0), OS_INVALID_ROW);
    exigir("columna", gen_text_cursor_set(0, COLUMNAS), OS_INVALID_COLUMN);
    exigir("fila write_chars", gen_text_write_chars(FILAS + 5, 0, "x", 1), OS_INVALID_ROW);
    exigir("columna write_cells", gen_text_write_cells(0, COLUMNAS, "x\x07", 2), OS_INVALID_COLUMN);
    leer(&b);
    exigir("errores com1", b.com1 - a.com1, 0);
    caso(9, "errores");
}

/* 10. Decision C: console.write goes straight to COM1 and the next drawing
 * is a full redraw. */
static void diagnostico(void)
{
    static const char t[] = "H6S diagnostico\r\n";
    uint32_t n = 0;
    os_size_t w = os_size(0);
    struct est a, b;

    leer(&a);
    exigir("console.write", gen_console_write(t, sizeof t - 1, &n), OS_OK);
    exigir("console.write n", n, sizeof t - 1);
    exigir("text.tty", gen_text_tty("y", 1, &w), OS_OK);
    leer(&b);
    exigir("diagnostico redibujos", b.red - a.red, 1);
    if (b.com1 - a.com1 < sizeof t - 1 + FILAS * COLUMNAS)
        falla("diagnostico com1", b.com1 - a.com1);
    caso(10, "diagnostico");
}

/* 11. Keyboard without keys (R6): key_read without waiting, key_peek,
 * key_read with how = 2 (R7), key_flush and key_status answer at once with
 * nothing; how = 3 is INVALID_ARGUMENT. */
static void teclado(void)
{
    uint32_t x[7] = { 9, 9, 9, 9, 9, 9, 9 };

    exigir("key_read", gen_text_key_read(0, &x[0], &x[1], &x[2], &x[3], &x[4], &x[5], &x[6]), OS_OK);
    exigir("key_read present", x[0], 0);
    exigir("key_peek", gen_text_key_peek(&x[0], &x[1], &x[2], &x[3], &x[4], &x[5], &x[6]), OS_OK);
    exigir("key_peek present", x[0], 0);
    exigir("key_read ver", gen_text_key_read(2, &x[0], &x[1], &x[2], &x[3], &x[4], &x[5], &x[6]), OS_OK);
    exigir("key_read ver present", x[0], 0);
    exigir("key_read how 3", gen_text_key_read(3, &x[0], &x[1], &x[2], &x[3], &x[4], &x[5], &x[6]),
           OS_INVALID_ARGUMENT);
    exigir("key_flush", gen_text_key_flush(), OS_OK);
    exigir("key_status", gen_text_key_status(&x[0]), OS_OK);
    exigir("key_status state", x[0], 0);
    caso(11, "teclado");
}

/* One key with key_read; wait = 1 defers the reply until it comes (D-200). */
static void tecla(uint32_t espera, uint32_t c, uint32_t scan, uint32_t estado, uint32_t ext)
{
    uint32_t x[7] = { 0, 0, 0, 0, 0, 0, 0 };

    exigir("key_read", gen_text_key_read(espera, &x[0], &x[1], &x[2], &x[3], &x[4], &x[5], &x[6]), OS_OK);
    exigir("tecla present", x[0], 1);
    exigir("tecla caracter", x[1], c);
    exigir("tecla unicode", x[2], ext ? 0 : c);
    exigir("tecla scan", x[3], scan);
    exigir("tecla estado", x[4], estado);
    exigir("tecla ext", x[5], ext);
}

/*
 * 13. Keys from the host (the check of R6 that the configuration can send
 * bytes to COM1 of the machine): after «H6S teclado listo» the test sends
 * «oK» CR and ESC[A. The first key_read waits (deferred, woken by the IRQ 4);
 * key_peek and key_read with how = 2 (R7) see the next key without removing it; key_flush empties the
 * rest after the arrow. Values: «Teclas» and «Scan codes de ASCII
 * imprimible en ArcaOS» (docs/fuentes.md).
 */
static void teclas(void)
{
    struct est a, b;
    uint32_t x[7] = { 0, 0, 0, 0, 0, 0, 0 }, ks[7];

    exigir("key_stats", gen_text_key_stats(&ks[0], &ks[1], &ks[2], &ks[3], &ks[4], &ks[5], &ks[6]), OS_OK);
    leer(&a);
    kal42_puts("H6S teclado listo\n");
    tecla(1, 'o', 0x18, 0, 0);
    tecla(1, 'K', 0x25, 1, 0);
    exigir("key_peek", gen_text_key_peek(&x[0], &x[1], &x[2], &x[3], &x[4], &x[5], &x[6]), OS_OK);
    if (x[0] == 1)
        exigir("peek caracter", x[1], 0x0D);
    exigir("key_read ver", gen_text_key_read(2, &x[0], &x[1], &x[2], &x[3], &x[4], &x[5], &x[6]), OS_OK);
    if (x[0] == 1)
        exigir("ver caracter", x[1], 0x0D);
    tecla(1, 0x0D, 0x1C, 0, 0);
    tecla(1, 0xE0, 0x48, 0, 1);
    leer(&b);
    exigir("teclas peticiones", b.pet - a.pet, 6);
    exigir("key_flush", gen_text_key_flush(), OS_OK);
    exigir("key_read vacia", gen_text_key_read(0, &x[0], &x[1], &x[2], &x[3], &x[4], &x[5], &x[6]), OS_OK);
    exigir("vacia present", x[0], 0);
    {
        uint32_t k2[7];

        exigir("key_stats", gen_text_key_stats(&k2[0], &k2[1], &k2[2], &k2[3], &k2[4], &k2[5], &k2[6]), OS_OK);
        exigir("teclas bytes", k2[0] - ks[0], 6);
        exigir("teclas perdidas", k2[3] - ks[3], 0);
        exigir("teclas desbordes", k2[1] - ks[1], 0);
    }
    caso(13, "teclas");
}

/* «H6S med <name> bytes=<COM1> us=<client> uart_real_us=<bytes × 10 / 115200>». */
static void medida_real(const char *nombre, const struct est *a, const struct est *b, uint64_t t0, uint64_t t1)
{
    uint64_t bytes = b->com1 - a->com1;

    kal42_puts("H6S med ");
    kal42_puts(nombre);
    kal42_puts(" bytes=");
    kal42_put_dec(bytes);
    kal42_puts(" us=");
    kal42_put_dec((t1 - t0) / 1000u);
    kal42_puts(" uart_real_us=");
    kal42_put_dec(bytes * 10u * 1000000u / 115200u);
    kal42_puts("\n");
}

/* 12. Worst case of D-271 (7): every cell differs from its neighbours in
 * attribute (0xFF and 0xFE alternate: intensity, blink and both colours, the
 * longest attribute sequence), so each cell carries its own sequence. First
 * the whole screen as a region, then a full redraw forced by console.write
 * (decision C). */
static void peor_caso(void)
{
    static const char t[] = "H6S peor caso\r\n";
    uint32_t i, n = 0, f = 0, c = 0;
    struct est a, b;
    uint64_t t0, t1;

    for (i = 0; i < FILAS * COLUMNAS; i++) {
        pantalla[2 * i] = (uint8_t)('A' + i % 26);
        pantalla[2 * i + 1] = (i + i / COLUMNAS) % 2 ? 0xFEu : 0xFFu;
    }
    leer(&a);
    t0 = ahora_ns();
    exigir("text.write_cells", gen_text_write_cells(0, 0, pantalla, sizeof pantalla), OS_OK);
    t1 = ahora_ns();
    leer(&b);
    exigir("peor region peticiones", b.pet - a.pet, 1);
    if (b.com1 - a.com1 < FILAS * COLUMNAS * 14u)
        falla("peor region com1", b.com1 - a.com1);
    medida_real("peor_region", &a, &b, t0, t1);
    exigir("console.write", gen_console_write(t, sizeof t - 1, &n), OS_OK);
    exigir("text.cursor_get", gen_text_cursor_get(&f, &c), OS_OK);
    leer(&a);
    t0 = ahora_ns();
    exigir("text.cursor_set", gen_text_cursor_set(f, c), OS_OK);
    t1 = ahora_ns();
    leer(&b);
    exigir("peor redibujos", b.red - a.red, 1);
    if (b.com1 - a.com1 < FILAS * COLUMNAS * 14u)
        falla("peor redibujo com1", b.com1 - a.com1);
    medida_real("peor_redibujo", &a, &b, t0, t1);
    kal42_puts("H6S med peor_redibujo ocupado_max_us=");
    kal42_put_dec(b.ocupado);
    kal42_puts(" rafaga_max=");
    kal42_put_dec(b.rafaga);
    kal42_puts("\n");
    caso(12, "peor_caso");
}

/* Counters of the receive path (text.key_stats). */
struct rxest {
    uint32_t bytes, desbordes, errores, perdidas, descartadas, irq_vacias, tx_agotadas;
};

static void leer_rx(struct rxest *e)
{
    exigir("text.key_stats", gen_text_key_stats(&e->bytes, &e->desbordes, &e->errores, &e->perdidas, &e->descartadas,
                                                &e->irq_vacias, &e->tx_agotadas),
           OS_OK);
}

/* Takes every key in the queue without waiting; CR ends the sequence. The
 * letters must come in order when orden is set ('a' + i % 26). */
static void tomar(uint32_t *recibidos, int *fin, int *orden_ok)
{
    uint32_t x[7];

    for (;;) {
        exigir("key_read", gen_text_key_read(0, &x[0], &x[1], &x[2], &x[3], &x[4], &x[5], &x[6]), OS_OK);
        if (x[0] == 0)
            return;
        if (x[1] == 0x0D)
            *fin = 1;
        else if (x[1] != 'a' + *recibidos % 26)
            *orden_ok = 0;
        (*recibidos)++;
    }
}

/*
 * 14 and 15. Load of D-271 (7): continuous worst-case redraws (case 12,
 * every cell changes in each one) while scripts/h6s_puente.py sends
 * enviados - 1 letters and CR, after «H6S carga <name> listo». The client
 * takes the keys between redraws. At the end it waits until no byte arrives
 * for 300 ms. Accounting (D-271, 6, C): the bytes the UART gave are the keys
 * read plus the keys lost because the queue was full, and every byte sent
 * arrived unless an overrun was counted. humano (one key every 100 ms): no
 * loss and the letters in order.
 */
static void carga(unsigned n, const char *nombre, uint32_t enviados, int sin_perdidas)
{
    uint32_t recibidos = 0, redibujos = 0, i, quietos = 0, ultimo;
    int fin = 0, orden_ok = 1;
    struct rxest ra, rb;
    struct est a, b;
    uint64_t t0;

    leer_rx(&ra);
    leer(&a);
    kal42_puts("H6S carga ");
    kal42_puts(nombre);
    kal42_puts(" listo\n");
    t0 = ahora_ns();
    while (!fin && ahora_ns() - t0 < 30000000000ull) {
        for (i = 0; i < FILAS * COLUMNAS; i++)
            pantalla[2 * i + 1] = (i + i / COLUMNAS + redibujos) % 2 ? 0xFEu : 0xFFu;
        exigir("text.write_cells", gen_text_write_cells(0, 0, pantalla, sizeof pantalla), OS_OK);
        redibujos++;
        tomar(&recibidos, &fin, &orden_ok);
    }
    /* Settle: no new byte for 300 ms. */
    leer_rx(&rb);
    ultimo = rb.bytes;
    while (quietos < 3) {
        gen_time_wait_for(os_duration(100000000u));
        tomar(&recibidos, &fin, &orden_ok);
        leer_rx(&rb);
        quietos = rb.bytes == ultimo ? quietos + 1 : 0;
        ultimo = rb.bytes;
    }
    tomar(&recibidos, &fin, &orden_ok);
    leer_rx(&rb);
    leer(&b);
    kal42_puts("H6S med carga ");
    kal42_puts(nombre);
    kal42_puts(" enviados=");
    kal42_put_dec(enviados);
    kal42_puts(" recibidos_uart=");
    kal42_put_dec(rb.bytes - ra.bytes);
    kal42_puts(" teclas=");
    kal42_put_dec(recibidos);
    kal42_puts(" perdidas_cola=");
    kal42_put_dec(rb.perdidas - ra.perdidas);
    kal42_puts(" desbordes=");
    kal42_put_dec(rb.desbordes - ra.desbordes);
    kal42_puts(" errores_linea=");
    kal42_put_dec(rb.errores - ra.errores);
    kal42_puts(" irq_vacias=");
    kal42_put_dec(rb.irq_vacias - ra.irq_vacias);
    kal42_puts(" tx_agotadas=");
    kal42_put_dec(rb.tx_agotadas - ra.tx_agotadas);
    kal42_puts(" redibujos=");
    kal42_put_dec(redibujos);
    kal42_puts(" com1=");
    kal42_put_dec(b.com1 - a.com1);
    kal42_puts(" ocupado_max_us=");
    kal42_put_dec(b.ocupado);
    kal42_puts("\n");
    exigir("carga contabilidad", rb.bytes - ra.bytes, recibidos + (rb.perdidas - ra.perdidas) +
                                                         (rb.descartadas - ra.descartadas));
    if (rb.bytes - ra.bytes != enviados && rb.desbordes == ra.desbordes)
        falla("carga perdida sin contar", rb.bytes - ra.bytes);
    exigir("carga tx_agotadas", rb.tx_agotadas - ra.tx_agotadas, 0);
    if (sin_perdidas) {
        exigir("carga humano teclas", recibidos, enviados);
        exigir("carga humano orden", (uint32_t)orden_ok, 1);
    }
    caso(n, nombre);
}

int main(void)
{
    struct est e;

    objclient_init(rutas, GEN_MAX_HANDLES, gen_objects_query);
    flujo();
    consultas();
    redibujo();
    una_peticion();
    sin_cambio();
    una_celda();
    tty_largo();
    io_pantalla();
    errores();
    diagnostico();
    teclado();
    peor_caso();
    teclas();
    carga(14, "humano", H6S_CARGA_HUMANO + 1u, 1);
    carga(15, "linea", H6S_CARGA_LINEA + 1u, 0);
    leer(&e);
    kal42_puts("H6S med total peticiones=");
    kal42_put_dec(e.pet);
    kal42_puts(" com1=");
    kal42_put_dec(e.com1);
    kal42_puts(" rafaga_max=");
    kal42_put_dec(e.rafaga);
    kal42_puts(" ocupado_max_us=");
    kal42_put_dec(e.ocupado);
    kal42_puts(" redibujos=");
    kal42_put_dec(e.red);
    kal42_puts("\n");
    *(volatile uint32_t *)H6S_DIR_FALLO = 0;   /* ends the process: the fault h6stest waits for */
    return 0;
}
