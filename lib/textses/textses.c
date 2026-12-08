/*
 * Pure core of the text session (Spec H6, R4). See textses.h. Every rule
 * cites the row of «Lo observado en R1» of docs/specs/H6.md that fixes it;
 * «not observed» marks a choice of os2sel4 where the probe saw nothing.
 */

#include "textses.h"

#define ESC 0x1Bu

/* --- Cells and changed regions -------------------------------------------------- */

static struct textses_celda *celda(struct textses *s, uint32_t fila, uint32_t col)
{
    return &s->celda[fila * TEXTSES_COLUMNAS + col];
}

/* Columns [desde, hasta) of the row changed. */
static void marcar(struct textses *s, uint32_t fila, uint32_t desde, uint32_t hasta)
{
    if (s->desde[fila] == s->hasta[fila]) {
        s->desde[fila] = (uint8_t)desde;
        s->hasta[fila] = (uint8_t)hasta;
        return;
    }
    if (desde < s->desde[fila])
        s->desde[fila] = (uint8_t)desde;
    if (hasta > s->hasta[fila])
        s->hasta[fila] = (uint8_t)hasta;
}

static void marcar_todo(struct textses *s)
{
    uint32_t f;

    for (f = 0; f < TEXTSES_FILAS; f++)
        marcar(s, f, 0, TEXTSES_COLUMNAS);
}

void textses_init(struct textses *s)
{
    uint32_t i;

    for (i = 0; i < TEXTSES_CELDAS; i++) {
        s->celda[i].c = ' ';
        s->celda[i].a = TEXTSES_ATRIBUTO_NORMAL;
    }
    for (i = 0; i < TEXTSES_FILAS; i++)
        s->desde[i] = s->hasta[i] = 0;
    s->fila = s->col = 0;
    s->ansi_activo = 1;                    /* «VioGetAnsi al empezar»: 1 */
    s->atributo = TEXTSES_ATRIBUTO_NORMAL;
    s->ansi.fase = 0;
    s->modo = TEXTSES_FLUJO;
    s->prefijo = 0;
    s->cursor_movido = 0;
    s->atr_terminal = 0xFFFFu;
    s->cola_ini = s->cola_n = 0;
    s->teclas_perdidas = 0;
    s->secuencias_descartadas = 0;
    s->entrada_fase = 0;
}

/* --- TTY ---------------------------------------------------------------------------- */

/*
 * The screen goes up one row. The new row is filled with blanks: with ANSI
 * on, in the attribute of ANSI; with ANSI off, in the attribute of column 0 of
 * the last row before the scroll («Atributo», case atr_*).
 */
static void subir_pantalla(struct textses *s)
{
    uint8_t a = s->ansi_activo ? s->atributo : celda(s, TEXTSES_FILAS - 1, 0)->a;
    uint32_t i;

    for (i = 0; i < TEXTSES_CELDAS - TEXTSES_COLUMNAS; i++)
        s->celda[i] = s->celda[i + TEXTSES_COLUMNAS];
    for (; i < TEXTSES_CELDAS; i++) {
        s->celda[i].c = ' ';
        s->celda[i].a = a;
    }
    marcar_todo(s);
}

static void bajar_fila(struct textses *s)
{
    if (s->fila + 1 < TEXTSES_FILAS) {
        s->fila++;
        return;
    }
    subir_pantalla(s);
}

/*
 * A character at the cursor: with ANSI on it takes the attribute of ANSI;
 * with ANSI off the cell keeps its own («Atributo»). From the last column the
 * cursor goes to column 0 of the next row, and past the last cell the screen
 * scrolls at once («Última columna», «Última celda», ESC[99;199H).
 */
static void poner(struct textses *s, uint8_t c)
{
    struct textses_celda *x = celda(s, s->fila, s->col);

    x->c = c;
    if (s->ansi_activo)
        x->a = s->atributo;
    marcar(s, s->fila, s->col, s->col + 1);
    if (++s->col < TEXTSES_COLUMNAS)
        return;
    s->col = 0;
    bajar_fila(s);
}

