/*
 * Host tests of lib/textses (Spec H6, R4): every row of «Lo observado en R1»
 * of docs/specs/H6.md, the closed list of ANSI sequences and the unknown
 * ones, the wrap at the last column and the scroll at the last row, the mode
 * machine of decision 3, the drawing of changed regions checked with a
 * decoder of the closed list that rebuilds the screen, and every key of
 * decision 7 with the unknown and cut sequences.
 */

#include <stdint.h>
#include <string.h>

#include "prueba.h"
#include "textses.h"

int prueba_fallas;
int prueba_checks;

#define FONDO 0x1Eu

static struct textses s;

/* Like the probe: row r filled with 'a' + r and FONDO; cursor at (f, c). */
static void fondo(uint32_t f, uint32_t c, int ansi)
{
    uint32_t r, k;

    textses_init(&s);
    for (r = 0; r < TEXTSES_FILAS; r++)
        for (k = 0; k < TEXTSES_COLUMNAS; k++) {
            s.celda[r * TEXTSES_COLUMNAS + k].c = (uint8_t)('a' + r % 26);
            s.celda[r * TEXTSES_COLUMNAS + k].a = FONDO;
        }
    s.fila = f;
    s.col = c;
    textses_vio_poner_ansi(&s, ansi);
}

static void tty(const char *t, uint32_t n)
{
    textses_escribir(&s, (const uint8_t *)t, n);
}

#define TTY(t) tty(t, sizeof t - 1)

/* Character and attribute of a cell as 0xCCAA. */
static unsigned cel(uint32_t f, uint32_t c)
{
    return (unsigned)s.celda[f * TEXTSES_COLUMNAS + c].c << 8 | s.celda[f * TEXTSES_COLUMNAS + c].a;
}

#define CURSOR(f, c)                                                          \
    do {                                                                      \
        CHECK_EQ(s.fila, (f));                                                \
        CHECK_EQ(s.col, (c));                                                 \
    } while (0)

/* Attribute of the written cells: ANSI (0x07) when on, the cell's own when off. */
static unsigned atr(int ansi)
{
    return ansi ? TEXTSES_ATRIBUTO_NORMAL : FONDO;
}

/* «Controles»: the same with ANSI on and off, but for the attribute. */
static void controles(void)
{
    int ansi;

    for (ansi = 1; ansi >= 0; ansi--) {
        unsigned a = atr(ansi);

        fondo(2, 5, ansi);
        TTY("ab\rc");
        CHECK_EQ(cel(2, 0), 'c' << 8 | a);
        CHECK_EQ(cel(2, 5), 'a' << 8 | a);
        CHECK_EQ(cel(2, 6), 'b' << 8 | a);
        CURSOR(2, 1);

        fondo(2, 5, ansi);
        TTY("ab\nc");
        CHECK_EQ(cel(3, 7), 'c' << 8 | a);
        CHECK_EQ(cel(3, 0), 'd' << 8 | FONDO);
        CURSOR(3, 8);

        fondo(2, 5, ansi);
        TTY("ab\r\nc");
        CHECK_EQ(cel(3, 0), 'c' << 8 | a);

        /* Tabs from columns 0, 3, 7 and 8: x at 8, 8, 8 and 16. */
        {
            static const uint32_t desde[] = { 0, 3, 7, 8 }, x[] = { 8, 8, 8, 16 };
            uint32_t i, k;

            for (i = 0; i < 4; i++) {
                fondo(2, desde[i], ansi);
                TTY("\tx");
                for (k = desde[i]; k < x[i]; k++)
                    CHECK_EQ(cel(2, k), ' ' << 8 | a);
                CHECK_EQ(cel(2, x[i]), 'x' << 8 | a);
                CURSOR(2, x[i] + 1);
            }
        }
        fondo(2, 77, ansi);
        TTY("\tx");
        CHECK_EQ(cel(2, 77), ' ' << 8 | a);
        CHECK_EQ(cel(2, 79), ' ' << 8 | a);
        CHECK_EQ(cel(3, 0), 'x' << 8 | a);
        CURSOR(3, 1);

        fondo(3, 0, ansi);
        TTY("\bx");
        CHECK_EQ(cel(2, 79), 'x' << 8 | a);
        CURSOR(3, 0);

        fondo(2, 1, ansi);                 /* from column 1: column 0 */
        TTY("\bx");
        CHECK_EQ(cel(2, 0), 'x' << 8 | a);
        fondo(1, 0, ansi);                 /* from row 1: the last column of row 0 */
        TTY("\bx");
        CHECK_EQ(cel(0, 79), 'x' << 8 | a);
        fondo(0, 0, ansi);                 /* at (0, 0): stays (not observed) */
        TTY("\bx");
        CHECK_EQ(cel(0, 0), 'x' << 8 | a);

        fondo(2, 5, ansi);
        TTY("abc\bx");
        CHECK_EQ(cel(2, 7), 'x' << 8 | a);
        CURSOR(2, 8);

        fondo(2, 5, ansi);
        TTY("a\ab");
        CHECK_EQ(cel(2, 6), 'b' << 8 | a);
        CHECK_EQ(cel(2, 7), 'c' << 8 | FONDO);
        CURSOR(2, 7);

        fondo(2, 5, ansi);
        tty("a\0b", 3);
        CHECK_EQ(cel(2, 6), 0x00u << 8 | a);
        CHECK_EQ(cel(2, 7), 'b' << 8 | a);

        fondo(2, 5, ansi);
        TTY("a\x1b" "b");
        if (ansi) {
            CHECK_EQ(cel(2, 6), 'b' << 8 | a);
            CURSOR(2, 7);
        } else {
            CHECK_EQ(cel(2, 6), 0x1Bu << 8 | a);
            CHECK_EQ(cel(2, 7), 'b' << 8 | a);
        }

        fondo(3, 79, ansi);
        TTY("XY");
        CHECK_EQ(cel(3, 79), 'X' << 8 | a);
        CHECK_EQ(cel(4, 0), 'Y' << 8 | a);
        CURSOR(4, 1);
    }
}

/* «Última celda» and «LF en la última fila»: the screen goes up one row;
 * «Atributo»: the new row takes the attribute of ANSI when it is on, and the
 * attribute of column 0 of the last row before the scroll when it is off. */
