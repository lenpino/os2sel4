/*
 * VIOKBD.EXE (Spec H6, R1; group K; D-261, 5): observes the 16-bit VIO and
 * KBD of ArcaOS for the subset of the stage 1 and for the bytes that
 * DosWrite to handle 1 and VioWrtTTY interpret (R0, points 4 and 5; spec
 * decisions 2, 6 and 7). Only runs on ArcaOS: os2sel4 has no 16-bit VIO
 * until the stage 2.
 *
 * Usage: VIOKBD <file> [MANUAL | MANUAL9]
 * Handle 1 is the observed object, so the S0 lines go to <file>
 * (s0_salida). Without MANUAL it runs the automatic cases; with MANUAL, the
 * manual keyboard case (decision 7), which asks for one key at a time.
 *
 * VIOKBDD.EXE (VIOKBD_DUAL; Spec H6b, R7) is the dual variant: it runs in
 * ArcaOS and in os2sel4, without the exception handler (DOSCALLS 354 and 355
 * do not exist in os2sel4 until D-105) and without arguments, because
 * startup passes none (D-147). The same binary is copied with three names,
 * and argv0 (D-169) chooses the group: VIOKBDD the automatic cases (K),
 * VIOKBDM the manual ones (KM) and VIOKBD9 the nine characters (KM9). It
 * writes to <NAME>.TXT of the current directory and ends its output with
 * «S0 VIOKBD.fin resultado=<code>», in both systems.
 *
 * VIOKBDP.EXE (VIOKBD_DUAL and VIOKBD_XCPT; Spec H7b, R0; D-302) is the
 * dual form of the case PUNTERO: the same dual binary with the exception
 * handler of lib/xcpt.c and DOSCALLS 354 and 355, so it runs in os2sel4 only
 * once H7b implements them. argv0 VIOKBDP chooses PUNTERO. The handler ends
 * the process (code 99) without the «fin» line.
 *
 * The calls to VIOCALLS and KBDCALLS go through lib/thunk16.asm: the 16-bit
 * stack and every buffer passed to 16 bits live in a block allocated with
 * OBJ_TILE below 512 MB, each buffer between two canaries, and no buffer
 * crosses a 64 KB boundary (checked before each call).
 */

#include "s0.h"
#include "thunk16.h"

/* Order of viokbd16.asm. */
enum {
    V16_GETMODE, V16_GETCURPOS, V16_SETCURPOS, V16_WRTTTY, V16_WRTCHARSTR, V16_WRTCELLSTR, V16_READCELLSTR,
    V16_SCROLLUP, V16_GETANSI, V16_SETANSI, K16_CHARIN, K16_PEEK, K16_FLUSHBUFFER, K16_GETSTATUS, V16_N
};

ULONG __syscall viokbd_dir16(ULONG i);

/* Row «Firmas de 16 bits del subconjunto»: bsesub.h (16), lines 644, 645,
 * 122 and 123. */
#define ANSI_ON 1u
#define ANSI_OFF 0u
#define IO_WAIT 0u
#define IO_NOWAIT 1u

/* Row «Estructuras de 16 bits que usa la sonda VIOKBD»: sizes by
 * calculation; the probe records what the VIO accepts. */
#define VIOMODEINFO16 34u
#define KBDKEYINFO16 10u
#define KBDINFO16 10u

#define MAX_FILAS 128u
#define MAX_COLS 256u
#define FONDO_ATTR 0x1Eu
#define CANARIO 0xC5A3E17Bu
#define MAX_TROZOS 16u

static ULONG filas, cols;
static ULONG ansi_inicial;

/* VIOKBD_MANEJADOR: the binaries with the exception handler. */
#if !defined(VIOKBD_DUAL) || defined(VIOKBD_XCPT)
#define VIOKBD_MANEJADOR
#endif

#ifndef VIOKBD_MANEJADOR
/* No exception handler in the dual variant: the cases are not named. */
#define s0_xcpt_caso(c) ((void)(c))
#endif

/* --- Failures ------------------------------------------------------------------ */

static void terminar(ULONG codigo)
{
#ifdef VIOKBD_DUAL
    s0_dec("fin", "resultado", codigo);
#endif
    DosExit(EXIT_PROCESS, codigo);
}

static void fallo(const char *que, ULONG v)
{
    s0_hex("fallo", que, v);
    terminar(3);
}

/* --- Buffers passed to 16 bits ---------------------------------------------------- */

static UCHAR *zona;            /* 64 KB tile of the buffers */
static ULONG zona_usado;
static ULONG trozo_ini[MAX_TROZOS], trozo_n[MAX_TROZOS], ntrozos;

static void poner32(UCHAR *p, ULONG v)
{
    p[0] = (UCHAR)v;
    p[1] = (UCHAR)(v >> 8);
    p[2] = (UCHAR)(v >> 16);
    p[3] = (UCHAR)(v >> 24);
}

static ULONG leer32(const UCHAR *p)
{
    return p[0] | ((ULONG)p[1] << 8) | ((ULONG)p[2] << 16) | ((ULONG)p[3] << 24);
}

static ULONG leer16(const UCHAR *p)
{
    return p[0] | ((ULONG)p[1] << 8);
}

/* Frees every buffer of the previous call. */
static void b16_libre(void)
{
    zona_usado = 0;
    ntrozos = 0;
}

/* n bytes in the tile, filled with 0xEE, between two canaries. */
static UCHAR *b16(ULONG n)
{
    ULONG ini = zona_usado + 4, total = 4 + ((n + 3) & ~3u) + 4;

    if (ntrozos == MAX_TROZOS || zona_usado + total > S0_TILE)
        fallo("zona", n);
    poner32(zona + zona_usado, CANARIO);
    s0_llenar(zona + ini, 0xEE, (n + 3) & ~3u);
    poner32(zona + ini + ((n + 3) & ~3u), CANARIO);
    trozo_ini[ntrozos] = ini;
    trozo_n[ntrozos++] = (n + 3) & ~3u;
    zona_usado += total;
    return zona + ini;
}