static void control_o_caracter(struct textses *s, uint8_t b)
{
    uint32_t n;

    switch (b) {
    case '\r':                     /* «CR»: column 0 */
        s->col = 0;
        break;
    case '\n':                     /* «LF»: one row down, same column */
        bajar_fila(s);
        break;
    case '\b':                     /* «Retroceso»: not destructive; from column 0 */
        if (s->col > 0) {          /* to the last column of the row above */
            s->col--;
        } else if (s->fila > 0) {  /* at (0, 0): stays (not observed) */
            s->fila--;
            s->col = TEXTSES_COLUMNAS - 1;
        }
        break;
    case '\t':                     /* «Tabulación»: blanks up to the next multiple of 8 */
        for (n = 8 - s->col % 8; n > 0; n--)
            poner(s, ' ');
        break;
    case 0x07:                     /* «Campana»: nothing */
        break;
    default:                       /* NUL is written («NUL»); other controls too (not observed) */
        poner(s, b);
        break;
    }
    s->cursor_movido = 1;
}

/*
 * ESC[...m (decision 1 of R4): attribute = (attribute & ~mask) | value, one
 * parameter after another. Sweep of VIOKBD of 14 November 2026
 * (docs/investigacion/s0/2026-11-14c/; docs/fuentes.md, «ESC[...m en
 * ArcaOS»): 0 normal; 1 intensity; 5 blink; 7 reverse, which leaves
 * foreground 0 and background 7 and keeps bits 3 and 7 (7;31 0x74, 31;7 0x70,
 * 1;5;7 0xF8); 30 to 37 foreground and 40 to 47 background with the VGA
 * colour. 4 and 8 were seen only from 0x07 (0x01 and 0x00): the row keeps the
 * narrowest mask that gives that (inference). Any other parameter (2, 3, 6, 9
 * to 29, 38, 39, 48, 49, 99) does not change the attribute.
 */
static const struct {
    uint16_t param;
    uint8_t mask, valor;
} sgr[] = {
    { 0, 0xFF, TEXTSES_ATRIBUTO_NORMAL },
    { 1, 0x08, 0x08 },
    { 4, 0x07, 0x01 },
    { 5, 0x80, 0x80 },
    { 7, 0x77, 0x70 },
    { 8, 0x07, 0x00 },
    { 30, 0x07, 0x00 }, { 31, 0x07, 0x04 }, { 32, 0x07, 0x02 }, { 33, 0x07, 0x06 },
    { 34, 0x07, 0x01 }, { 35, 0x07, 0x05 }, { 36, 0x07, 0x03 }, { 37, 0x07, 0x07 },
    { 40, 0x70, 0x00 }, { 41, 0x70, 0x40 }, { 42, 0x70, 0x20 }, { 43, 0x70, 0x60 },
    { 44, 0x70, 0x10 }, { 45, 0x70, 0x50 }, { 46, 0x70, 0x30 }, { 47, 0x70, 0x70 },
};

static void aplicar_sgr(struct textses *s, uint16_t p)
{
    uint32_t i;

    for (i = 0; i < sizeof sgr / sizeof sgr[0]; i++) {
        if (sgr[i].param == p) {
            s->atributo = (uint8_t)((s->atributo & ~sgr[i].mask) | sgr[i].valor);
            return;
        }
    }
}

static uint32_t recortar(uint16_t v, uint32_t max)
{
    if (v == 0)
        return 1;
    return v > max ? max : v;
}

static void borrar(struct textses *s, uint32_t desde, uint32_t hasta)
{
    uint32_t i;

    for (i = desde; i < hasta; i++) {
        s->celda[i].c = ' ';
        s->celda[i].a = s->atributo;
    }
}