static void desplazamiento(void)
{
    int ansi;
    uint32_t k;

    for (ansi = 1; ansi >= 0; ansi--) {
        unsigned nueva = ansi ? TEXTSES_ATRIBUTO_NORMAL : FONDO;

        fondo(24, 79, ansi);
        TTY("XY");
        CHECK_EQ(cel(0, 0), 'b' << 8 | FONDO);
        CHECK_EQ(cel(23, 79), 'X' << 8 | atr(ansi));
        CHECK_EQ(cel(24, 0), 'Y' << 8 | (ansi ? TEXTSES_ATRIBUTO_NORMAL : FONDO));
        for (k = 1; k < TEXTSES_COLUMNAS; k++)
            CHECK_EQ(cel(24, k), ' ' << 8 | nueva);
        CURSOR(24, 1);

        fondo(24, 5, ansi);
        TTY("a\nb");
        CHECK_EQ(cel(23, 5), 'a' << 8 | atr(ansi));
        CHECK_EQ(cel(24, 6), 'b' << 8 | nueva);
        CHECK_EQ(cel(24, 0), ' ' << 8 | nueva);
        CURSOR(24, 7);
    }

    /* Case atr_*: one attribute per row, 0x6B in column 0 and 0x5A in the
     * last column of the last row. */
    for (ansi = 1; ansi >= 0; ansi--) {
        uint32_t r, i;

        for (i = 0; i < 2; i++) {
            fondo(24, i == 0 ? 79 : 5, ansi);
            for (r = 0; r < TEXTSES_FILAS; r++)
                for (k = 0; k < TEXTSES_COLUMNAS; k++)
                    s.celda[r * TEXTSES_COLUMNAS + k].a = (uint8_t)(0x10 + r);
            s.celda[24 * TEXTSES_COLUMNAS].a = 0x6B;
            s.celda[24 * TEXTSES_COLUMNAS + 79].a = 0x5A;
            if (i == 0)
                TTY("XY");
            else
                TTY("a\nb");
            for (k = i == 0 ? 1 : 7; k < TEXTSES_COLUMNAS; k++)
                CHECK_EQ(s.celda[24 * TEXTSES_COLUMNAS + k].a, ansi ? 0x07u : 0x6Bu);
            CHECK_EQ(s.celda[23 * TEXTSES_COLUMNAS].a, 0x6Bu);
            CHECK_EQ(s.celda[23 * TEXTSES_COLUMNAS + 79].a, i == 0 ? (ansi ? 0x07u : 0x5Au) : 0x5Au);
        }
    }
}

/* «Secuencias ANSI» with ANSI on, from (2, 5) (2, 10 for K). */
static void secuencias(void)
{
    uint32_t k;

    fondo(2, 5, 1);
    TTY("\x1b[mZ");
    CHECK_EQ(cel(2, 5), 'Z' << 8 | 0x07u);
    CURSOR(2, 6);
    fondo(2, 5, 1);
    TTY("\x1b[1mZ");
    CHECK_EQ(cel(2, 5), 'Z' << 8 | 0x0Fu);
    fondo(2, 5, 1);
    TTY("\x1b[1;31mZ");
    CHECK_EQ(cel(2, 5), 'Z' << 8 | 0x0Cu);
    fondo(2, 5, 1);
    TTY("\x1b[99mZ");
    CHECK_EQ(cel(2, 5), 'Z' << 8 | 0x07u);

    fondo(2, 5, 1);
    TTY("\x1b[HZ");
    CHECK_EQ(cel(0, 0), 'Z' << 8 | 0x07u);
    CURSOR(0, 1);
    fondo(2, 5, 1);
    TTY("\x1b[5HZ");
    CHECK_EQ(cel(4, 0), 'Z' << 8 | 0x07u);
    fondo(2, 5, 1);
    TTY("\x1b[5;10HZ");
    CHECK_EQ(cel(4, 9), 'Z' << 8 | 0x07u);
    CURSOR(4, 10);
    fondo(2, 5, 1);
    TTY("\x1b[5;10fZ");
    CHECK_EQ(cel(4, 9), 'Z' << 8 | 0x07u);
    fondo(2, 5, 1);
    TTY("\x1b[99;199HZ");
    CHECK_EQ(cel(23, 79), 'Z' << 8 | 0x07u);
    CURSOR(24, 0);

    {
        static const char *const ed[] = { "\x1b[JZ", "\x1b[2JZ", "\x1b[2;3JZ", "\x1b[99JZ" };
        static const char *const el[] = { "\x1b[KZ", "\x1b[0KZ", "\x1b[1;2KZ", "\x1b[99KZ" };
        uint32_t i;

        for (i = 0; i < 4; i++) {
            fondo(2, 5, 1);
            tty(ed[i], (uint32_t)strlen(ed[i]));
            CHECK_EQ(cel(0, 0), 'Z' << 8 | 0x07u);
            CHECK_EQ(cel(0, 1), ' ' << 8 | 0x07u);
            CHECK_EQ(cel(24, 79), ' ' << 8 | 0x07u);
            CURSOR(0, 1);
            fondo(2, 10, 1);
            tty(el[i], (uint32_t)strlen(el[i]));
            CHECK_EQ(cel(2, 9), 'c' << 8 | FONDO);
            CHECK_EQ(cel(2, 10), 'Z' << 8 | 0x07u);
            for (k = 11; k < TEXTSES_COLUMNAS; k++)
                CHECK_EQ(cel(2, k), ' ' << 8 | 0x07u);
            CHECK_EQ(cel(3, 0), 'd' << 8 | FONDO);
            CURSOR(2, 11);
        }
    }

    /* Parameters: one sequence after another, an empty first one, more than
     * TEXTSES_ANSI_PARAMS (the rest is dropped) and values over 9999. */
    fondo(2, 5, 1);
    TTY("\x1b[1m\x1b[31mZ");
    CHECK_EQ(cel(2, 5), 'Z' << 8 | 0x0Cu);
    fondo(2, 5, 1);
    TTY("\x1b[1m\x1b[mZ");
    CHECK_EQ(cel(2, 5), 'Z' << 8 | 0x07u);
    fondo(2, 5, 1);
    TTY("\x1b[;5HZ");
    CHECK_EQ(cel(0, 4), 'Z' << 8 | 0x07u);
    fondo(2, 5, 1);
    TTY("\x1b[1;1;1;1;1;1;1;1;31mZ");
    CHECK_EQ(cel(2, 5), 'Z' << 8 | 0x0Fu);
    fondo(2, 5, 1);
    TTY("\x1b[1;1;1;1;1;1;1;31mZ");
    CHECK_EQ(cel(2, 5), 'Z' << 8 | 0x0Cu);
    /* The ninth parameter must not touch the rest of the session (mode). */
    fondo(2, 5, 1);
    CHECK_EQ(textses_vio_poner_cursor(&s, 2, 5), TEXTSES_OK);
    TTY("\x1b[1;1;1;1;1;1;1;1;1;1;1;31mZ");
    CHECK_EQ(s.modo, TEXTSES_PANTALLA);
    CHECK_EQ(cel(2, 5), 'Z' << 8 | 0x0Fu);
    fondo(2, 5, 1);
    TTY("\x1b[65537;3HZ");
    CHECK_EQ(cel(24, 2), 'Z' << 8 | 0x07u);   /* 9999, clipped to row 25 (a wrap of 16 bits gives row 1) */
    CURSOR(24, 3);

    /* Unknown final byte: the parameters go, the byte is written. */
    fondo(2, 5, 1);
    TTY("\x1b[5zZ");
    CHECK_EQ(cel(2, 5), 'z' << 8 | 0x07u);
    CHECK_EQ(cel(2, 6), 'Z' << 8 | 0x07u);
    /* ESC[?7h: dropped whole. */
    fondo(2, 5, 1);
    TTY("\x1b[?7hZ");
    CHECK_EQ(cel(2, 5), 'Z' << 8 | 0x07u);
    CURSOR(2, 6);
    /* Cut at the end of a write: completed by the next one. */
    fondo(2, 5, 1);
    TTY("ab\x1b[1;3");
    CURSOR(2, 7);
    TTY("1mZ");
    CHECK_EQ(cel(2, 7), 'Z' << 8 | 0x0Cu);
    CURSOR(2, 8);

    /* ANSI off: every byte is a character, ESC included. */
    fondo(2, 5, 0);
    TTY("\x1b[mZ");
    CHECK_EQ(cel(2, 5), 0x1Bu << 8 | FONDO);
    CHECK_EQ(cel(2, 6), '[' << 8 | FONDO);
    CHECK_EQ(cel(2, 7), 'm' << 8 | FONDO);
    CHECK_EQ(cel(2, 8), 'Z' << 8 | FONDO);
    CURSOR(2, 9);
}