static int canarios_ok(void)
{
    ULONG i;

    for (i = 0; i < ntrozos; i++)
        if (leer32(zona + trozo_ini[i] - 4) != CANARIO || leer32(zona + trozo_ini[i] + trozo_n[i]) != CANARIO)
            return 0;
    return 1;
}

static void copiar(UCHAR *d, const char *s, ULONG n)
{
    while (n--)
        *d++ = (UCHAR)*s++;
}

/* --- Arguments in _Pascal order ----------------------------------------------- */

typedef struct {
    UCHAR b[32];
    ULONG n;
} A16;

static void a_ini(A16 *a)
{
    a->n = sizeof a->b;
}

static void a_w(A16 *a, ULONG v)
{
    a->n -= 2;
    a->b[a->n] = (UCHAR)v;
    a->b[a->n + 1] = (UCHAR)(v >> 8);
}

/* 16:16 pointer by the compatibility mapping; the buffer must be below
 * 512 MB and must not cross a 64 KB boundary. */
static void a_p(A16 *a, const void *p, ULONG n)
{
    ULONG d = (ULONG)p;

    if (d >= S0_TILED_FIN || (d & (S0_TILE - 1)) + n > S0_TILE)
        fallo("puntero", d);
    a->n -= 4;
    poner32(a->b + a->n, (((d >> 13) | 7) << 16) | (d & (S0_TILE - 1)));
}

static ULONG a_llamar(A16 *a, ULONG i)
{
    ULONG dir = viokbd_dir16(i), rc;

    if (dir == 0)
        fallo("indice", i);
    rc = s0_llamar16(dir, a->b + a->n, sizeof a->b - a->n);
    if (!canarios_ok())
        fallo("canario", i);
    return rc;
}

/* --- The 14 functions (bsesub.h (16); every handle is 0 unless given) ------------------ */

static ULONG v_getmode(UCHAR *info, ULONG hvio)
{
    A16 a;

    a_ini(&a);
    a_p(&a, info, VIOMODEINFO16);
    a_w(&a, hvio);
    return a_llamar(&a, V16_GETMODE);
}

static ULONG v_getcurpos(UCHAR *fila, UCHAR *col, ULONG hvio)
{
    A16 a;

    a_ini(&a);
    a_p(&a, fila, 2);
    a_p(&a, col, 2);
    a_w(&a, hvio);
    return a_llamar(&a, V16_GETCURPOS);
}

static ULONG v_setcurpos(ULONG fila, ULONG col)
{
    A16 a;

    a_ini(&a);
    a_w(&a, fila);
    a_w(&a, col);
    a_w(&a, 0);
    return a_llamar(&a, V16_SETCURPOS);
}

static ULONG v_wrttty(const UCHAR *p, ULONG n, ULONG hvio)
{
    A16 a;

    a_ini(&a);
    a_p(&a, p, n);
    a_w(&a, n);
    a_w(&a, hvio);
    return a_llamar(&a, V16_WRTTTY);
}

static ULONG v_wrtstr(ULONG i, const UCHAR *p, ULONG n, ULONG fila, ULONG col)
{
    A16 a;

    a_ini(&a);
    a_p(&a, p, n);
    a_w(&a, n);
    a_w(&a, fila);
    a_w(&a, col);
    a_w(&a, 0);
    return a_llamar(&a, i);
}

static ULONG v_readcellstr(UCHAR *p, UCHAR *pcb, ULONG fila, ULONG col)
{
    A16 a;

    a_ini(&a);
    a_p(&a, p, leer16(pcb));
    a_p(&a, pcb, 2);
    a_w(&a, fila);
    a_w(&a, col);
    a_w(&a, 0);
    return a_llamar(&a, V16_READCELLSTR);
}

static ULONG v_scrollup(ULONG arriba, ULONG izq, ULONG abajo, ULONG der, ULONG lineas, const UCHAR *celda)
{
    A16 a;

    a_ini(&a);
    a_w(&a, arriba);
    a_w(&a, izq);
    a_w(&a, abajo);
    a_w(&a, der);
    a_w(&a, lineas);
    a_p(&a, celda, 2);
    a_w(&a, 0);
    return a_llamar(&a, V16_SCROLLUP);
}

static ULONG v_getansi(UCHAR *p)
{
    A16 a;

    a_ini(&a);
    a_p(&a, p, 2);
    a_w(&a, 0);
    return a_llamar(&a, V16_GETANSI);
}

static ULONG v_setansi(ULONG f)
{
    A16 a;

    a_ini(&a);
    a_w(&a, f);
    a_w(&a, 0);
    return a_llamar(&a, V16_SETANSI);
}

static ULONG k_charin(UCHAR *info, ULONG espera, ULONG hkbd)
{
    A16 a;

    a_ini(&a);
    a_p(&a, info, KBDKEYINFO16);
    a_w(&a, espera);
    a_w(&a, hkbd);
    return a_llamar(&a, K16_CHARIN);
}

static ULONG k_peek(UCHAR *info)
{
    A16 a;

    a_ini(&a);
    a_p(&a, info, KBDKEYINFO16);
    a_w(&a, 0);
    return a_llamar(&a, K16_PEEK);
}

static ULONG k_flush(void)
{
    A16 a;

    a_ini(&a);
    a_w(&a, 0);
    return a_llamar(&a, K16_FLUSHBUFFER);
}

static ULONG k_getstatus(UCHAR *info, ULONG n, ULONG hkbd)
{
    A16 a;

    a_ini(&a);
    a_p(&a, info, n);
    a_w(&a, hkbd);
    return a_llamar(&a, K16_GETSTATUS);
}

/* --- Screen helpers ------------------------------------------------------------- */

static char nombre[64];

/* nombre = a + "_" + b + "_" + c (b and c optional). */
static const char *caso(const char *a, const char *b, const char *c)
{
    ULONG n = 0;

    while (*a && n < sizeof nombre - 1)
        nombre[n++] = *a++;
    if (b) {
        nombre[n++] = '_';
        while (*b && n < sizeof nombre - 1)
            nombre[n++] = *b++;
    }
    if (c) {
        nombre[n++] = '_';
        while (*c && n < sizeof nombre - 1)
            nombre[n++] = *c++;
    }
    nombre[n] = 0;
    return nombre;
}