/* Final byte b of ESC[ with the parameters of s->ansi. */
static void ejecutar(struct textses *s, uint8_t b)
{
    struct textses_ansi *a = &s->ansi;
    uint32_t i;

    if (a->privada)                /* ESC[?7h: dropped whole */
        return;
    switch (b) {
    case 'm':
        if (a->n == 0)
            aplicar_sgr(s, 0);     /* ESC[m: 0x07 */
        for (i = 0; i < a->n; i++)
            aplicar_sgr(s, a->p[i]);
        break;
    case 'H':                      /* rows and columns from 1; none is 1; */
    case 'f':                      /* larger values are clipped */
        s->fila = recortar(a->n > 0 ? a->p[0] : 0, TEXTSES_FILAS) - 1;
        s->col = recortar(a->n > 1 ? a->p[1] : 0, TEXTSES_COLUMNAS) - 1;
        s->cursor_movido = 1;
        break;
    case 'J':                      /* any J: the whole screen, cursor home */
        borrar(s, 0, TEXTSES_CELDAS);
        marcar_todo(s);
        s->fila = s->col = 0;
        s->cursor_movido = 1;
        break;
    case 'K':                      /* any K: up to the end of the row */
        borrar(s, s->fila * TEXTSES_COLUMNAS + s->col, (s->fila + 1) * TEXTSES_COLUMNAS);
        marcar(s, s->fila, s->col, TEXTSES_COLUMNAS);
        break;
    default:                       /* ESC[5z: the parameters go, the final byte */
        poner(s, b);               /* is written (other bytes: not observed) */
        s->cursor_movido = 1;
        break;
    }
}

/* One byte through the interpreter; its state survives between writes
 * («cortada»). */
static void byte_tty(struct textses *s, uint8_t b)
{
    struct textses_ansi *a = &s->ansi;

    if (!s->ansi_activo) {         /* ANSI off: every byte, ESC included */
        control_o_caracter(s, b);
        return;
    }
    switch (a->fase) {
    case 0:
        if (b == ESC)
            a->fase = 1;
        else
            control_o_caracter(s, b);
        return;
    case 1:
        if (b == '[') {
            a->fase = 2;
            a->privada = 0;
            a->n = 0;
            a->hay_digito = 0;
            a->p[0] = 0;
            return;
        }
        a->fase = 0;               /* «ESC suelta»: ESC goes, the byte stays */
        byte_tty(s, b);
        return;
    default:
        break;
    }
    if (b >= '0' && b <= '9') {
        if (a->n == 0)
            a->n = 1;
        if (a->n <= TEXTSES_ANSI_PARAMS) {
            uint32_t v = a->p[a->n - 1] * 10u + (b - '0');

            a->p[a->n - 1] = (uint16_t)(v > 9999u ? 9999u : v);
        }
        a->hay_digito = 1;
        return;
    }
    if (b == ';') {
        if (a->n == 0)
            a->n = 1;              /* ESC[;5H: the first one is missing */
        if (a->n < TEXTSES_ANSI_PARAMS)
            a->p[a->n] = 0;
        /* Saturates one past the limit (BUG-011): a count that wraps would
         * let the digits that follow change a parameter already taken. */
        if (a->n <= TEXTSES_ANSI_PARAMS)
            a->n++;
        return;
    }
    if (b == '?' && a->n == 0 && !a->privada) {
        a->privada = 1;
        return;
    }
    if (a->n > TEXTSES_ANSI_PARAMS)
        a->n = TEXTSES_ANSI_PARAMS;
    a->fase = 0;
    ejecutar(s, b);
}

void textses_escribir(struct textses *s, const uint8_t *p, uint32_t n)
{
    uint32_t i;

    for (i = 0; i < n; i++)
        byte_tty(s, p[i]);
}

/* --- VIO ----------------------------------------------------------------------------- */

/* Decision 3: the first VIO call that changes the screen or the cursor. */
static void a_pantalla(struct textses *s)
{
    if (s->modo == TEXTSES_PANTALLA)
        return;
    s->modo = TEXTSES_PANTALLA;
    s->prefijo = 1;
}

enum textses_estado textses_vio_tty(struct textses *s, const uint8_t *p, uint32_t n)
{
    textses_escribir(s, p, n);
    if (n > 0)
        a_pantalla(s);
    return TEXTSES_OK;
}

/* Rows are checked before columns (not observed with both out of range). */
static enum textses_estado posicion(uint32_t fila, uint32_t col)
{
    if (fila >= TEXTSES_FILAS)
        return TEXTSES_FILA;
    if (col >= TEXTSES_COLUMNAS)
        return TEXTSES_COLUMNA;
    return TEXTSES_OK;
}

enum textses_estado textses_vio_poner_cursor(struct textses *s, uint32_t fila, uint32_t col)
{
    enum textses_estado e = posicion(fila, col);

    if (e != TEXTSES_OK)           /* the cursor does not change */
        return e;
    s->fila = fila;
    s->col = col;
    s->cursor_movido = 1;
    a_pantalla(s);
    return TEXTSES_OK;
}