/* «Contrato de las funciones»: VioSetCurPos, VioWrtCharStr, VioWrtCellStr,
 * VioReadCellStr and VioScrollUp. */
static void vio(void)
{
    static const uint8_t celdas[] = { 'A', 0x4F, 'B', 0x2F, 'C', 0x5F };
    static const uint8_t x[2] = { 'x', 0x4E };
    uint8_t b[64];
    uint32_t cb, f, c, k;

    fondo(1, 1, 1);
    CHECK_EQ(textses_vio_poner_cursor(&s, 25, 0), TEXTSES_FILA);
    CHECK_EQ(textses_vio_poner_cursor(&s, 0, 80), TEXTSES_COLUMNA);
    CHECK_EQ(textses_vio_poner_cursor(&s, 0xFFFF, 0), TEXTSES_FILA);
    CHECK_EQ(textses_vio_poner_cursor(&s, 0, 0xFFFF), TEXTSES_COLUMNA);
    textses_vio_cursor(&s, &f, &c);
    CHECK_EQ(f, 1);
    CHECK_EQ(c, 1);
    CHECK_EQ(textses_vio_poner_cursor(&s, 24, 79), TEXTSES_OK);
    CURSOR(24, 79);

    /* Characters across the end of a row, and at the end of the screen. */
    fondo(1, 1, 1);
    CHECK_EQ(textses_vio_caracteres(&s, (const uint8_t *)"ABCDE", 5, 2, 77), TEXTSES_OK);
    CHECK_EQ(cel(2, 79), 'C' << 8 | FONDO);
    CHECK_EQ(cel(3, 0), 'D' << 8 | FONDO);
    CHECK_EQ(cel(3, 1), 'E' << 8 | FONDO);
    CURSOR(1, 1);
    fondo(1, 1, 1);
    CHECK_EQ(textses_vio_caracteres(&s, (const uint8_t *)"ABCDE", 5, 24, 77), TEXTSES_OK);
    CHECK_EQ(cel(24, 79), 'C' << 8 | FONDO);
    CHECK_EQ(cel(0, 0), 'a' << 8 | FONDO);
    CHECK_EQ(textses_vio_caracteres(&s, (const uint8_t *)"A", 1, 25, 0), TEXTSES_FILA);
    CHECK_EQ(textses_vio_caracteres(&s, (const uint8_t *)"A", 1, 0, 80), TEXTSES_COLUMNA);

    fondo(1, 1, 1);
    CHECK_EQ(textses_vio_celdas(&s, celdas, 6, 4, 78), TEXTSES_OK);
    CHECK_EQ(cel(4, 78), 'A' << 8 | 0x4Fu);
    CHECK_EQ(cel(4, 79), 'B' << 8 | 0x2Fu);
    CHECK_EQ(cel(5, 0), 'C' << 8 | 0x5Fu);
    CURSOR(1, 1);
    fondo(1, 1, 1);
    CHECK_EQ(textses_vio_celdas(&s, celdas, 5, 5, 0), TEXTSES_OK);   /* odd: 2 cells */
    CHECK_EQ(cel(5, 1), 'B' << 8 | 0x2Fu);
    CHECK_EQ(cel(5, 2), 'f' << 8 | FONDO);
    fondo(1, 1, 1);
    CHECK_EQ(textses_vio_celdas(&s, celdas, 6, 24, 78), TEXTSES_OK);  /* cut, no scroll */
    CHECK_EQ(cel(24, 79), 'B' << 8 | 0x2Fu);
    CHECK_EQ(cel(0, 0), 'a' << 8 | FONDO);

    fondo(1, 1, 1);
    cb = 8;
    CHECK_EQ(textses_vio_leer(&s, b, &cb, 2, 0), TEXTSES_OK);
    CHECK_EQ(cb, 8);
    CHECK_EQ(b[0], 'c');
    CHECK_EQ(b[1], FONDO);
    cb = 7;
    CHECK_EQ(textses_vio_leer(&s, b, &cb, 2, 0), TEXTSES_OK);
    CHECK_EQ(cb, 6);
    cb = 0;
    CHECK_EQ(textses_vio_leer(&s, b, &cb, 2, 0), TEXTSES_OK);
    CHECK_EQ(cb, 0);
    cb = 8;
    CHECK_EQ(textses_vio_leer(&s, b, &cb, 2, 78), TEXTSES_OK);
    CHECK_EQ(b[4], 'd');                                           /* next row */
    cb = 20;
    CHECK_EQ(textses_vio_leer(&s, b, &cb, 24, 78), TEXTSES_OK);
    CHECK_EQ(cb, 4);
    cb = 8;
    CHECK_EQ(textses_vio_leer(&s, b, &cb, 25, 0), TEXTSES_FILA);
    CHECK_EQ(cb, 8);

    /* Scroll of an inner rectangle (1, 1)-(3, 5). */
    fondo(1, 1, 1);
    CHECK_EQ(textses_vio_desplazar(&s, 1, 1, 3, 5, 1, x), TEXTSES_OK);
    CHECK_EQ(cel(1, 1), 'c' << 8 | FONDO);
    CHECK_EQ(cel(2, 5), 'd' << 8 | FONDO);
    CHECK_EQ(cel(3, 1), 'x' << 8 | 0x4Eu);
    CHECK_EQ(cel(3, 6), 'd' << 8 | FONDO);
    CHECK_EQ(cel(1, 0), 'b' << 8 | FONDO);
    fondo(1, 1, 1);
    CHECK_EQ(textses_vio_desplazar(&s, 1, 1, 3, 5, 0, x), TEXTSES_OK);
    CHECK_EQ(cel(3, 1), 'd' << 8 | FONDO);
    CHECK_EQ(s.modo, TEXTSES_FLUJO);                                /* nothing changed */
    fondo(1, 1, 1);
    CHECK_EQ(textses_vio_desplazar(&s, 1, 1, 3, 5, 0xFFFF, x), TEXTSES_OK);
    CHECK_EQ(cel(1, 1), 'x' << 8 | 0x4Eu);
    CHECK_EQ(cel(3, 5), 'x' << 8 | 0x4Eu);
    fondo(1, 1, 1);
    CHECK_EQ(textses_vio_desplazar(&s, 0, 0, 0xFFFF, 0xFFFF, 1, x), TEXTSES_OK);
    CHECK_EQ(cel(0, 0), 'b' << 8 | FONDO);
    for (k = 0; k < TEXTSES_COLUMNAS; k++)
        CHECK_EQ(cel(24, k), 'x' << 8 | 0x4Eu);
    fondo(1, 1, 1);
    CHECK_EQ(textses_vio_desplazar(&s, 5, 0, 2, 10, 1, x), TEXTSES_FILA);
    CHECK_EQ(textses_vio_desplazar(&s, 0, 10, 3, 2, 1, x), TEXTSES_COLUMNA);   /* not observed */
    CHECK_EQ(textses_vio_desplazar(&s, 0, 5, 3, 5, 1, x), TEXTSES_OK);         /* one column */
    CHECK_EQ(cel(3, 5), 'x' << 8 | 0x4Eu);
    CHECK_EQ(cel(0, 5), 'b' << 8 | FONDO);
    fondo(1, 1, 1);
    CHECK_EQ(cel(0, 2), 'a' << 8 | FONDO);
    CHECK_EQ(textses_vio_desplazar(&s, 25, 0, 27, 10, 1, x), TEXTSES_OK);   /* clipped to row 24 */
    CHECK_EQ(cel(24, 10), 'x' << 8 | 0x4Eu);
    CHECK_EQ(cel(24, 11), 'y' << 8 | FONDO);
    CHECK_EQ(cel(23, 0), 'x' << 8 | FONDO);
}

