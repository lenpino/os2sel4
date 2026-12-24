/*
 * Host tests of lib/consola (Spec H8, R2; D-306, D-307): the outputs get the
 * active session and are all called in order, with the smallest count and
 * any failure joined; the inputs of a terminal and the neutral events go to
 * the queue of the active session; with several sessions the router follows
 * the active one and leaves the others untouched. The output to a device of
 * cells (Spec H8, R3; D-308): only the cells that differ from the shadow are
 * written, with the attribute as it is, and the cursor only when it moves.
 * Spec H10, H10d (D-348, rule 1 of section 2): the break key.
 */

#include <stdint.h>
#include <string.h>

#include "celdas.h"
#include "consola.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

/* A fake output backend: it records its calls and answers what it is told. */
struct falsa {
    uint32_t llamadas_directo, llamadas_dibujar;
    struct textses *sesion;           /* session of the last call */
    const char *donde;
    uint8_t datos[16];
    uint32_t n;
    struct consola_res res;           /* answer */
    uint32_t *orden;                  /* shared counter: order of the calls */
    uint32_t turno;                   /* value of orden at the last call */
    int usa_dibujar;                  /* draws with textses_dibujar, as the serial backend */
    uint32_t emitidos;
};

static void contar(void *arg, const uint8_t *p, uint32_t n)
{
    (void)p;
    ((struct falsa *)arg)->emitidos += n;
}

static struct consola_res directo(void *ctx, struct textses *s, const uint8_t *p, uint32_t n, const char *donde)
{
    struct falsa *f = ctx;

    f->llamadas_directo++;
    f->sesion = s;
    f->donde = donde;
    f->n = n < sizeof f->datos ? n : sizeof f->datos;
    memcpy(f->datos, p, f->n);
    f->turno = ++*f->orden;
    return f->res;
}

static struct consola_res dibujar(void *ctx, struct textses *s, const char *donde)
{
    struct falsa *f = ctx;

    f->llamadas_dibujar++;
    f->sesion = s;
    f->donde = donde;
    f->turno = ++*f->orden;
    if (f->usa_dibujar)
        textses_dibujar(s, contar, f);
    return f->res;
}

static uint32_t orden;
static struct falsa fa, fb, fc;
static const struct consola_salida sa = { &fa, directo, dibujar };
static const struct consola_salida sb = { &fb, directo, dibujar };
static const struct consola_salida sc = { &fc, directo, dibujar };
static struct textses ses[2];
static struct consola c;

static void preparar(void)
{
    orden = 0;
    memset(&fa, 0, sizeof fa);
    memset(&fb, 0, sizeof fb);
    memset(&fc, 0, sizeof fc);
    fa.orden = fb.orden = fc.orden = &orden;
    textses_init(&ses[0]);
    textses_init(&ses[1]);
}

static struct consola_res res(uint32_t enviados, int falla)
{
    struct consola_res r;

    r.enviados = enviados;
    r.falla = falla;
    return r;
}

/* One backend, as the CI images: its answer passes through unchanged. */
static void una_salida(void)
{
    static const struct consola_salida *const una[] = { &sa };
    struct consola_res r;

    preparar();
    consola_init(&c, ses, 1, una, 1);
    CHECK(consola_activa(&c) == &ses[0]);
    fa.res = res(5, 0);
    r = consola_directo(&c, (const uint8_t *)"hola!", 5, "io.write");
    CHECK_EQ(r.enviados, 5);
    CHECK_EQ(r.falla, 0);
    CHECK_EQ(fa.llamadas_directo, 1);
    CHECK(fa.sesion == &ses[0]);
    CHECK(fa.n == 5 && memcmp(fa.datos, "hola!", 5) == 0);
    CHECK(strcmp(fa.donde, "io.write") == 0);
    fa.res = res(3, 1);
    r = consola_directo(&c, (const uint8_t *)"abcde", 5, "console.write");
    CHECK_EQ(r.enviados, 3);
    CHECK_EQ(r.falla, 1);
    fa.res = res(0, 0);
    r = consola_dibujar(&c, "text.tty");
    CHECK_EQ(r.enviados, 0);
    CHECK_EQ(r.falla, 0);
    CHECK_EQ(fa.llamadas_dibujar, 1);
    CHECK(strcmp(fa.donde, "text.tty") == 0);
    fa.res = res(7, 1);
    r = consola_dibujar(&c, "text.tty");
    CHECK_EQ(r.enviados, 7);
    CHECK_EQ(r.falla, 1);
    CHECK_EQ(fa.llamadas_directo, 2);
    CHECK_EQ(fa.llamadas_dibujar, 2);
}