void textses_vio_cursor(const struct textses *s, uint32_t *fila, uint32_t *col)
{
    *fila = s->fila;
    *col = s->col;
}

/*
 * n characters, or cb / 2 cells, from (fila, col) in reading order: the rest
 * of a row goes on the next one, and the end of the screen cuts the write,
 * without scrolling; the cursor does not move («VioWrtCharStr y
 * VioWrtCellStr»). An odd last byte of the cells is dropped.
 */
static enum textses_estado escribir_en(struct textses *s, const uint8_t *p, uint32_t n, uint32_t fila,
                                       uint32_t col, int celdas)
{
    enum textses_estado e = posicion(fila, col);
    uint32_t i, inicio = fila * TEXTSES_COLUMNAS + col, cuenta = celdas ? n / 2 : n;

    if (e != TEXTSES_OK)
        return e;
    if (cuenta > TEXTSES_CELDAS - inicio)
        cuenta = TEXTSES_CELDAS - inicio;
    for (i = 0; i < cuenta; i++) {
        uint32_t k = inicio + i;

        s->celda[k].c = celdas ? p[2 * i] : p[i];
        if (celdas)
            s->celda[k].a = p[2 * i + 1];
        marcar(s, k / TEXTSES_COLUMNAS, k % TEXTSES_COLUMNAS, k % TEXTSES_COLUMNAS + 1);
    }
    if (cuenta > 0)
        a_pantalla(s);
    return TEXTSES_OK;
}

enum textses_estado textses_vio_caracteres(struct textses *s, const uint8_t *p, uint32_t n, uint32_t fila,
                                           uint32_t col)
{
    return escribir_en(s, p, n, fila, col, 0);
}

enum textses_estado textses_vio_celdas(struct textses *s, const uint8_t *p, uint32_t cb, uint32_t fila,
                                       uint32_t col)
{
    return escribir_en(s, p, cb, fila, col, 1);
}

/* An odd cb is rounded down, the read goes on the next row and the end of
 * the screen cuts it; on a range error *cb does not change («VioReadCellStr»;
 * the column check is not observed). */
enum textses_estado textses_vio_leer(const struct textses *s, uint8_t *out, uint32_t *cb, uint32_t fila,
                                     uint32_t col)
{
    enum textses_estado e = posicion(fila, col);
    uint32_t i, inicio = fila * TEXTSES_COLUMNAS + col, cuenta = *cb / 2;

    if (e != TEXTSES_OK)
        return e;
    if (cuenta > TEXTSES_CELDAS - inicio)
        cuenta = TEXTSES_CELDAS - inicio;
    for (i = 0; i < cuenta; i++) {
        out[2 * i] = s->celda[inicio + i].c;
        out[2 * i + 1] = s->celda[inicio + i].a;
    }
    *cb = cuenta * 2;
    return TEXTSES_OK;
}

static uint32_t tope(uint32_t v, uint32_t max)
{
    return v > max ? max : v;
}

/*
 * VioScrollUp: values over the maximum take the maximum; a top row under the
 * bottom one is a row error; a left column right of the right one is a column
 * error (not observed); 0 lines change nothing; lines over the height fill the
 * rectangle with the cell («VioScrollUp»).
 */
enum textses_estado textses_vio_desplazar(struct textses *s, uint32_t arriba, uint32_t izq, uint32_t abajo,
                                          uint32_t der, uint32_t lineas, const uint8_t celda_nueva[2])
{
    uint32_t f, c, alto;

    arriba = tope(arriba, TEXTSES_FILAS - 1);
    abajo = tope(abajo, TEXTSES_FILAS - 1);
    izq = tope(izq, TEXTSES_COLUMNAS - 1);
    der = tope(der, TEXTSES_COLUMNAS - 1);
    if (arriba > abajo)
        return TEXTSES_FILA;
    if (izq > der)
        return TEXTSES_COLUMNA;
    if (lineas == 0)
        return TEXTSES_OK;
    alto = abajo - arriba + 1;
    lineas = tope(lineas, alto);
    for (f = arriba; f <= abajo; f++) {
        for (c = izq; c <= der; c++) {
            if (f + lineas <= abajo) {
                *celda(s, f, c) = *celda(s, f + lineas, c);
            } else {
                celda(s, f, c)->c = celda_nueva[0];
                celda(s, f, c)->a = celda_nueva[1];
            }
        }
        marcar(s, f, izq, der + 1);
    }
    a_pantalla(s);
    return TEXTSES_OK;
}