/* Decision 3: stream until the first VIO call that changes the screen or
 * the cursor; then screen, for good. */
static uint8_t salida[1 << 16];
static uint32_t largo_salida;

static void juntar(void *arg, const uint8_t *p, uint32_t n)
{
    (void)arg;
    if (largo_salida + n <= sizeof salida) {
        memcpy(salida + largo_salida, p, n);
        largo_salida += n;
    }
}

static void dibujar(void)
{
    largo_salida = 0;
    textses_dibujar(&s, juntar, NULL);
}

static void modos(void)
{
    uint8_t b[4];
    uint32_t cb = 4, f, c;
    static const uint8_t x[2] = { 'x', 0x07 };

    textses_init(&s);
    CHECK_EQ(s.modo, TEXTSES_FLUJO);
    TTY("hola\r\n");                         /* io.write: still stream */
    CHECK_EQ(s.modo, TEXTSES_FLUJO);
    CHECK_EQ(cel(0, 0), 'h' << 8 | 0x07u);   /* but the buffer follows it */
    dibujar();
    CHECK_EQ(largo_salida, 0);               /* nothing is drawn in stream */
    textses_vio_cursor(&s, &f, &c);
    CHECK_EQ(textses_vio_leer(&s, b, &cb, 0, 0), TEXTSES_OK);
    textses_vio_poner_ansi(&s, 0);
    textses_vio_poner_ansi(&s, 1);
    CHECK_EQ(textses_vio_poner_cursor(&s, 30, 0), TEXTSES_FILA);
    CHECK_EQ(textses_vio_desplazar(&s, 0, 0, 3, 3, 0, x), TEXTSES_OK);
    CHECK_EQ(textses_vio_tty(&s, b, 0), TEXTSES_OK);
    CHECK_EQ(s.modo, TEXTSES_FLUJO);         /* queries, ANSI and failures do not count */
    CHECK_EQ(textses_vio_poner_cursor(&s, 3, 4), TEXTSES_OK);
    CHECK_EQ(s.modo, TEXTSES_PANTALLA);
    dibujar();
    CHECK(largo_salida > textses_prefijo_largo);
    CHECK_EQ(memcmp(salida, textses_prefijo, textses_prefijo_largo), 0);
    TTY("x");
    dibujar();
    CHECK(memcmp(salida, textses_prefijo, textses_prefijo_largo) != 0);   /* the prefix only once */
    CHECK_EQ(s.modo, TEXTSES_PANTALLA);

    /* Each switching call. */
    {
        uint32_t i;

        for (i = 0; i < 4; i++) {
            textses_init(&s);
            if (i == 0)
                textses_vio_tty(&s, (const uint8_t *)"a", 1);
            else if (i == 1)
                textses_vio_caracteres(&s, (const uint8_t *)"a", 1, 0, 0);
            else if (i == 2)
                textses_vio_celdas(&s, x, 2, 0, 0);
            else
                textses_vio_desplazar(&s, 0, 0, 3, 3, 1, x);
            CHECK_EQ(s.modo, TEXTSES_PANTALLA);
        }
    }
}

/* Decoder of the closed list (ESC[0m, ESC[2J, ESC[f;cH, ESC[...m and
 * printable ASCII): rebuilds the screen that the terminal shows. */
static struct textses_celda pantalla[TEXTSES_CELDAS];
static uint32_t pf, pc;
static uint8_t patr;

static uint8_t vga(uint32_t ansi)
{
    return (uint8_t)(((ansi & 1u) << 2) | (ansi & 2u) | ((ansi & 4u) >> 2));
}

static int decodificar(const uint8_t *p, uint32_t n)
{
    uint32_t i = 0, k;

    while (i < n) {
        uint32_t par[8], np = 0, v = 0, hay = 0;
        uint8_t fin;

        if (p[i] != 0x1B) {
            if (p[i] < 0x20 || p[i] > 0x7E || pf >= TEXTSES_FILAS || pc >= TEXTSES_COLUMNAS)
                return 0;
            pantalla[pf * TEXTSES_COLUMNAS + pc].c = p[i];
            pantalla[pf * TEXTSES_COLUMNAS + pc].a = patr;
            pc++;
            i++;
            continue;
        }
        if (i + 1 >= n || p[i + 1] != '[')
            return 0;
        for (i += 2; i < n && ((p[i] >= '0' && p[i] <= '9') || p[i] == ';'); i++) {
            if (p[i] == ';') {
                par[np++] = v;
                v = 0;
                hay = 0;
            } else {
                v = v * 10 + (p[i] - '0');
                hay = 1;
            }
            if (np >= 7)
                return 0;
        }
        if (hay || np)
            par[np++] = v;
        if (i >= n)
            return 0;
        fin = p[i++];
        if (fin == 'H') {
            if (np != 2 || par[0] < 1 || par[1] < 1)
                return 0;
            pf = par[0] - 1;
            pc = par[1] - 1;
        } else if (fin == 'J') {
            if (np != 1 || par[0] != 2)
                return 0;
            for (k = 0; k < TEXTSES_CELDAS; k++) {
                pantalla[k].c = ' ';
                pantalla[k].a = patr;
            }
        } else if (fin == 'm') {
            for (k = 0; k < np; k++) {
                if (par[k] == 0)
                    patr = 0x07;
                else if (par[k] == 1)
                    patr |= 0x08;
                else if (par[k] == 5)
                    patr |= 0x80;
                else if (par[k] >= 30 && par[k] <= 37)
                    patr = (uint8_t)((patr & ~0x07u) | vga(par[k] - 30));
                else if (par[k] >= 40 && par[k] <= 47)
                    patr = (uint8_t)((patr & ~0x70u) | vga(par[k] - 40) << 4);
                else
                    return 0;
            }
        } else {
            return 0;
        }
    }
    return 1;
}

/* The decoded screen and cursor equal the buffer (non-ASCII drawn as '?'). */
static int igual_al_buffer(void)
{
    uint32_t k;

    for (k = 0; k < TEXTSES_CELDAS; k++) {
        uint8_t c = s.celda[k].c >= 0x20 && s.celda[k].c <= 0x7E ? s.celda[k].c : '?';

        if (pantalla[k].c != c || pantalla[k].a != s.celda[k].a)
            return 0;
    }
    return pf == s.fila && pc == s.col;
}