static UCHAR fondo(ULONG fila)
{
    return (UCHAR)('a' + fila % 26);
}

/* With fondo_variable set (case «atributo»), every row has its own
 * attribute and the first and last cells of the last row have two more, so
 * that the attribute of a new row tells where it comes from. */
static int fondo_variable;

static UCHAR fondo_attr(ULONG fila, ULONG col)
{
    if (!fondo_variable)
        return FONDO_ATTR;
    if (fila == filas - 1 && col == 0)
        return 0x6B;
    if (fila == filas - 1 && col == cols - 1)
        return 0x5A;
    return (UCHAR)(0x10 + fila);
}

/* Every cell (r, c) filled with the character fondo(r) and fondo_attr(r, c). */
static void llenar_fondo(void)
{
    ULONG r, c;
    UCHAR *b;

    for (r = 0; r < filas; r++) {
        b16_libre();
        b = b16(cols * 2);
        for (c = 0; c < cols; c++) {
            b[2 * c] = fondo(r);
            b[2 * c + 1] = fondo_attr(r, c);
        }
        if (v_wrtstr(V16_WRTCELLSTR, b, cols * 2, r, 0) != 0)
            fallo("fondo", r);
    }
}

static void cursor(const char *c, const char *campo_fila, const char *campo_col)
{
    UCHAR *f, *k;
    ULONG rc;

    b16_libre();
    f = b16(2);
    k = b16(2);
    rc = v_getcurpos(f, k, 0);
    if (rc != 0)
        s0_dec(c, "getcurpos_apiret", rc);
    s0_dec(c, campo_fila, leer16(f));
    s0_dec(c, campo_col, leer16(k));
}

static char linea[512];
static ULONG largo_linea;

static void dif_volcar(const char *c)
{
    if (largo_linea) {
        s0_texto(c, "dif", linea, largo_linea);
        largo_linea = 0;
    }
}