/* Several backends: all of them, in order, even after a failure; the
 * smallest count; any failure. */
static void varias_salidas(void)
{
    static const struct consola_salida *const tres[] = { &sa, &sb, &sc };
    struct consola_res r;

    preparar();
    consola_init(&c, ses, 1, tres, 3);
    fa.res = res(9, 0);
    fb.res = res(4, 1);
    fc.res = res(6, 0);
    r = consola_directo(&c, (const uint8_t *)"x", 1, "d");
    CHECK_EQ(r.enviados, 4);
    CHECK_EQ(r.falla, 1);
    CHECK(fa.turno == 1 && fb.turno == 2 && fc.turno == 3);
    CHECK(fa.sesion == &ses[0] && fb.sesion == &ses[0] && fc.sesion == &ses[0]);
    CHECK(fc.n == 1 && fc.datos[0] == 'x');

    /* The first failure does not stop the others; the smallest may be first. */
    fa.res = res(2, 1);
    fb.res = res(8, 0);
    fc.res = res(3, 0);
    r = consola_dibujar(&c, "e");
    CHECK_EQ(r.enviados, 2);
    CHECK_EQ(r.falla, 1);
    CHECK(fa.turno == 4 && fb.turno == 5 && fc.turno == 6);
    CHECK(strcmp(fc.donde, "e") == 0);

    /* The smallest last; no failure. */
    fa.res = res(8, 0);
    fb.res = res(8, 0);
    fc.res = res(1, 0);
    r = consola_dibujar(&c, "f");
    CHECK_EQ(r.enviados, 1);
    CHECK_EQ(r.falla, 0);
    /* A count of 0 is the smallest too. */
    fa.res = res(0, 0);
    fb.res = res(5, 0);
    fc.res = res(5, 0);
    r = consola_directo(&c, (const uint8_t *)"y", 1, "g");
    CHECK_EQ(r.enviados, 0);
    CHECK_EQ(r.falla, 0);
    /* The last one fails alone. */
    fa.res = res(5, 0);
    fb.res = res(5, 0);
    fc.res = res(5, 1);
    r = consola_directo(&c, (const uint8_t *)"z", 1, "h");
    CHECK_EQ(r.enviados, 5);
    CHECK_EQ(r.falla, 1);
}

/* A backend that draws with textses_dibujar: the session it gets is the one
 * that changed; in stream mode nothing is emitted (as the serial backend). */
static void dibujo_de_la_sesion(void)
{
    static const struct consola_salida *const una[] = { &sa };

    preparar();
    consola_init(&c, ses, 1, una, 1);
    fa.usa_dibujar = 1;
    textses_escribir(&ses[0], (const uint8_t *)"abc", 3);
    consola_dibujar(&c, "io.write");
    CHECK_EQ(fa.emitidos, 0);             /* stream mode */
    CHECK_EQ(textses_vio_tty(&ses[0], (const uint8_t *)"Z", 1), TEXTSES_OK);
    consola_dibujar(&c, "text.tty");
    CHECK(fa.emitidos > textses_prefijo_largo);   /* the first full redraw */
    fa.emitidos = 0;
    consola_dibujar(&c, "text.tty");
    CHECK_EQ(fa.emitidos, 0);             /* nothing pending */
}

static int sacar(struct textses *s, uint8_t c0, uint8_t scan, uint16_t estado, uint8_t no_caracter, uint64_t ms)
{
    struct textses_tecla t;

    return textses_tecla_sacar(s, &t) && t.caracter == c0 && t.scan == scan && t.estado == estado &&
           t.no_caracter == no_caracter && t.tiempo == ms;
}

/* The inputs go to the queue of the active session, in order, with the rules
 * of lib/textses (D-309, 3). */