static void dibujo(void)
{
    static const uint8_t celdas[] = { 'A', 0x4F, 'B', 0x2F, 'C', 0xDF, 0x00, 0x1E };
    static const uint8_t x[2] = { 0xB0, 0x4E };
    uint32_t i, completo;

    memset(pantalla, 0, sizeof pantalla);
    patr = 0;
    pf = pc = 0;
    textses_init(&s);
    TTY("antes del cambio de modo\r\n");
    dibujar();
    CHECK_EQ(largo_salida, 0);
    textses_vio_celdas(&s, celdas, sizeof celdas, 10, 78);
    TTY("\x1b[1;31mrojo\x1b[0m normal\x1b[5;10H");
    dibujar();
    completo = largo_salida;
    CHECK(decodificar(salida, largo_salida));
    CHECK(igual_al_buffer());

    /* A small change: only its region. */
    textses_vio_caracteres(&s, (const uint8_t *)"Q", 1, 20, 40);
    dibujar();
    CHECK(largo_salida < 40);
    CHECK(decodificar(salida, largo_salida));
    CHECK(igual_al_buffer());

    /* No change: nothing. */
    dibujar();
    CHECK_EQ(largo_salida, 0);

    /* A cursor move alone: one ESC[f;cH. */
    textses_vio_poner_cursor(&s, 7, 3);
    dibujar();
    CHECK_EQ(largo_salida, 6);
    CHECK(decodificar(salida, largo_salida));
    CHECK(igual_al_buffer());

    /* A scroll redraws every row; a pseudo-random sequence of operations. */
    for (i = 0; i < 200; i++) {
        uint8_t t[3] = { (uint8_t)('a' + i % 26), (uint8_t)(i * 7), (uint8_t)'\n' };

        if (i % 5 == 0)
            textses_vio_desplazar(&s, i % 7, i % 11, 24, 79, 1 + i % 3, x);
        else if (i % 5 == 1)
            textses_vio_celdas(&s, t, 2, i % 25, (i * 13) % 80);
        else
            textses_vio_tty(&s, t, 3);
        if (i % 3 == 0) {
            dibujar();
            CHECK(decodificar(salida, largo_salida));
            CHECK(igual_al_buffer());
            CHECK(largo_salida < completo * 4);
        }
    }
    dibujar();
    CHECK(decodificar(salida, largo_salida));
    CHECK(igual_al_buffer());
}

/* D-271 (3): writing the same content again sends nothing; a changed cell
 * among equal ones sends only that cell (and the cursor). */
static void sin_cambio(void)
{
    static const uint8_t celdas[4] = { 'C', 0x1E, 'D', 0x1E };

    textses_init(&s);
    CHECK_EQ(textses_vio_poner_cursor(&s, 2, 0), TEXTSES_OK);
    CHECK_EQ(textses_vio_caracteres(&s, (const uint8_t *)"abcdef", 6, 3, 0), TEXTSES_OK);
    CHECK_EQ(textses_vio_celdas(&s, celdas, sizeof celdas, 4, 0), TEXTSES_OK);
    dibujar();
    CHECK_EQ(textses_vio_caracteres(&s, (const uint8_t *)"abcdef", 6, 3, 0), TEXTSES_OK);
    CHECK_EQ(textses_vio_celdas(&s, celdas, sizeof celdas, 4, 0), TEXTSES_OK);
    dibujar();
    CHECK_EQ(largo_salida, 0);
    /* The same character at the cursor: only the cursor moves. */
    CHECK_EQ(textses_vio_poner_cursor(&s, 3, 0), TEXTSES_OK);
    dibujar();
    TTY("a");
    dibujar();
    CHECK_EQ(largo_salida, 6);                          /* ESC[4;2H */
    CHECK_EQ(memcmp(salida, "\x1b[4;2H", 6), 0);
    /* One different cell in the middle of a rewritten run. */
    CHECK_EQ(textses_vio_caracteres(&s, (const uint8_t *)"abXdef", 6, 3, 0), TEXTSES_OK);
    dibujar();
    CHECK_EQ(largo_salida, 6 + 1 + 6);                  /* ESC[4;3H X ESC[4;2H */
    CHECK_EQ(memcmp(salida, "\x1b[4;3HX\x1b[4;2H", 13), 0);
}

/* console.write in screen mode (decision C of the IDL of R5): the next drawing
 * is a full redraw; in stream mode nothing is drawn. */
static void desalineado(void)
{
    memset(pantalla, 0, sizeof pantalla);
    patr = 0;
    pf = pc = 0;
    textses_init(&s);
    TTY("flujo");
    textses_desalinear(&s);
    dibujar();
    CHECK_EQ(largo_salida, 0);
    CHECK_EQ(textses_vio_poner_cursor(&s, 2, 2), TEXTSES_OK);
    dibujar();
    CHECK(decodificar(salida, largo_salida));
    dibujar();
    CHECK_EQ(largo_salida, 0);
    textses_desalinear(&s);
    dibujar();
    CHECK(largo_salida > textses_prefijo_largo);
    CHECK_EQ(memcmp(salida, textses_prefijo, textses_prefijo_largo), 0);
    memset(pantalla, 0, sizeof pantalla);
    CHECK(decodificar(salida, largo_salida));
    CHECK(igual_al_buffer());
    dibujar();
    CHECK_EQ(largo_salida, 0);
}

/* VioWrtTTY longer than the window (decision B of the IDL of R5): the chunks
 * arrive as separate writes and a sequence cut at the 16 KB border is
 * completed by the next chunk. */
static void tty_trozos(void)
{
    static uint8_t t[16384 + 3];
    uint32_t i;

    textses_init(&s);
    for (i = 0; i < 16384 - 5; i++)
        t[i] = 'a';
    memcpy(t + 16384 - 5, "\x1b[1;31mZ", 8);
    CHECK_EQ(textses_vio_tty(&s, t, 16384), TEXTSES_OK);
    CHECK_EQ(textses_vio_tty(&s, t + 16384, 3), TEXTSES_OK);
    CHECK_EQ(s.col, (16384 - 5) % 80 + 1);
    CHECK_EQ(cel(s.fila, s.col - 1), 'Z' << 8 | 0x0Cu);
}

/* Decision 7 and «Teclas» (observed values). */
static int sacar(uint8_t c, uint8_t scan, uint16_t estado, uint8_t no_caracter)
{
    struct textses_tecla t;

    return textses_tecla_sacar(&s, &t) && t.caracter == c && t.scan == scan && t.estado == estado &&
           t.no_caracter == no_caracter && t.tiempo == 77;
}

static void entrada(const char *p, uint32_t n)
{
    textses_entrada(&s, (const uint8_t *)p, n, 77);
}

#define ENTRADA(p) entrada(p, sizeof p - 1)