void textses_vio_poner_ansi(struct textses *s, int activo)
{
    s->ansi_activo = activo != 0;
}

int textses_vio_ansi(const struct textses *s)
{
    return s->ansi_activo;
}

/* --- Drawing (decision of os2sel4 on standard ANSI; R4 report) ----------------------- */

/* ESC[0m, ESC[2J: a known terminal state before the full redraw. */
const uint8_t textses_prefijo[] = { ESC, '[', '0', 'm', ESC, '[', '2', 'J' };
const uint32_t textses_prefijo_largo = sizeof textses_prefijo;

static uint32_t decimal(uint8_t *b, uint32_t v)
{
    uint8_t t[10];
    uint32_t n = 0, k = 0;

    do {
        t[n++] = (uint8_t)('0' + v % 10);
        v /= 10;
    } while (v);
    while (n)
        b[k++] = t[--n];
    return k;
}

/* ESC[f;cH, 1-based. */
static void emitir_posicion(textses_emisor emitir, void *arg, uint32_t fila, uint32_t col)
{
    uint8_t b[16];
    uint32_t n = 0;

    b[n++] = ESC;
    b[n++] = '[';
    n += decimal(b + n, fila + 1);
    b[n++] = ';';
    n += decimal(b + n, col + 1);
    b[n++] = 'H';
    emitir(arg, b, n);
}

/* VGA colour (bit 0 blue, 1 green, 2 red) to ANSI (bit 0 red, 1 green, 2 blue). */
static uint32_t ansi_color(uint32_t vga)
{
    return ((vga & 1u) << 2) | (vga & 2u) | ((vga & 4u) >> 2);
}

/* ESC[0;<1 if bit 3>;<5 if bit 7>;3<fg>;4<bg>m: the whole attribute, from 0. */
static void emitir_atributo(textses_emisor emitir, void *arg, uint8_t a)
{
    uint8_t b[16];
    uint32_t n = 0;

    b[n++] = ESC;
    b[n++] = '[';
    b[n++] = '0';
    if (a & 0x08u) {
        b[n++] = ';';
        b[n++] = '1';
    }
    if (a & 0x80u) {
        b[n++] = ';';
        b[n++] = '5';
    }
    b[n++] = ';';
    b[n++] = '3';
    b[n++] = (uint8_t)('0' + ansi_color(a & 7u));
    b[n++] = ';';
    b[n++] = '4';
    b[n++] = (uint8_t)('0' + ansi_color((a >> 4) & 7u));
    b[n++] = 'm';
    emitir(arg, b, n);
}

/* Printable ASCII goes as is; any other byte is drawn as «?» until a code page
 * is decided (R4 report). */
static uint8_t visible(uint8_t c)
{
    return c >= 0x20 && c <= 0x7E ? c : '?';
}

/* The cell shows on the terminal as it is in the buffer (drawn as visible()). */
static int igual_a_sombra(const struct textses *s, uint32_t f, uint32_t c)
{
    const struct textses_celda *x = &s->celda[f * TEXTSES_COLUMNAS + c], *y = &s->sombra[f * TEXTSES_COLUMNAS + c];

    return x->c == y->c && x->a == y->a;
}

void textses_desalinear(struct textses *s)
{
    if (s->modo == TEXTSES_PANTALLA)
        s->prefijo = 1;
}