static void entradas(void)
{
    static const struct consola_salida *const una[] = { &sa };
    struct textses_tecla f5 = { 0x00, 0x3F, 1, 0x0000, 11 };
    struct textses_tecla t;
    uint32_t i;

    preparar();
    consola_init(&c, ses, 1, una, 1);
    consola_entrada_terminal(&c, (const uint8_t *)"a", 1, 10);
    consola_entrada_tecla(&c, &f5);
    consola_entrada_terminal(&c, (const uint8_t *)"\x1b[", 2, 12);
    consola_entrada_tecla(&c, &f5);
    consola_entrada_terminal(&c, (const uint8_t *)"A", 1, 13);
    CHECK(sacar(&ses[0], 'a', 0x1E, 0, 0, 10));
    CHECK(sacar(&ses[0], 0x00, 0x3F, 0, 1, 11));
    CHECK(sacar(&ses[0], 0x00, 0x3F, 0, 1, 11));
    CHECK(sacar(&ses[0], 0xE0, 0x48, 0, 1, 13));
    CHECK(!textses_tecla_ver(&ses[0], &t));
    /* Full queue: lost and counted from both inputs. */
    for (i = 0; i < TEXTSES_COLA; i++)
        consola_entrada_tecla(&c, &f5);
    consola_entrada_tecla(&c, &f5);
    consola_entrada_terminal(&c, (const uint8_t *)"b", 1, 14);
    CHECK_EQ(ses[0].teclas_perdidas, 2);
    CHECK_EQ(ses[0].cola_n, TEXTSES_COLA);
    /* No output was called by an input. */
    CHECK_EQ(fa.llamadas_directo + fa.llamadas_dibujar, 0);
}

/* Two sessions (D-306): the router follows the active one. */
static void sesion_activa(void)
{
    static const struct consola_salida *const dos[] = { &sa, &sb };
    struct textses_tecla f6 = { 0x00, 0x40, 1, 0x0000, 21 };
    struct textses_tecla t;

    preparar();
    consola_init(&c, ses, 2, dos, 2);
    CHECK(consola_activa(&c) == &ses[0]);
    c.activa = 1;
    CHECK(consola_activa(&c) == &ses[1]);
    consola_entrada_terminal(&c, (const uint8_t *)"q", 1, 20);
    consola_entrada_tecla(&c, &f6);
    CHECK(!textses_tecla_ver(&ses[0], &t));
    CHECK(sacar(&ses[1], 'q', 0x10, 0, 0, 20));
    CHECK(sacar(&ses[1], 0x00, 0x40, 0, 1, 21));
    consola_dibujar(&c, "x");
    CHECK(fa.sesion == &ses[1] && fb.sesion == &ses[1]);
    consola_directo(&c, (const uint8_t *)"r", 1, "y");
    CHECK(fa.sesion == &ses[1] && fb.sesion == &ses[1]);
    c.activa = 0;
    consola_entrada_terminal(&c, (const uint8_t *)"w", 1, 22);
    CHECK(sacar(&ses[0], 'w', 0x11, 0, 0, 22));
    CHECK(!textses_tecla_ver(&ses[1], &t));
    consola_dibujar(&c, "z");
    CHECK(fa.sesion == &ses[0] && fb.sesion == &ses[0]);
}

/* --- Device of cells (celdas.c) ------------------------------------------------- */

#define CENTINELA 0xA5u

static struct consola_celdas cel;
static uint8_t dev[TEXTSES_CELDAS * 2u];

/* Every cell of the device equals the session. */
static int igual_a_sesion(const struct textses *s)
{
    uint32_t i;

    for (i = 0; i < TEXTSES_CELDAS; i++)
        if (dev[i * 2u] != s->celda[i].c || dev[i * 2u + 1u] != s->celda[i].a)
            return 0;
    return 1;
}

static void poner(struct textses *s, uint32_t f, uint32_t k, uint8_t c, uint8_t a)
{
    s->celda[f * TEXTSES_COLUMNAS + k].c = c;
    s->celda[f * TEXTSES_COLUMNAS + k].a = a;
}

/* The first update writes every cell whatever the device had; then only the
 * cells that changed. A byte changed behind the backend in a cell that did
 * not change is not rewritten: the comparison is with the shadow. */