static void dif_num(ULONG v, int hex, int n)
{
    static const char d[] = "0123456789ABCDEF";
    char t[10];
    int k = 0;

    if (hex) {
        while (n-- > 0)
            linea[largo_linea++] = d[(v >> (n * 4)) & 0xF];
        return;
    }
    do {
        t[k++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    while (k)
        linea[largo_linea++] = t[--k];
}

/* One run «r.c*n=CCAA» of n equal cells that differ from the background. */
static void dif_tramo(const char *c, ULONG r, ULONG col, ULONG n, ULONG ch, ULONG at)
{
    if (largo_linea > 400)
        dif_volcar(c);
    if (largo_linea)
        linea[largo_linea++] = ' ';
    dif_num(r, 0, 0);
    linea[largo_linea++] = '.';
    dif_num(col, 0, 0);
    linea[largo_linea++] = '*';
    dif_num(n, 0, 0);
    linea[largo_linea++] = '=';
    dif_num(ch, 1, 2);
    dif_num(at, 1, 2);
}

/* Reads the whole screen and writes the cells that differ from the
 * background as runs, then «celdas» (cells that differ) and «tramos». */
static void diferencias(const char *c)
{
    ULONG r, k, ini, celdas = 0, tramos = 0, rc;
    UCHAR *b, *pcb;

    largo_linea = 0;
    for (r = 0; r < filas; r++) {
        b16_libre();
        b = b16(cols * 2);
        pcb = b16(2);
        pcb[0] = (UCHAR)(cols * 2);
        pcb[1] = (UCHAR)((cols * 2) >> 8);
        rc = v_readcellstr(b, pcb, r, 0);
        if (rc != 0 || leer16(pcb) != cols * 2) {
            s0_dec(c, "leer_apiret", rc);
            s0_dec(c, "leer_cb", leer16(pcb));
            return;
        }
        for (k = 0; k < cols;) {
            if (b[2 * k] == fondo(r) && b[2 * k + 1] == fondo_attr(r, k)) {
                k++;
                continue;
            }
            ini = k;
            while (k < cols && b[2 * k] == b[2 * ini] && b[2 * k + 1] == b[2 * ini + 1])
                k++;
            dif_tramo(c, r, ini, k - ini, b[2 * ini], b[2 * ini + 1]);
            celdas += k - ini;
            tramos++;
        }
    }
    dif_volcar(c);
    s0_dec(c, "celdas", celdas);
    s0_dec(c, "tramos", tramos);
}

static ULONG getansi(void)
{
    UCHAR *p;
    ULONG rc;

    b16_libre();
    p = b16(2);
    rc = v_getansi(p);
    if (rc != 0)
        fallo("getansi", rc);
    return leer16(p);
}

static void tty(const char *s, ULONG n)
{
    UCHAR *p;

    b16_libre();
    p = b16(n);
    copiar(p, s, n);
    v_wrttty(p, n, 0);
}

/* After each case (decision 6): the ANSI attribute back to normal through
 * both paths, with ANSI on, and the initial ANSI state restored. */
static void restaurar(const char *c)
{
    static const char normal[] = "\x1b[0m";
    ULONG w;

    v_setansi(ANSI_ON);
    tty(normal, sizeof normal - 1);
    DosWrite(1, normal, sizeof normal - 1, &w);
    v_setansi(ansi_inicial);
    if (getansi() != ansi_inicial)
        s0_dec(c, "ansi_no_restaurado", 1);
}

/* --- Contract of the subset ----------------------------------------------------- */

static void modo(void)
{
    static const ULONG cbs[] = { VIOMODEINFO16, 0, 2, 3, 12, 14, 30, 40 };
    static const char *const nombres[] = { "modo", "modo_cb0", "modo_cb2", "modo_cb3", "modo_cb12", "modo_cb14",
                                           "modo_cb30", "modo_cb40" };
    UCHAR *m;
    ULONG i, rc;

    for (i = 0; i < sizeof cbs / sizeof cbs[0]; i++) {
        b16_libre();
        m = b16(48);
        m[0] = (UCHAR)cbs[i];
        m[1] = 0;
        rc = v_getmode(m, 0);
        s0_dec(nombres[i], "apiret", rc);
        s0_dec(nombres[i], "cb", leer16(m));
        s0_bytes(nombres[i], "bytes", m, 48);
        if (i == 0) {
            if (rc != 0)
                fallo("getmode", rc);
            cols = leer16(m + 4);
            filas = leer16(m + 6);
            s0_dec("modo", "tipo", m[2]);
            s0_dec("modo", "colores", m[3]);
            s0_dec("modo", "columnas", cols);
            s0_dec("modo", "filas", filas);
        }
    }
    if (filas == 0 || filas > MAX_FILAS || cols == 0 || cols > MAX_COLS)
        fallo("dimensiones", (filas << 16) | cols);
}

static void poner_cursor(const char *c, ULONG f, ULONG k)
{
    v_setcurpos(0, 0);
    s0_dec(c, "apiret", v_setcurpos(f, k));
    cursor(c, "fila", "col");
}

static void posicion(void)
{
    poner_cursor("setcurpos", 1, 2);
    poner_cursor("setcurpos_ultima", filas - 1, cols - 1);
    poner_cursor("setcurpos_fila", filas, 0);
    poner_cursor("setcurpos_col", 0, cols);
    poner_cursor("setcurpos_ffff_fila", 0xFFFF, 0);
    poner_cursor("setcurpos_ffff_col", 0, 0xFFFF);
}

static void handles(void)
{
    UCHAR *f, *k;

    b16_libre();
    f = b16(2);
    k = b16(2);
    s0_dec("handle_getcurpos", "apiret", v_getcurpos(f, k, 1));
    b16_libre();
    f = b16(4);
    copiar(f, "h", 1);
    s0_dec("handle_wrttty", "apiret", v_wrttty(f, 1, 1));
    b16_libre();
    f = b16(KBDINFO16);
    f[0] = KBDINFO16;
    f[1] = 0;
    s0_dec("handle_kbdgetstatus", "apiret", k_getstatus(f, KBDINFO16, 1));
    b16_libre();
    f = b16(KBDKEYINFO16);
    s0_dec("handle_kbdcharin", "apiret", k_charin(f, IO_NOWAIT, 1));
}

/* VioWrtCharStr (i = V16_WRTCHARSTR) or VioWrtCellStr: apiret, whether the
 * cursor moved and the cells written. */
static void escribir_en(const char *c, ULONG i, const char *datos, ULONG n, ULONG fila, ULONG col)
{
    UCHAR *p, *f0, *k0, *f1, *k1;

    llenar_fondo();
    v_setcurpos(1, 1);
    b16_libre();
    f0 = b16(2);
    k0 = b16(2);
    v_getcurpos(f0, k0, 0);
    p = b16(n);
    copiar(p, datos, n);
    s0_dec(c, "apiret", v_wrtstr(i, p, n, fila, col));
    f1 = b16(2);
    k1 = b16(2);
    v_getcurpos(f1, k1, 0);
    s0_dec(c, "cursor_movido", leer16(f0) != leer16(f1) || leer16(k0) != leer16(k1));
    s0_dec(c, "cursor_fila", leer16(f1));
    s0_dec(c, "cursor_col", leer16(k1));
    diferencias(c);
}

static void escrituras(void)
{
    static const char celdas[] = "A\x4F" "B\x2F" "C\x5F";

    escribir_en("wrtcharstr", V16_WRTCHARSTR, "ABCDE", 5, 2, cols - 3);
    escribir_en("wrtcharstr_fin", V16_WRTCHARSTR, "ABCDE", 5, filas - 1, cols - 3);
    escribir_en("wrtcharstr_fila", V16_WRTCHARSTR, "ABCDE", 5, filas, 0);
    escribir_en("wrtcharstr_col", V16_WRTCHARSTR, "ABCDE", 5, 0, cols);
    escribir_en("wrtcellstr", V16_WRTCELLSTR, celdas, 6, 4, cols - 2);
    escribir_en("wrtcellstr_impar", V16_WRTCELLSTR, celdas, 5, 5, 0);
    escribir_en("wrtcellstr_fin", V16_WRTCELLSTR, celdas, 6, filas - 1, cols - 2);
}

static void leer_celdas(const char *c, ULONG cb, ULONG fila, ULONG col)
{
    UCHAR *p, *pcb;

    b16_libre();
    p = b16(cb + 8);
    pcb = b16(2);
    pcb[0] = (UCHAR)cb;
    pcb[1] = (UCHAR)(cb >> 8);
    s0_dec(c, "apiret", v_readcellstr(p, pcb, fila, col));
    s0_dec(c, "cb", leer16(pcb));
    s0_bytes(c, "bytes", p, cb + 8);
}

static void lecturas(void)
{
    llenar_fondo();
    leer_celdas("readcellstr", 8, 2, 0);
    leer_celdas("readcellstr_impar", 7, 2, 0);
    leer_celdas("readcellstr_cero", 0, 2, 0);
    leer_celdas("readcellstr_fila", 8, 2, cols - 2);
    leer_celdas("readcellstr_fin", 20, filas - 1, cols - 2);
    leer_celdas("readcellstr_fuera", 8, filas, 0);
}

static void desplazar(const char *c, ULONG t, ULONG l, ULONG b, ULONG r, ULONG n)
{
    UCHAR *celda;

    llenar_fondo();
    b16_libre();
    celda = b16(2);
    celda[0] = 'x';
    celda[1] = 0x4E;
    s0_dec(c, "apiret", v_scrollup(t, l, b, r, n, celda));
    diferencias(c);
}

static void desplazamientos(void)
{
    desplazar("scrollup", 1, 1, 3, 5, 1);
    desplazar("scrollup_cero", 1, 1, 3, 5, 0);
    desplazar("scrollup_ffff", 1, 1, 3, 5, 0xFFFF);
    desplazar("scrollup_pantalla", 0, 0, 0xFFFF, 0xFFFF, 1);
    desplazar("scrollup_invertido", 5, 0, 2, 10, 1);
    desplazar("scrollup_fuera", filas, 0, filas + 2, 10, 1);
}

/* VioGetMode with every cb from 0 to 40: apiret, the cb it leaves and how
 * many bytes it filled (the last byte that is no longer 0xEE). */
static void barrido_modo(void)
{
    static char campo[16];
    UCHAR *m;
    ULONG cb, rc, llenos, n;
    const char *c;

    for (cb = 0; cb <= 40; cb++) {
        b16_libre();
        m = b16(48);
        m[0] = (UCHAR)cb;
        m[1] = 0;
        rc = v_getmode(m, 0);
        for (llenos = 48; llenos > 2 && m[llenos - 1] == 0xEE; llenos--)
            ;
        n = 0;
        campo[n++] = 'c';
        campo[n++] = 'b';
        campo[n++] = (char)('0' + cb / 10);
        campo[n++] = (char)('0' + cb % 10);
        campo[n] = 0;
        c = caso("modo_barrido", campo, 0);
        s0_dec(c, "apiret", rc);
        s0_dec(c, "cb", leer16(m));
        s0_dec(c, "llenos", llenos);
        s0_bytes(c, "bytes", m, 48);
    }
}

/* --- Bytes through DosWrite to handle 1 and VioWrtTTY (R0, point 4) ------------------ */

typedef struct {
    const char *nombre;
    const char *bytes;
    ULONG n;
    const char *resto;   /* second write of the same method, or 0 */
    ULONG nresto;
    int fila, col;       /* start; negative = counted from the end */
} CASO;

#define C(n, s, f, c) { n, s, sizeof s - 1, 0, 0, f, c }

static const CASO casos[] = {
    C("cr", "ab\rc", 2, 5),
    C("lf", "ab\nc", 2, 5),
    C("crlf", "ab\r\nc", 2, 5),
    C("tab_c0", "\tx", 2, 0),
    C("tab_c3", "\tx", 2, 3),
    C("tab_c7", "\tx", 2, 7),
    C("tab_c8", "\tx", 2, 8),
    C("tab_fin", "\tx", 2, -3),
    C("bs_c0", "\bx", 3, 0),
    C("bs_medio", "abc\bx", 2, 5),
    C("bel", "a\x07" "b", 2, 5),
    C("nul", "a\0b", 2, 5),
    C("esc_solo", "a\x1b" "b", 2, 5),
    C("ultima_col", "XY", 3, -1),
    C("ultima_celda", "XY", -1, -1),
    C("lf_ultima_fila", "a\nb", -1, 5),
    C("sgr_sin", "\x1b[mZ", 2, 5),
    C("sgr_uno", "\x1b[1mZ", 2, 5),
    C("sgr_dos", "\x1b[1;31mZ", 2, 5),
    C("sgr_rango", "\x1b[99mZ", 2, 5),
    C("cup_sin", "\x1b[HZ", 2, 5),
    C("cup_uno", "\x1b[5HZ", 2, 5),
    C("cup_dos", "\x1b[5;10HZ", 2, 5),
    C("cup_rango", "\x1b[99;199HZ", 2, 5),
    C("hvp_dos", "\x1b[5;10fZ", 2, 5),
    C("ed_sin", "\x1b[JZ", 2, 5),
    C("ed_uno", "\x1b[2JZ", 2, 5),
    C("ed_dos", "\x1b[2;3JZ", 2, 5),
    C("ed_rango", "\x1b[99JZ", 2, 5),
    C("el_sin", "\x1b[KZ", 2, 10),
    C("el_uno", "\x1b[0KZ", 2, 10),
    C("el_dos", "\x1b[1;2KZ", 2, 10),
    C("el_rango", "\x1b[99KZ", 2, 10),
    C("desconocida", "\x1b[5zZ", 2, 5),
    C("desconocida_priv", "\x1b[?7hZ", 2, 5),
    { "cortada", "ab\x1b[1;3", 7, "1mZ", 3, 2, 5 },
};

static void escribir_metodo(const char *c, int vio, const char *s, ULONG n)
{
    UCHAR *p;
    ULONG w = 0xEEEEEEEEu, rc;

    if (vio) {
        b16_libre();
        p = b16(n);
        copiar(p, s, n);
        rc = v_wrttty(p, n, 0);
        s0_dec(c, "apiret", rc);
    } else {
        rc = DosWrite(1, s, n, &w);
        s0_dec(c, "apiret", rc);
        s0_dec(c, "escritos", w);
    }
}

/* Where the attribute of the new row comes from when the screen scrolls
 * (review of the second stop of R1): background with one attribute per row
 * (0x10 + row) and, in the last row, 0x6B in column 0 and 0x5A in the last
 * column; writes past the last cell and LF in the last row, by both paths
 * and with ANSI on and off, and VioScrollUp of the whole screen. */
static void atributo(void)
{
    static const char *const nombres[] = { "atr_ultima_celda", "atr_lf_ultima_fila" };
    static const char *const datos[] = { "XY", "a\nb" };
    UCHAR *celda;
    ULONG i;
    int vio, ansi;
    const char *c;

    fondo_variable = 1;
    for (i = 0; i < 2; i++) {
        for (vio = 0; vio < 2; vio++) {
            for (ansi = 1; ansi >= 0; ansi--) {
                c = caso(nombres[i], vio ? "tty" : "dw", ansi ? "on" : "off");
                llenar_fondo();
                s0_dec(c, "ansi_apiret", v_setansi(ansi ? ANSI_ON : ANSI_OFF));
                v_setcurpos(filas - 1, i == 0 ? cols - 1 : 5);
                escribir_metodo(c, vio, datos[i], i == 0 ? 2 : 3);
                cursor(c, "fila", "col");
                diferencias(c);
                restaurar(c);
            }
        }
    }
    llenar_fondo();
    b16_libre();
    celda = b16(2);
    celda[0] = 'x';
    celda[1] = 0x4E;
    s0_dec("atr_scrollup_pantalla", "apiret", v_scrollup(0, 0, 0xFFFF, 0xFFFF, 1, celda));
    diferencias("atr_scrollup_pantalla");
    fondo_variable = 0;
}

/* Sweep of ESC[...m (decision 1 of R4), only as input of the interpreter:
 * from the normal attribute (ESC[0m), each parameter from 0 to 49 alone and
 * some combinations, then «Z» by VioWrtTTY with ANSI on; records the
 * attribute of that cell. */
static void sgr(void)
{
    static const char *const combinadas[] = {
        "1;31", "31;44", "37;40", "30;47", "1;32;45", "7;31", "31;7", "5;1;36;41", "0;33", "1;0;34",
        "8;32", "1;5;7", "44;1", "39;49", "2;31", "22;1",
    };
    static char sec[24], etiqueta[24];
    UCHAR *b, *pcb;
    ULONG i, n, k;
    const char *c, *t;

    for (i = 0; i < 50 + sizeof combinadas / sizeof combinadas[0]; i++) {
        n = 0;
        sec[n++] = '\x1b';
        sec[n++] = '[';
        if (i < 50) {
            if (i >= 10)
                sec[n++] = (char)('0' + i / 10);
            sec[n++] = (char)('0' + i % 10);
        } else {
            for (t = combinadas[i - 50]; *t; t++)
                sec[n++] = *t;
        }
        sec[n++] = 'm';
        sec[n++] = 'Z';
        for (k = 2; k < n - 2; k++)
            etiqueta[k - 2] = sec[k] == ';' ? '_' : sec[k];
        etiqueta[n - 4] = 0;
        c = caso("sgr", etiqueta, 0);
        v_setansi(ANSI_ON);
        tty("\x1b[0m", 4);
        v_setcurpos(2, 5);
        tty(sec, n);
        b16_libre();
        b = b16(2);
        pcb = b16(2);
        pcb[0] = 2;
        pcb[1] = 0;
        v_readcellstr(b, pcb, 2, 5);
        s0_hex(c, "celda", (ULONG)b[0] << 8 | b[1]);
        restaurar(c);
    }
}

static void bytes(void)
{
    ULONG i, f, k;
    int vio, ansi;
    const char *c;

    for (i = 0; i < sizeof casos / sizeof casos[0]; i++) {
        for (vio = 0; vio < 2; vio++) {
            for (ansi = 1; ansi >= 0; ansi--) {
                c = caso(casos[i].nombre, vio ? "tty" : "dw", ansi ? "on" : "off");
                f = casos[i].fila < 0 ? filas + casos[i].fila : (ULONG)casos[i].fila;
                k = casos[i].col < 0 ? cols + casos[i].col : (ULONG)casos[i].col;
                llenar_fondo();
                s0_dec(c, "ansi_apiret", v_setansi(ansi ? ANSI_ON : ANSI_OFF));
                v_setcurpos(f, k);
                escribir_metodo(c, vio, casos[i].bytes, casos[i].n);
                if (casos[i].resto)
                    escribir_metodo(c, vio, casos[i].resto, casos[i].nresto);
                cursor(c, "fila", "col");
                diferencias(c);
                restaurar(c);
            }
        }
    }
}

/* --- Keyboard without intervention --------------------------------------------- */

static void teclado(void)
{
    static const ULONG cbs[] = { KBDINFO16, 0, 8, 12 };
    static const char *const nombres[] = { "kbdgetstatus", "kbdgetstatus_cb0", "kbdgetstatus_cb8",
                                           "kbdgetstatus_cb12" };
    UCHAR *p;
    ULONG i;

    s0_dec("kbdflushbuffer", "apiret", k_flush());
    b16_libre();
    p = b16(KBDKEYINFO16 + 6);
    s0_dec("kbdcharin_nowait", "apiret", k_charin(p, IO_NOWAIT, 0));
    s0_bytes("kbdcharin_nowait", "bytes", p, KBDKEYINFO16 + 6);
    b16_libre();
    p = b16(KBDKEYINFO16 + 6);
    s0_dec("kbdpeek", "apiret", k_peek(p));
    s0_bytes("kbdpeek", "bytes", p, KBDKEYINFO16 + 6);
    for (i = 0; i < sizeof cbs / sizeof cbs[0]; i++) {
        b16_libre();
        p = b16(16);
        p[0] = (UCHAR)cbs[i];
        p[1] = 0;
        s0_dec(nombres[i], "apiret", k_getstatus(p, 16, 0));
        s0_bytes(nombres[i], "bytes", p, 16);
    }
    b16_libre();
    p = b16(KBDKEYINFO16);
    s0_dec("kbdcharin_wait5", "apiret", k_charin(p, 5, 0));
}

/* --- Manual keyboard case (decision 7) ----------------------------------------------- */

static void tecla_registrar(const char *c, const char *campo, UCHAR *p, ULONG rc)
{
    s0_dec(c, campo, rc);
    s0_bytes(c, "bytes", p, KBDKEYINFO16);
}

/* Second review of R2 (decision 2 of R4): the 95 printable characters 0x20 to
 * 0x7E, typed as one given line with KEYB US and read one by one; each read
 * records the expected character and the KBDKEYINFO. The 18 keys of decision
 * 7 were observed in the runs of 14 November 2026. */
static void manual(void)
{
    static const char pre[] = "\r\nVIOKBD: escriba exactamente esta linea de 95 caracteres, sin Intro:\r\n";
    static const char post[] = "\r\n";
    static char linea95[95];
    static char campo[8];
    static const char d[] = "0123456789ABCDEF";
    UCHAR *p;
    ULONG i;

    v_setansi(ANSI_OFF);
    b16_libre();
    p = b16(16);
    p[0] = KBDINFO16;
    p[1] = 0;
    s0_dec("manual_estado", "apiret", k_getstatus(p, 16, 0));
    s0_bytes("manual_estado", "bytes", p, 16);
    for (i = 0; i < 95; i++)
        linea95[i] = (char)(0x20 + i);
    tty(pre, sizeof pre - 1);
    tty(linea95, sizeof linea95);
    tty(post, sizeof post - 1);
    k_flush();
    for (i = 0; i < 95; i++) {
        campo[0] = d[(0x20 + i) >> 4];
        campo[1] = d[(0x20 + i) & 0xF];
        campo[2] = 0;
        b16_libre();
        p = b16(KBDKEYINFO16);
        tecla_registrar(caso("car", campo, 0), "apiret", p, k_charin(p, IO_WAIT, 0));
        if (p[0] != 0x20 + i)
            s0_hex(caso("car", campo, 0), "distinto", p[0]);
    }
    v_setansi(ansi_inicial);
}

/* Review of the stop of R4: the nine printable characters without a scan code
 * after the line of 95 («"», «#», «'», «+», «:», «;», «=», «`» and «|»), one
 * per question like the 18 keys, with KEYB US. The prompt names the physical
 * key of a Spanish Mac keyboard (VIOKBD-LEEME.TXT); whatever pair arrives is
 * recorded. */
static void manual9(void)
{
    static const char *const teclas[][3] = {
        { "comillas", "\"", "Mayus y la tecla a la derecha de la enie" },
        { "numeral", "#", "Mayus y 3" },
        { "apostrofo", "'", "la tecla a la derecha de la enie" },
        { "mas", "+", "Mayus y la tecla de los signos de apertura de exclamacion e interrogacion" },
        { "dos_puntos", ":", "Mayus y la enie" },
        { "punto_y_coma", ";", "la enie" },
        { "igual", "=", "la tecla de los signos de apertura de exclamacion e interrogacion" },
        { "acento_grave", "`", "la tecla a la izquierda del 1, sin Mayus" },
        { "barra", "|", "Mayus y la tecla a la izquierda de Intro (la de la c cedilla)" },
    };
    static const char pre[] = "\r\nVIOKBD: para obtener ";
    static const char medio[] = " pulse ";
    static const char post[] = " y nada mas.\r\n";
    UCHAR *p;
    ULONG i, n;

    v_setansi(ANSI_OFF);
    for (i = 0; i < sizeof teclas / sizeof teclas[0]; i++) {
        tty(pre, sizeof pre - 1);
        tty(teclas[i][1], 1);
        tty(medio, sizeof medio - 1);
        for (n = 0; teclas[i][2][n]; n++)
            ;
        tty(teclas[i][2], n);
        tty(post, sizeof post - 1);
        k_flush();
        b16_libre();
        p = b16(KBDKEYINFO16);
        tecla_registrar(caso("tecla", teclas[i][0], 0), "apiret", p, k_charin(p, IO_WAIT, 0));
        if (p[0] != (UCHAR)teclas[i][1][0])
            s0_hex(caso("tecla", teclas[i][0], 0), "distinto", p[0]);
        b16_libre();
        p = b16(KBDKEYINFO16);
        tecla_registrar(caso("tecla", teclas[i][0], "resto"), "apiret", p, k_charin(p, IO_NOWAIT, 0));
    }
    v_setansi(ansi_inicial);
}

/* Spec H6, R8 (D-272, 4): KbdGetStatus over the same structures as the
 * variant ESTADO of VIOKBD32, to tell whether fsMask is a validated input:
 * zeroed, zeroed with fsMask 0x0009 (the value observed), zeroed with fsMask
 * 0xEEEE, and all 0xEE as in the run of R1; each with cb 10 and 12. */
static void estado_r8(void)
{
    static const char *const nombres[] = { "cero", "mascara9", "mascaraee", "todoee" };
    static const ULONG cbs[] = { KBDINFO16, 12 };
    UCHAR *p;
    ULONG i, j;

    for (i = 0; i < 4; i++)
        for (j = 0; j < 2; j++) {
            b16_libre();
            p = b16(16);
            if (i != 3)
                s0_llenar(p, 0, 16);
            if (i == 1)
                p[2] = 0x09;
            if (i == 2)
                p[2] = p[3] = 0xEE;
            p[0] = (UCHAR)cbs[j];
            p[1] = 0;
            s0_dec(caso("estado", nombres[i], j ? "cb12" : "cb10"), "apiret", k_getstatus(p, 16, 0));
            s0_bytes(caso("estado", nombres[i], j ? "cb12" : "cb10"), "bytes", p, 16);
        }
}

#ifdef VIOKBD_MANEJADOR
/*
 * PUNTERO (Spec H6b, R7; D-279, 2): VioGetCurPos with pusRow in the selector
 * of an object only reserved, which has no descriptor in os2sel4 (D-275, 1),
 * under the exception handler. Observes what OS/2 does: an error code or an
 * exception. ArcaOS only, as an observation of OS/2.
 */
static void puntero(void)
{
    void *r = 0;
    UCHAR *k;

    s0_dec("puntero", "reserva", DosAllocMem(&r, S0_TILE, PAG_READ | PAG_WRITE));
    b16_libre();
    k = b16(2);
    s0_dec("puntero", "apiret", v_getcurpos((UCHAR *)r, k, 0));
    s0_hex("puntero", "col", leer16(k));
}
#endif

/* --- Entry ------------------------------------------------------------------------ */

static ULONG autoprueba(void)
{
    UCHAR *f, *k;
    ULONG rc;

    b16_libre();
    f = b16(2);
    k = b16(2);
    rc = v_getcurpos(f, k, 0);
    s0_dec("autoprueba", "apiret", rc);
    s0_dec("autoprueba", "fila", leer16(f));
    s0_dec("autoprueba", "col", leer16(k));
    s0_dec("autoprueba", "canarios", (ULONG)canarios_ok());
    return rc == 0 && canarios_ok() && leer16(f) != 0xEEEE && leer16(k) != 0xEEEE;
}

#ifdef VIOKBD_DUAL
/* The base name of argv0 without «.EXE», in capitals, into ruta, followed by «.TXT». */
static void nombre_propio(const char *linea, char *ruta, ULONG max)
{
    const char *base = linea, *q;
    ULONG n = 0;

    for (q = linea; *q; q++) {
        if (*q == '\\' || *q == '/' || *q == ':')
            base = q + 1;
    }
    while (base[n] && base[n] != '.' && n + 5 < max) {
        ruta[n] = base[n] >= 'a' && base[n] <= 'z' ? (char)(base[n] - 'a' + 'A') : base[n];
        n++;
    }
    ruta[n++] = '.';
    ruta[n++] = 'T';
    ruta[n++] = 'X';
    ruta[n++] = 'T';
    ruta[n] = 0;
}
#endif

static ULONG correr(const S0_ENTRADA *e)
{
    static char ruta[260];
    static const UCHAR blanco[2] = { ' ', 0x07 };
#ifdef VIOKBD_MANEJADOR
    EXCEPTIONREGISTRATIONRECORD reg;
#endif
#ifndef VIOKBD_DUAL
    const char *arg = s0_args(e->linea);
#endif
    ULONG h = 0, accion, n = 0, i, tipo = 0, attr = 0, base;
    void *bloque = 0;
    int es_manual, es_manual9, es_estado, es_puntero = 0;
    APIRET rc;

#ifdef VIOKBD_DUAL
    nombre_propio(e->linea, ruta, sizeof ruta);
    es_manual = s0_es(ruta, "VIOKBDM.TXT");
    es_manual9 = s0_es(ruta, "VIOKBD9.TXT");
    es_estado = 0;
#ifdef VIOKBD_XCPT
    es_puntero = s0_es(ruta, "VIOKBDP.TXT");
#endif
    (void)n;
#else
    while (arg[n] && arg[n] != ' ' && n < sizeof ruta - 1) {
        ruta[n] = arg[n];
        n++;
    }
    ruta[n] = 0;
    while (arg[n] == ' ')
        n++;
    es_manual = s0_es(arg + n, "MANUAL");
    es_manual9 = s0_es(arg + n, "MANUAL9");
    es_estado = s0_es(arg + n, "ESTADO");
    es_puntero = s0_es(arg + n, "PUNTERO");
#endif
    if (ruta[0] == 0)
        return 1;
    rc = DosOpen(ruta, &h, &accion, 0, FILE_NORMAL, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0);
    if (rc != 0)
        return 1;
    s0_salida(h);
    s0_ini("VIOKBD");
    s0_texto("ctx", "variante", es_puntero ? "PUNTERO" : es_estado ? "ESTADO" : es_manual9 ? "MANUAL9" : es_manual ? "MANUAL" : "AUTO", 8);
    s0_dec("htype1", "apiret", DosQueryHType(1, &tipo, &attr));
    s0_hex("htype1", "tipo", tipo);
    s0_hex("htype1", "attr", attr);

#ifdef VIOKBD_MANEJADOR
    s0_xcpt_caso("viokbd");
    reg.prev_structure = 0;
    reg.ExceptionHandler = s0_xcpt_manejador;
    s0_dec("manejador", "apiret", DosSetExceptionHandler(&reg));
#endif

    /* Three 64 KB tiles: two aligned blocks, the 16-bit stack and the
     * buffers, fit in any 4 KB-aligned allocation of 192 KB. */
    rc = DosAllocMem(&bloque, 3 * S0_TILE, PAG_READ | PAG_WRITE | PAG_COMMIT | OBJ_TILE);
    s0_dec("bloque", "apiret", rc);
    if (rc != 0)
        return 2;
    base = ((ULONG)bloque + S0_TILE - 1) & ~(S0_TILE - 1);
    s0_hex("ctx", "bloque", (ULONG)bloque);
    s0_hex("ctx", "pila16", base);
    s0_hex("ctx", "zona", base + S0_TILE);
    if (base + 2 * S0_TILE > S0_TILED_FIN)
        fallo("bloque_alto", base);
    s0_pila16((void *)base);
    zona = (UCHAR *)(base + S0_TILE);
    for (i = 0; i < V16_N; i++)
        s0_hex("ctx", "dir16", viokbd_dir16(i));

    if (!autoprueba()) {
        s0_dec("autoprueba", "fallo", 1);
        return 2;
    }
    ansi_inicial = getansi();
    s0_dec("ansi_inicial", "valor", ansi_inicial);
    s0_xcpt_caso("modo");
    modo();
    if (es_puntero) {
#ifdef VIOKBD_MANEJADOR
        s0_xcpt_caso("puntero");
        puntero();
#endif
    } else if (es_estado) {
        s0_xcpt_caso("estado");
        estado_r8();
    } else if (es_manual9) {
        s0_xcpt_caso("manual9");
        manual9();
    } else if (es_manual) {
        s0_xcpt_caso("manual");
        manual();
    } else {
        s0_xcpt_caso("posicion");
        posicion();
        s0_xcpt_caso("handles");
        handles();
        s0_xcpt_caso("escrituras");
        escrituras();
        s0_xcpt_caso("lecturas");
        lecturas();
        s0_xcpt_caso("desplazamientos");
        desplazamientos();
        s0_xcpt_caso("modo_barrido");
        barrido_modo();
        s0_xcpt_caso("atributo");
        atributo();
        s0_xcpt_caso("sgr");
        sgr();
        s0_xcpt_caso("bytes");
        bytes();
        s0_xcpt_caso("teclado");
        teclado();
    }

    /* The screen left blank with the initial ANSI state. */
    v_setansi(ansi_inicial);
    b16_libre();
    zona[0] = blanco[0];
    zona[1] = blanco[1];
    v_scrollup(0, 0, 0xFFFF, 0xFFFF, 0xFFFF, zona);
    v_setcurpos(0, 0);
    s0_dec("ansi_final", "valor", getansi());
#ifdef VIOKBD_MANEJADOR
    DosUnsetExceptionHandler(&reg);
#endif
    DosFreeMem(bloque);
    s0_dec("fin", "ok", 1);
    return 0;
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG codigo = correr(e);

    /* Before the output file exists (1), the line goes to handle 1. */
    terminar(codigo);
    return codigo;
}