void textses_dibujar(struct textses *s, textses_emisor emitir, void *arg)
{
    uint32_t f, c, ini, hubo = 0, completo = 0;
    uint8_t texto[TEXTSES_COLUMNAS];

    if (s->modo == TEXTSES_FLUJO) {
        for (f = 0; f < TEXTSES_FILAS; f++)
            s->desde[f] = s->hasta[f] = 0;
        s->cursor_movido = 0;
        return;
    }
    if (s->prefijo) {
        emitir(arg, textses_prefijo, textses_prefijo_largo);
        s->atr_terminal = 0xFFFFu;
        s->prefijo = 0;
        completo = 1;   /* the shadow is not valid: every cell is drawn */
        for (f = 0; f < TEXTSES_FILAS; f++) {
            s->desde[f] = 0;
            s->hasta[f] = TEXTSES_COLUMNAS;
        }
    }
    for (f = 0; f < TEXTSES_FILAS; f++) {
        /* D-271 (3): only the cells that differ from what the terminal shows. */
        while (!completo && s->desde[f] < s->hasta[f] && igual_a_sombra(s, f, s->desde[f]))
            s->desde[f]++;
        while (!completo && s->hasta[f] > s->desde[f] && igual_a_sombra(s, f, s->hasta[f] - 1u))
            s->hasta[f]--;
        if (s->desde[f] == s->hasta[f])
            continue;
        hubo = 1;
        emitir_posicion(emitir, arg, f, s->desde[f]);
        for (c = s->desde[f]; c < s->hasta[f];) {
            uint8_t a = celda(s, f, c)->a;

            if (a != s->atr_terminal) {
                emitir_atributo(emitir, arg, a);
                s->atr_terminal = a;
            }
            for (ini = c; c < s->hasta[f] && celda(s, f, c)->a == a; c++) {
                texto[c - ini] = visible(celda(s, f, c)->c);
                s->sombra[f * TEXTSES_COLUMNAS + c] = *celda(s, f, c);
            }
            emitir(arg, texto, c - ini);
        }
        s->desde[f] = s->hasta[f] = 0;
    }
    if (hubo || s->cursor_movido)
        emitir_posicion(emitir, arg, s->fila, s->col);
    s->cursor_movido = 0;
}

/* --- Keyboard (decision 7) ------------------------------------------------------------ */

/*
 * Printable ASCII (0x20 to 0x7E): scan code and shift state with the US
 * layout of the session (decision 2 of R4). Scan codes observed with
 * KEYB US in the VIOKBD runs of 14 and 15 November 2026 (docs/fuentes.md,
 * «Scan codes de ASCII imprimible en ArcaOS»): all 95 are observed. State:
 * 0x0001 (KBDSTF_RIGHTSHIFT) for a character that needs Shift, 0 otherwise
 * (decision 3 of R4).
 */