static void celdas_diferencias(void)
{
    uint32_t i;

    textses_init(&ses[0]);
    memset(dev, CENTINELA, sizeof dev);
    consola_celdas_init(&cel);
    CHECK_EQ(consola_celdas_actualizar(&cel, &ses[0], dev), TEXTSES_CELDAS);
    CHECK(igual_a_sesion(&ses[0]));
    CHECK_EQ(consola_celdas_actualizar(&cel, &ses[0], dev), 0);

    /* One character, one attribute only, and the first and last cells. */
    poner(&ses[0], 3, 7, 'Q', ses[0].celda[3 * TEXTSES_COLUMNAS + 7].a);
    poner(&ses[0], 9, 1, ses[0].celda[9 * TEXTSES_COLUMNAS + 1].c, 0x4E);
    poner(&ses[0], 0, 0, 'a', 0x07);
    poner(&ses[0], TEXTSES_FILAS - 1u, TEXTSES_COLUMNAS - 1u, 'z', 0x70);
    dev[(10 * TEXTSES_COLUMNAS + 10) * 2u] = CENTINELA;   /* behind the backend, unchanged cell */
    CHECK_EQ(consola_celdas_actualizar(&cel, &ses[0], dev), 4);
    CHECK_EQ(dev[(3 * TEXTSES_COLUMNAS + 7) * 2u], 'Q');
    CHECK_EQ(dev[(9 * TEXTSES_COLUMNAS + 1) * 2u + 1u], 0x4E);
    CHECK_EQ(dev[(TEXTSES_CELDAS - 1u) * 2u], 'z');
    CHECK_EQ(dev[(TEXTSES_CELDAS - 1u) * 2u + 1u], 0x70);
    CHECK_EQ(dev[(10 * TEXTSES_COLUMNAS + 10) * 2u], CENTINELA);

    /* The attribute as it is: bit 7 included (D-308). */
    for (i = 0; i < 256; i++)
        poner(&ses[0], 20, i % TEXTSES_COLUMNAS, (uint8_t)i, (uint8_t)i);
    consola_celdas_actualizar(&cel, &ses[0], dev);
    CHECK_EQ(dev[(20 * TEXTSES_COLUMNAS + 15) * 2u + 1u], 255);    /* 255 % 80 = 15, written last */
    CHECK_EQ(dev[(20 * TEXTSES_COLUMNAS + 15) * 2u], 255);

    /* A whole screen that changed: every cell. */
    for (i = 0; i < TEXTSES_CELDAS; i++) {
        ses[0].celda[i].c = (uint8_t)('A' + i % 26u);
        ses[0].celda[i].a = (uint8_t)(i % 2u ? 0xFEu : 0xFFu);
    }
    dev[(10 * TEXTSES_COLUMNAS + 10) * 2u] = ses[0].celda[10 * TEXTSES_COLUMNAS + 10].c;
    CHECK_EQ(consola_celdas_actualizar(&cel, &ses[0], dev), TEXTSES_CELDAS);
    CHECK(igual_a_sesion(&ses[0]));

    /* A new init forgets the shadow: every cell again. */
    consola_celdas_init(&cel);
    CHECK_EQ(consola_celdas_actualizar(&cel, &ses[0], dev), TEXTSES_CELDAS);
}

/* The cursor: row × columns + column, reported only when it moves. */
static void celdas_cursor(void)
{
    uint32_t pos = 12345;

    textses_init(&ses[0]);
    consola_celdas_init(&cel);
    CHECK(consola_celdas_cursor(&cel, &ses[0], &pos));    /* unknown: always written once */
    CHECK_EQ(pos, 0);
    CHECK(!consola_celdas_cursor(&cel, &ses[0], &pos));
    CHECK_EQ(textses_vio_poner_cursor(&ses[0], 12, 34), TEXTSES_OK);
    CHECK(consola_celdas_cursor(&cel, &ses[0], &pos));
    CHECK_EQ(pos, 12u * TEXTSES_COLUMNAS + 34u);
    CHECK(!consola_celdas_cursor(&cel, &ses[0], &pos));
    CHECK_EQ(textses_vio_poner_cursor(&ses[0], TEXTSES_FILAS - 1u, TEXTSES_COLUMNAS - 1u), TEXTSES_OK);
    CHECK(consola_celdas_cursor(&cel, &ses[0], &pos));
    CHECK_EQ(pos, TEXTSES_CELDAS - 1u);
    /* Same column, next row: a different position. */
    CHECK_EQ(textses_vio_poner_cursor(&ses[0], 0, TEXTSES_COLUMNAS - 1u), TEXTSES_OK);
    CHECK(consola_celdas_cursor(&cel, &ses[0], &pos));
    CHECK_EQ(pos, TEXTSES_COLUMNAS - 1u);
    CHECK_EQ(textses_vio_poner_cursor(&ses[0], 1, 0), TEXTSES_OK);
    CHECK(consola_celdas_cursor(&cel, &ses[0], &pos));
    CHECK_EQ(pos, TEXTSES_COLUMNAS);
    /* A known position forgotten by the backend (a failed write) is written again. */
    cel.cursor = CONSOLA_CELDAS_CURSOR_DESCONOCIDO;
    CHECK(consola_celdas_cursor(&cel, &ses[0], &pos));
    CHECK_EQ(pos, TEXTSES_COLUMNAS);
}