static void teclado(void)
{
    struct textses_tecla t;
    uint32_t i;

    textses_init(&s);
    ENTRADA(" !0aA~");
    CHECK(sacar(0x20, 0x39, 0x0000, 0));
    CHECK(sacar(0x21, 0x02, 0x0001, 0));
    CHECK(sacar(0x30, 0x0B, 0x0000, 0));
    CHECK(sacar(0x61, 0x1E, 0x0000, 0));
    CHECK(sacar(0x41, 0x1E, 0x0001, 0));
    CHECK(sacar(0x7E, 0x29, 0x0001, 0));
    ENTRADA("\r\x7f\b\t");
    CHECK(sacar(0x0D, 0x1C, 0, 0));
    CHECK(sacar(0x08, 0x0E, 0, 0));
    CHECK(sacar(0x08, 0x0E, 0, 0));
    CHECK(sacar(0x09, 0x0F, 0, 0));
    ENTRADA("\x1b[A\x1b[B\x1b[C\x1b[D");
    CHECK(sacar(0xE0, 0x48, 0, 1));
    CHECK(sacar(0xE0, 0x50, 0, 1));
    CHECK(sacar(0xE0, 0x4D, 0, 1));
    CHECK(sacar(0xE0, 0x4B, 0, 1));
    ENTRADA("\x1bOP\x1bOQ\x1bOR\x1bOS");
    CHECK(sacar(0x00, 0x3B, 0, 1));
    CHECK(sacar(0x00, 0x3C, 0, 1));
    CHECK(sacar(0x00, 0x3D, 0, 1));
    CHECK(sacar(0x00, 0x3E, 0, 1));
    CHECK(!textses_tecla_ver(&s, &t));

    /* Unknown sequences: dropped and counted, the next key arrives. */
    ENTRADA("\x1b[5~x\x1b[1;5Ay\x1bOZz\x1bqw\x01v\x1b[?25hu\x1b[0~\x1b[9~");
    CHECK_EQ(s.secuencias_descartadas, 8);
    CHECK(sacar('x', 0x2D, 0, 0));
    CHECK(sacar('y', 0x15, 0, 0));
    CHECK(sacar('z', 0x2C, 0, 0));
    CHECK(sacar('w', 0x11, 0, 0));
    CHECK(sacar('v', 0x2F, 0, 0));
    CHECK(sacar('u', 0x16, 0, 0));

    /* Cut sequences: completed by the next input. */
    ENTRADA("\x1b");
    CHECK(!textses_tecla_ver(&s, &t));     /* Esc alone is outside: it waits */
    ENTRADA("[");
    ENTRADA("C");
    CHECK(sacar(0xE0, 0x4D, 0, 1));
    ENTRADA("\x1bO");
    ENTRADA("S");
    CHECK(sacar(0x00, 0x3E, 0, 1));

    /* Peek does not remove; flush empties; a full queue drops and counts. */
    ENTRADA("a");
    CHECK(textses_tecla_ver(&s, &t));
    CHECK(textses_tecla_ver(&s, &t));
    textses_teclado_vaciar(&s);
    CHECK(!textses_tecla_ver(&s, &t));
    for (i = 0; i < TEXTSES_COLA + 3; i++)
        ENTRADA("a");
    CHECK_EQ(s.teclas_perdidas, 3);
    for (i = 0; i < TEXTSES_COLA; i++)
        CHECK(textses_tecla_sacar(&s, &t));
    CHECK(!textses_tecla_sacar(&s, &t));
}

/* Spec H8, R2 (D-309, 3 and 4): textses_tecla_poner uses the queue of the
 * terminal input and its rules. */
static struct textses_tecla evento(uint8_t c, uint8_t scan, uint16_t estado, uint8_t no_caracter, uint64_t ms)
{
    struct textses_tecla t = { 0, 0, 0, 0, 0 };

    t.caracter = c;
    t.scan = scan;
    t.estado = estado;
    t.no_caracter = no_caracter;
    t.tiempo = ms;
    return t;
}

static int igual(const struct textses_tecla *a, const struct textses_tecla *b)
{
    return a->caracter == b->caracter && a->scan == b->scan && a->estado == b->estado &&
           a->no_caracter == b->no_caracter && a->tiempo == b->tiempo;
}

static void tecla_poner(void)
{
    /* Insert (0xE0, 0x52) with KBDSTF_INSERT_ON; F11 (0x00, 0x85); Ctrl+c (D-316). */
    struct textses_tecla ins = evento(0xE0, 0x52, 0x0080, 1, 5);
    struct textses_tecla f11 = evento(0x00, 0x85, 0x0000, 1, 6);
    struct textses_tecla ctrl_c = evento(0x03, 0x2E, 0x0104, 0, 0x1234567890ull);
    struct textses_tecla t;
    uint32_t i;

    /* Insertion: the event comes out as it went in, without translation. */
    textses_init(&s);
    textses_tecla_poner(&s, &ins);
    CHECK_EQ(s.cola_n, 1);
    CHECK(textses_tecla_sacar(&s, &t));
    CHECK(igual(&t, &ins));
    CHECK(!textses_tecla_ver(&s, &t));
    textses_tecla_poner(&s, &ctrl_c);
    CHECK(textses_tecla_sacar(&s, &t));
    CHECK(igual(&t, &ctrl_c));              /* the 64-bit time is kept whole */

    /* Order: events and terminal bytes in the order they arrived. */
    entrada("a", 1);
    textses_tecla_poner(&s, &f11);
    entrada("b", 1);
    textses_tecla_poner(&s, &ins);
    CHECK(sacar('a', 0x1E, 0, 0));
    CHECK(textses_tecla_sacar(&s, &t));
    CHECK(igual(&t, &f11));
    CHECK(sacar('b', 0x30, 0, 0));
    CHECK(textses_tecla_sacar(&s, &t));
    CHECK(igual(&t, &ins));
    CHECK(!textses_tecla_sacar(&s, &t));

    /* Reading and peek: peek returns the first event and does not remove it. */
    textses_tecla_poner(&s, &f11);
    entrada("c", 1);
    CHECK(textses_tecla_ver(&s, &t));
    CHECK(igual(&t, &f11));
    CHECK(textses_tecla_ver(&s, &t));
    CHECK(igual(&t, &f11));
    CHECK_EQ(s.cola_n, 2);
    CHECK(textses_tecla_sacar(&s, &t));
    CHECK(igual(&t, &f11));
    CHECK(sacar('c', 0x2E, 0, 0));

    /* Flush empties the events too. */
    textses_tecla_poner(&s, &f11);
    textses_tecla_poner(&s, &ins);
    textses_teclado_vaciar(&s);
    CHECK(!textses_tecla_ver(&s, &t));

    /* Full queue: the new key is lost and counted, from either input; the
     * queue keeps the first TEXTSES_COLA in order. */
    textses_init(&s);
    for (i = 0; i < TEXTSES_COLA; i++) {
        struct textses_tecla k = evento(0x00, 0x3F, 0, 1, i);

        textses_tecla_poner(&s, &k);
    }
    CHECK_EQ(s.cola_n, TEXTSES_COLA);
    textses_tecla_poner(&s, &ins);
    entrada("a", 1);
    textses_tecla_poner(&s, &f11);
    CHECK_EQ(s.teclas_perdidas, 3);
    CHECK_EQ(s.cola_n, TEXTSES_COLA);
    for (i = 0; i < TEXTSES_COLA; i++) {
        CHECK(textses_tecla_sacar(&s, &t));
        CHECK(t.scan == 0x3F && t.tiempo == i);
    }
    CHECK(!textses_tecla_sacar(&s, &t));
    /* With room again, both inputs enqueue; the count stays. */
    textses_tecla_poner(&s, &ins);
    entrada("a", 1);
    CHECK_EQ(s.cola_n, 2);
    CHECK_EQ(s.teclas_perdidas, 3);

    /* Coexistence of COM1 and PS/2: an event between the bytes of a cut
     * terminal sequence goes in at once and does not break the sequence,
     * which ends with its next byte; nothing is dropped. */
    textses_init(&s);
    entrada("\x1b[", 2);
    textses_tecla_poner(&s, &f11);
    entrada("C", 1);
    CHECK(textses_tecla_sacar(&s, &t));
    CHECK(igual(&t, &f11));
    CHECK(sacar(0xE0, 0x4D, 0, 1));
    entrada("\x1bO", 2);
    textses_tecla_poner(&s, &ins);
    entrada("P", 1);
    CHECK(textses_tecla_sacar(&s, &t));
    CHECK(igual(&t, &ins));
    CHECK(sacar(0x00, 0x3B, 0, 1));
    /* Esc alone keeps waiting in the terminal input; an event still goes in. */
    entrada("\x1b", 1);
    textses_tecla_poner(&s, &ctrl_c);
    CHECK(textses_tecla_sacar(&s, &t));
    CHECK(igual(&t, &ctrl_c));
    entrada("xy", 2);                      /* ESC x: dropped with its x, as before */
    CHECK_EQ(s.secuencias_descartadas, 1);
    CHECK(sacar('y', 0x15, 0, 0));
    CHECK(!textses_tecla_ver(&s, &t));
    CHECK_EQ(s.teclas_perdidas, 0);
}