#define S 0x0001u
static const struct {
    uint8_t scan;
    uint16_t estado;
} imprimibles[0x5F] = {
    [' ' - 0x20] = { 0x39, 0 },
    ['!' - 0x20] = { 0x02, S }, ['@' - 0x20] = { 0x03, S }, ['$' - 0x20] = { 0x05, S },
    ['%' - 0x20] = { 0x06, S }, ['^' - 0x20] = { 0x07, S }, ['&' - 0x20] = { 0x08, S },
    ['*' - 0x20] = { 0x09, S }, ['(' - 0x20] = { 0x0A, S }, [')' - 0x20] = { 0x0B, S },
    ['_' - 0x20] = { 0x0C, S }, ['-' - 0x20] = { 0x0C, 0 },
    ['1' - 0x20] = { 0x02, 0 }, ['2' - 0x20] = { 0x03, 0 }, ['3' - 0x20] = { 0x04, 0 },
    ['4' - 0x20] = { 0x05, 0 }, ['5' - 0x20] = { 0x06, 0 }, ['6' - 0x20] = { 0x07, 0 },
    ['7' - 0x20] = { 0x08, 0 }, ['8' - 0x20] = { 0x09, 0 }, ['9' - 0x20] = { 0x0A, 0 },
    ['0' - 0x20] = { 0x0B, 0 },
    [',' - 0x20] = { 0x33, 0 }, ['.' - 0x20] = { 0x34, 0 }, ['/' - 0x20] = { 0x35, 0 },
    ['<' - 0x20] = { 0x33, S }, ['>' - 0x20] = { 0x34, S }, ['?' - 0x20] = { 0x35, S },
    ['[' - 0x20] = { 0x1A, 0 }, [']' - 0x20] = { 0x1B, 0 }, ['\\' - 0x20] = { 0x2B, 0 },
    ['{' - 0x20] = { 0x1A, S }, ['}' - 0x20] = { 0x1B, S }, ['~' - 0x20] = { 0x29, S },
    ['`' - 0x20] = { 0x29, 0 }, ['|' - 0x20] = { 0x2B, S }, ['#' - 0x20] = { 0x04, S },
    [';' - 0x20] = { 0x27, 0 }, [':' - 0x20] = { 0x27, S }, ['\'' - 0x20] = { 0x28, 0 },
    ['"' - 0x20] = { 0x28, S }, ['=' - 0x20] = { 0x0D, 0 }, ['+' - 0x20] = { 0x0D, S },
    ['a' - 0x20] = { 0x1E, 0 }, ['b' - 0x20] = { 0x30, 0 }, ['c' - 0x20] = { 0x2E, 0 },
    ['d' - 0x20] = { 0x20, 0 }, ['e' - 0x20] = { 0x12, 0 }, ['f' - 0x20] = { 0x21, 0 },
    ['g' - 0x20] = { 0x22, 0 }, ['h' - 0x20] = { 0x23, 0 }, ['i' - 0x20] = { 0x17, 0 },
    ['j' - 0x20] = { 0x24, 0 }, ['k' - 0x20] = { 0x25, 0 }, ['l' - 0x20] = { 0x26, 0 },
    ['m' - 0x20] = { 0x32, 0 }, ['n' - 0x20] = { 0x31, 0 }, ['o' - 0x20] = { 0x18, 0 },
    ['p' - 0x20] = { 0x19, 0 }, ['q' - 0x20] = { 0x10, 0 }, ['r' - 0x20] = { 0x13, 0 },
    ['s' - 0x20] = { 0x1F, 0 }, ['t' - 0x20] = { 0x14, 0 }, ['u' - 0x20] = { 0x16, 0 },
    ['v' - 0x20] = { 0x2F, 0 }, ['w' - 0x20] = { 0x11, 0 }, ['x' - 0x20] = { 0x2D, 0 },
    ['y' - 0x20] = { 0x15, 0 }, ['z' - 0x20] = { 0x2C, 0 },
    ['A' - 0x20] = { 0x1E, S }, ['B' - 0x20] = { 0x30, S }, ['C' - 0x20] = { 0x2E, S },
    ['D' - 0x20] = { 0x20, S }, ['E' - 0x20] = { 0x12, S }, ['F' - 0x20] = { 0x21, S },
    ['G' - 0x20] = { 0x22, S }, ['H' - 0x20] = { 0x23, S }, ['I' - 0x20] = { 0x17, S },
    ['J' - 0x20] = { 0x24, S }, ['K' - 0x20] = { 0x25, S }, ['L' - 0x20] = { 0x26, S },
    ['M' - 0x20] = { 0x32, S }, ['N' - 0x20] = { 0x31, S }, ['O' - 0x20] = { 0x18, S },
    ['P' - 0x20] = { 0x19, S }, ['Q' - 0x20] = { 0x10, S }, ['R' - 0x20] = { 0x13, S },
    ['S' - 0x20] = { 0x1F, S }, ['T' - 0x20] = { 0x14, S }, ['U' - 0x20] = { 0x16, S },
    ['V' - 0x20] = { 0x2F, S }, ['W' - 0x20] = { 0x11, S }, ['X' - 0x20] = { 0x2D, S },
    ['Y' - 0x20] = { 0x15, S }, ['Z' - 0x20] = { 0x2C, S },
};
#undef S

static void encolar(struct textses *s, uint8_t caracter, uint8_t scan, uint16_t estado, uint8_t no_caracter,
                    uint64_t ms)
{
    struct textses_tecla *t;

    if (s->cola_n == TEXTSES_COLA) {
        s->teclas_perdidas++;
        return;
    }
    t = &s->cola[(s->cola_ini + s->cola_n++) % TEXTSES_COLA];
    t->caracter = caracter;
    t->scan = scan;
    t->estado = estado;
    t->no_caracter = no_caracter;
    t->tiempo = ms;
}

enum { E_TEXTO, E_ESC, E_CSI, E_SS3, E_DESCARTE };

/* ECMA-48, 5.4: the parameter (0x30 to 0x3F) and intermediate (0x20 to 0x2F)
 * bytes of a control sequence. Any other byte ends it: its final byte (0x40
 * to 0x7E), or a byte that cannot be in it, which ends it too. */
static int parametro(uint8_t b)
{
    return b >= 0x20 && b <= 0x3F;
}