/* --- Break key (Spec H10, H10d) ---------------------------------------------------- */

static uint32_t notified, notified_server;

static void notify(void *ctx, uint32_t server)
{
    CHECK(ctx == &notified);
    notified++;
    notified_server = server;
}

static void break_key(void)
{
    static const struct consola_salida *const una[] = { &sa };
    static struct consola_break b;
    struct textses_tecla ctrl_c = { 0x03, 0x2E, 0, 0x0004, 20 };
    struct textses_tecla t;
    uint32_t count, session;

    /* Without a subscriber, console delivers the key 0x03 (with os2
     * subscribed it is a signal, D-348): the key event 0x03 enters the
     * queue, and the translator drops the byte 0x03 of the terminal. */
    preparar();
    consola_init(&c, ses, 1, una, 1);
    consola_break_init(&c, &b, notify, &notified);
    notified = 0;
    consola_entrada_tecla(&c, &ctrl_c);
    consola_entrada_terminal(&c, (const uint8_t *)"\x03", 1, 21);
    CHECK(sacar(&ses[0], 0x03, 0x2E, 0x0004, 0, 20));
    CHECK(!textses_tecla_ver(&ses[0], &t));
    CHECK_EQ(ses[0].secuencias_descartadas, 1);
    CHECK_EQ(notified, 0);
    CHECK_EQ(consola_break_take(&c, 7, &count, &session), -1);
    /* Subscribed: neither enters the queue; each one is counted and
     * notified at once; the bytes around it go on in order. */
    consola_break_subscribe(&c, 7, 1);
    consola_entrada_terminal(&c, (const uint8_t *)"a\x03" "b", 3, 22);
    consola_entrada_tecla(&c, &ctrl_c);
    CHECK_EQ(notified, 2);
    CHECK_EQ(notified_server, 7);
    CHECK(sacar(&ses[0], 'a', 0x1E, 0, 0, 22));
    CHECK(sacar(&ses[0], 'b', 0x30, 0, 0, 22));
    CHECK(!textses_tecla_ver(&ses[0], &t));
    /* Only the subscriber takes; the count starts again from 0. */
    CHECK_EQ(consola_break_take(&c, 8, &count, &session), -1);
    CHECK_EQ(consola_break_take(&c, 7, &count, &session), 0);
    CHECK_EQ(count, 2);
    CHECK_EQ(session, 0);
    CHECK_EQ(consola_break_take(&c, 7, &count, &session), 0);
    CHECK_EQ(count, 0);
    /* Another server cannot end the subscription; the subscriber can. */
    consola_break_subscribe(&c, 8, 0);
    consola_entrada_tecla(&c, &ctrl_c);
    CHECK_EQ(notified, 3);
    consola_break_subscribe(&c, 7, 0);
    consola_entrada_tecla(&c, &ctrl_c);
    CHECK_EQ(notified, 3);
    CHECK(sacar(&ses[0], 0x03, 0x2E, 0x0004, 0, 20));
    /* A new subscriber replaces the old one, and the old count is dropped. */
    consola_break_subscribe(&c, 7, 1);
    consola_entrada_tecla(&c, &ctrl_c);
    consola_break_subscribe(&c, 9, 1);
    CHECK_EQ(consola_break_take(&c, 9, &count, &session), 0);
    CHECK_EQ(count, 0);
    CHECK_EQ(consola_break_take(&c, 7, &count, &session), -1);
    /* A router without break state: the key always enters the queue. */
    preparar();
    consola_init(&c, ses, 1, una, 1);
    consola_break_subscribe(&c, 7, 1);
    consola_entrada_tecla(&c, &ctrl_c);
    CHECK(sacar(&ses[0], 0x03, 0x2E, 0x0004, 0, 20));
}

int main(void)
{
    PRUEBA(una_salida);
    PRUEBA(varias_salidas);
    PRUEBA(dibujo_de_la_sesion);
    PRUEBA(entradas);
    PRUEBA(sesion_activa);
    PRUEBA(celdas_diferencias);
    PRUEBA(celdas_cursor);
    PRUEBA(break_key);
    return PRUEBA_FIN();
}