/*
 * D-317 (a): the terminal translator never produces the chScan of the 15 new
 * keys of H8 (Esc 0x01, F5 to F10 0x3F to 0x44, F11 0x85, F12 0x86, Home
 * 0x47, End 0x4F, PgUp 0x49, PgDn 0x51, Insert 0x52, Del 0x53). Every byte is
 * fed from each phase of the translator (text, after ESC, after ESC[, after
 * ESC O, and inside a CSI with parameters), and every pair of bytes from the
 * start; every key that comes out is checked.
 */
static int chscan_nuevo(uint8_t s)
{
    return s == 0x01 || (s >= 0x3F && s <= 0x44) || s == 0x85 || s == 0x86 || s == 0x47 || s == 0x4F ||
           s == 0x49 || s == 0x51 || s == 0x52 || s == 0x53;
}

static void chscan_serie(void)
{
    static const struct {
        const char *p;
        uint32_t n;
    } fases[] = { { "", 0 }, { "\x1b", 1 }, { "\x1b[", 2 }, { "\x1bO", 2 }, { "\x1b[1", 3 } };
    struct textses_tecla k;
    uint32_t f, b, c, teclas = 0, nuevos = 0, vistos[256] = { 0 };

    for (f = 0; f < sizeof fases / sizeof fases[0]; f++)
        for (b = 0; b < 256; b++) {
            uint8_t x = (uint8_t)b;

            textses_init(&s);
            textses_entrada(&s, (const uint8_t *)fases[f].p, fases[f].n, 0);
            textses_entrada(&s, &x, 1, 0);
            while (textses_tecla_sacar(&s, &k)) {
                teclas++;
                vistos[k.scan]++;
                nuevos += chscan_nuevo(k.scan);
            }
        }
    for (b = 0; b < 256; b++)
        for (c = 0; c < 256; c++) {
            uint8_t x[2] = { (uint8_t)b, (uint8_t)c };

            textses_init(&s);
            textses_entrada(&s, x, 2, 0);
            while (textses_tecla_sacar(&s, &k)) {
                teclas++;
                vistos[k.scan]++;
                nuevos += chscan_nuevo(k.scan);
            }
        }
    CHECK_EQ(nuevos, 0);
    CHECK(teclas > 0);
    /* The chScan that do come out: the printable table, Enter, Backspace,
     * Tab, the arrows and F1 to F4 (decision 7 of H6). */
    CHECK(vistos[0x1E] > 0 && vistos[0x1C] > 0 && vistos[0x0E] > 0 && vistos[0x0F] > 0);
    CHECK(vistos[0x48] > 0 && vistos[0x50] > 0 && vistos[0x4B] > 0 && vistos[0x4D] > 0);
    CHECK(vistos[0x3B] > 0 && vistos[0x3E] > 0);
    for (b = 0; b < 256; b++)
        if (vistos[b] != 0 && !(b >= 0x02 && b <= 0x39) && b != 0x48 && b != 0x50 && b != 0x4B && b != 0x4D &&
            !(b >= 0x3B && b <= 0x3E))
            CHECK_EQ(b, 0x100);   /* any other chScan is unexpected */
}

/* BUG-012: the busy time of a request covers all its work, from the
 * reception to the end, the keyboard operations and the answers to the
 * waiting threads after the drawing included. */
static void ocupado(void)
{
    struct textses_ocupado o = { 0, 0, 0 };

    /* A request with a drawing that ends at 3 µs and answers that end at 9 µs. */
    textses_ocupado_inicio(&o, 1000);
    textses_ocupado_fin(&o, 10000);
    CHECK_EQ(o.max_us, 9);
    /* A shorter keyboard read does not lower the maximum; a longer one raises it. */
    textses_ocupado_inicio(&o, 20000);
    textses_ocupado_fin(&o, 24000);
    CHECK_EQ(o.max_us, 9);
    textses_ocupado_inicio(&o, 30000);
    textses_ocupado_fin(&o, 55000);
    CHECK_EQ(o.max_us, 25);
    /* A second fin, or a fin without inicio, changes nothing. */
    textses_ocupado_fin(&o, 900000);
    CHECK_EQ(o.max_us, 25);
    /* A clock that goes back counts 0; a huge window saturates. */
    textses_ocupado_inicio(&o, 5000);
    textses_ocupado_fin(&o, 4000);
    CHECK_EQ(o.max_us, 25);
    textses_ocupado_inicio(&o, 0);
    textses_ocupado_fin(&o, 0xFFFFFFFFFFFFFFFFull);
    CHECK_EQ(o.max_us, 0xFFFFFFFFu);
}

/* BUG-011: the count of parameters saturates; separators past
 * TEXTSES_ANSI_PARAMS never change the parameters already taken. */
static void separadores(char *b, uint32_t *n, uint32_t k)
{
    while (k--)
        b[(*n)++] = ';';
}

static void parametros_largos(void)
{
    static char b[400];
    uint32_t n;

    /* ESC[3;7 + 300 separators + 9H: the cursor goes to row 3, column 7. */
    fondo(10, 10, 1);
    n = 0;
    memcpy(b, "\x1b[3;7", 5);
    n = 5;
    separadores(b, &n, 300);
    memcpy(b + n, "9HZ", 3);
    tty(b, n + 3);
    CHECK_EQ(cel(2, 6), 'Z' << 8 | 0x07u);
    CURSOR(2, 7);
    /* ESC[34 + 255 separators + 1m: the eight parameters kept are 34 and
     * seven zeros, so the attribute ends normal; the count must not wrap to
     * one parameter of 341. */
    fondo(2, 5, 1);
    TTY("\x1b[44m");
    memcpy(b, "\x1b[34", 4);
    n = 4;
    separadores(b, &n, 255);
    memcpy(b + n, "1mZ", 3);
    tty(b, n + 3);
    CHECK_EQ(cel(2, 5), 'Z' << 8 | 0x07u);
    /* The same with 300 separators. */
    fondo(2, 5, 1);
    TTY("\x1b[44m");
    n = 4;
    separadores(b, &n, 300);
    memcpy(b + n, "1mZ", 3);
    tty(b, n + 3);
    CHECK_EQ(cel(2, 5), 'Z' << 8 | 0x07u);
}