/* The end of a discarded sequence: counted once (decision 7 of H6); an ESC
 * that cuts it opens the next one. */
static void descartada(struct textses *s, uint8_t b)
{
    s->secuencias_descartadas++;
    s->entrada_fase = b == ESC ? E_ESC : E_TEXTO;
}

static void entrada_byte(struct textses *s, uint8_t b, uint64_t ms)
{
    switch (s->entrada_fase) {
    case E_TEXTO:
        if (b == ESC)
            s->entrada_fase = E_ESC;     /* Esc alone: always opens a sequence */
        else if (b >= 0x20 && b <= 0x7E)
            encolar(s, b, imprimibles[b - 0x20].scan, imprimibles[b - 0x20].estado, 0, ms);
        else if (b == '\r')
            encolar(s, 0x0D, 0x1C, 0, 0, ms);      /* Intro */
        else if (b == 0x7F || b == '\b')
            encolar(s, 0x08, 0x0E, 0, 0, ms);      /* Retroceso */
        else if (b == '\t')
            encolar(s, 0x09, 0x0F, 0, 0, ms);      /* Tab */
        else
            s->secuencias_descartadas++;           /* outside the closed list */
        return;
    case E_ESC:
        if (b == '[') {
            s->entrada_fase = E_CSI;
        } else if (b == 'O') {
            s->entrada_fase = E_SS3;
        } else {
            s->secuencias_descartadas++;
            s->entrada_fase = b == ESC ? E_ESC : E_TEXTO;
        }
        return;
    case E_CSI:
        if (b >= 'A' && b <= 'D') {                /* arrows: 0xE0, scan */
            static const uint8_t flecha[] = { 0x48, 0x50, 0x4D, 0x4B };

            encolar(s, 0xE0, flecha[b - 'A'], 0, 1, ms);
            s->entrada_fase = E_TEXTO;
        } else if (parametro(b)) {
            s->entrada_fase = E_DESCARTE;
        } else {
            descartada(s, b);   /* another final byte, or a byte that is not of a CSI */
        }
        return;
    case E_SS3:
        if (b >= 'P' && b <= 'S')                  /* F1 to F4: 0x00, scan */
            encolar(s, 0x00, (uint8_t)(0x3B + (b - 'P')), 0, 1, ms);
        else
            s->secuencias_descartadas++;
        s->entrada_fase = E_TEXTO;
        return;
    default:                                       /* ESC[ with parameters: none is in */
        if (!parametro(b))                         /* the closed list; dropped whole, */
            descartada(s, b);                      /* up to the final byte (BUG-010) */
        return;
    }
}

void textses_entrada(struct textses *s, const uint8_t *p, uint32_t n, uint64_t ms)
{
    uint32_t i;

    for (i = 0; i < n; i++)
        entrada_byte(s, p[i], ms);
}

void textses_tecla_poner(struct textses *s, const struct textses_tecla *t)
{
    encolar(s, t->caracter, t->scan, t->estado, t->no_caracter, t->tiempo);
}

int textses_tecla_ver(const struct textses *s, struct textses_tecla *t)
{
    if (s->cola_n == 0)
        return 0;
    *t = s->cola[s->cola_ini];
    return 1;
}

int textses_tecla_sacar(struct textses *s, struct textses_tecla *t)
{
    if (!textses_tecla_ver(s, t))
        return 0;
    s->cola_ini = (s->cola_ini + 1) % TEXTSES_COLA;
    s->cola_n--;
    return 1;
}

void textses_teclado_vaciar(struct textses *s)
{
    s->cola_ini = s->cola_n = 0;
}

/* --- Busy time of a request (BUG-012) ------------------------------------------------- */

void textses_ocupado_inicio(struct textses_ocupado *o, uint64_t ns)
{
    o->t0 = ns;
    o->abierta = 1;
}

void textses_ocupado_fin(struct textses_ocupado *o, uint64_t ns)
{
    uint64_t us;

    if (!o->abierta)
        return;
    o->abierta = 0;
    us = ns > o->t0 ? (ns - o->t0) / 1000u : 0;
    if (us > 0xFFFFFFFFu)
        us = 0xFFFFFFFFu;
    if (us > o->max_us)
        o->max_us = (uint32_t)us;
}