/* BUG-010 (decision 7 of H6; ECMA-48): an unknown CSI is dropped whole, up to
 * its final byte (0x40 to 0x7E), and counted once; no key of it reaches the
 * queue, whatever parameter (0x30 to 0x3F) or intermediate (0x20 to 0x2F)
 * bytes it holds. */
static void csi_desconocida(void)
{
    struct textses_tecla t;

    textses_init(&s);
    ENTRADA("\x1b[1:2A");
    CHECK(!textses_tecla_ver(&s, &t));
    CHECK_EQ(s.secuencias_descartadas, 1);
    ENTRADA("\x1b[>1c\x1b[1;2:3B\x1b[<0;1;2M\x1b[ q\x1b[1$q\x1b[=5h\x1b[2 @");
    CHECK(!textses_tecla_ver(&s, &t));
    CHECK_EQ(s.secuencias_descartadas, 8);
    /* The key after each one arrives, and an arrow without parameters still works. */
    ENTRADA("\x1b[1:2Ax\x1b[A");
    CHECK(sacar('x', 0x2D, 0, 0));
    CHECK(sacar(0xE0, 0x48, 0, 1));
    CHECK(!textses_tecla_ver(&s, &t));
    CHECK_EQ(s.secuencias_descartadas, 9);
    /* Cut between two inputs: completed by the next one. */
    ENTRADA("\x1b[1:");
    ENTRADA("2A");
    CHECK(!textses_tecla_ver(&s, &t));
    CHECK_EQ(s.secuencias_descartadas, 10);
}

/* The 66 rows of the sweep of ESC[...m of 14 November 2026
 * (docs/investigacion/s0/2026-11-14c/VIOKBD-VENTANA.TXT, sgr_*): from
 * ESC[0m, «ESC[<p>mZ» leaves Z with this attribute. */
static void sgr_barrido(void)
{
    static const struct {
        const char *p;
        unsigned atr;
    } filas[] = {
        { "0", 0x07u },
        { "1", 0x0Fu },
        { "2", 0x07u },
        { "3", 0x07u },
        { "4", 0x01u },
        { "5", 0x87u },
        { "6", 0x07u },
        { "7", 0x70u },
        { "8", 0x00u },
        { "9", 0x07u },
        { "10", 0x07u },
        { "11", 0x07u },
        { "12", 0x07u },
        { "13", 0x07u },
        { "14", 0x07u },
        { "15", 0x07u },
        { "16", 0x07u },
        { "17", 0x07u },
        { "18", 0x07u },
        { "19", 0x07u },
        { "20", 0x07u },
        { "21", 0x07u },
        { "22", 0x07u },
        { "23", 0x07u },
        { "24", 0x07u },
        { "25", 0x07u },
        { "26", 0x07u },
        { "27", 0x07u },
        { "28", 0x07u },
        { "29", 0x07u },
        { "30", 0x00u },
        { "31", 0x04u },
        { "32", 0x02u },
        { "33", 0x06u },
        { "34", 0x01u },
        { "35", 0x05u },
        { "36", 0x03u },
        { "37", 0x07u },
        { "38", 0x07u },
        { "39", 0x07u },
        { "40", 0x07u },
        { "41", 0x47u },
        { "42", 0x27u },
        { "43", 0x67u },
        { "44", 0x17u },
        { "45", 0x57u },
        { "46", 0x37u },
        { "47", 0x77u },
        { "48", 0x07u },
        { "49", 0x07u },
        { "1;31", 0x0Cu },
        { "31;44", 0x14u },
        { "37;40", 0x07u },
        { "30;47", 0x70u },
        { "1;32;45", 0x5Au },
        { "7;31", 0x74u },
        { "31;7", 0x70u },
        { "5;1;36;41", 0xCBu },
        { "0;33", 0x06u },
        { "1;0;34", 0x01u },
        { "8;32", 0x02u },
        { "1;5;7", 0xF8u },
        { "44;1", 0x1Fu },
        { "39;49", 0x07u },
        { "2;31", 0x04u },
        { "22;1", 0x0Fu },
    };
    char sec[32];
    uint32_t i, n;

    for (i = 0; i < sizeof filas / sizeof filas[0]; i++) {
        fondo(2, 5, 1);
        n = (uint32_t)strlen(filas[i].p);
        sec[0] = 0x1B;
        sec[1] = '[';
        memcpy(sec + 2, filas[i].p, n);
        sec[n + 2] = 'm';
        sec[n + 3] = 'Z';
        tty(sec, n + 4);
        CHECK_EQ(cel(2, 5), 'Z' << 8 | filas[i].atr);
    }
}

/* Scan codes of the table (observed with KEYB US) and the US shift state. */
static void imprimibles(void)
{
    static const struct {
        char c;
        uint8_t scan;
        uint16_t estado;
    } filas[] = {
        { '@', 0x03, 1 }, { '$', 0x05, 1 }, { '_', 0x0C, 1 }, { '-', 0x0C, 0 }, { '9', 0x0A, 0 },
        { '/', 0x35, 0 }, { '?', 0x35, 1 }, { '[', 0x1A, 0 }, { '}', 0x1B, 1 }, { '\\', 0x2B, 0 },
        { 'q', 0x10, 0 }, { 'Z', 0x2C, 1 }, { 'm', 0x32, 0 },
        /* The nine of the KM9 run (15 November 2026). */
        { '"', 0x28, 1 }, { '#', 0x04, 1 }, { '\'', 0x28, 0 }, { '+', 0x0D, 1 }, { ':', 0x27, 1 },
        { ';', 0x27, 0 }, { '=', 0x0D, 0 }, { '`', 0x29, 0 }, { '|', 0x2B, 1 },
    };
    struct textses_tecla t;
    uint32_t i;
    char c;

    textses_init(&s);
    for (i = 0; i < sizeof filas / sizeof filas[0]; i++) {
        entrada(&filas[i].c, 1);
        CHECK(sacar((uint8_t)filas[i].c, filas[i].scan, filas[i].estado, 0));
    }
    /* All 95 have an observed scan code. */
    for (c = 0x20; c <= 0x7E; c++) {
        entrada(&c, 1);
        CHECK(textses_tecla_sacar(&s, &t));
        CHECK(t.caracter == (uint8_t)c && t.scan != 0);
    }
}

int main(void)
{
    PRUEBA(controles);
    PRUEBA(desplazamiento);
    PRUEBA(secuencias);
    PRUEBA(vio);
    PRUEBA(modos);
    PRUEBA(dibujo);
    PRUEBA(teclado);
    PRUEBA(tecla_poner);
    PRUEBA(chscan_serie);
    PRUEBA(sgr_barrido);
    PRUEBA(csi_desconocida);
    PRUEBA(parametros_largos);
    PRUEBA(ocupado);
    PRUEBA(imprimibles);
    PRUEBA(sin_cambio);
    PRUEBA(desalineado);
    PRUEBA(tty_trozos);
    return PRUEBA_FIN();
}
