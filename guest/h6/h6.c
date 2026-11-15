/*
 * H6.EXE: acceptance program of hito 6 (Spec H6, R8; D-261, D-270, D-272).
 * The same source runs on os2sel4 (linked against TEXT32.LIB) and on ArcaOS
 * (against OS2CHAR2.LIB). It takes no arguments and uses only the subset,
 * DosWrite and DosExit. VioGetMode is called only with the full cb.
 *
 * Every case has a class of D-272 (h6.h): O, the same result in every
 * reference; D, a documented difference, where only the value of each
 * reference is accepted; S, unresolved, reported and outside the
 * acceptance. The program runs every case, also after a failure, and at the
 * end writes the result of each one with DosWrite to handle 2 (the report;
 * handle 1 is part of what is tested and is never redirected). The exit
 * code is the number of the first case whose result does not meet its
 * contract, or 0. What it expects is «Lo observado en R1» of
 * docs/specs/H6.md and the run of VIOKBD32 (D-272).
 *
 * The program first writes with DosWrite at the cursor, while the session is
 * still in stream mode (decision 3), and reads it back with VioReadCellStr.
 * Then it clears the screen and exercises every function at fixed positions,
 * writes with DosWrite again in screen mode, reads the keys of H6_LISTA and
 * leaves a final screen that depends only on the dimensions; the report
 * comes after it (scripts/h6_comprobar.py).
 */

#include "h6.h"

static ULONG filas, cols;
static UCHAR celdas[H6_CELDAS_MAX * 2];
static UCHAR info[64];

/* Result of every case: its class, whether it ran and its value. */
static UCHAR clase[H6_CASOS + 1];
static UCHAR corrio[H6_CASOS + 1];
static ULONG valor[H6_CASOS + 1];
static ULONG primero;

static ULONG largo(const char *s)
{
    ULONG n = 0;

    while (s[n])
        n++;
    return n;
}

static ULONG le16(const UCHAR *p)
{
    return (ULONG)p[0] | (ULONG)p[1] << 8;
}

static ULONG le32(const UCHAR *p)
{
    return le16(p) | le16(p + 2) << 16;
}

static void llenar(UCHAR *p, UCHAR v, ULONG n)
{
    while (n-- > 0)
        *p++ = v;
}

/* Case n of class O: its result is ok or not. */
static void caso_o(ULONG n, int ok)
{
    clase[n] = H6_O;
    corrio[n] = 1;
    valor[n] = ok ? 1 : 0;
    if (!ok && primero == 0)
        primero = n;
}

/* Case n of class D: the value v must be one of the two references. */
static void caso_d(ULONG n, ULONG v, ULONG os2sel4, ULONG os2char2)
{
    clase[n] = H6_D;
    corrio[n] = 1;
    valor[n] = v;
    if (v != os2sel4 && v != os2char2 && primero == 0)
        primero = n;
}

/* Case n of class S: only reported. */
static void caso_s(ULONG n, ULONG v)
{
    clase[n] = H6_S;
    corrio[n] = 1;
    valor[n] = v;
}

/* 1 if the n cells at (f, c) have the characters of s and, when at is not 0,
 * the attribute at. */
static int ver(ULONG f, ULONG c, const char *s, UCHAR at)
{
    ULONG n = largo(s), cb = 2 * n, i;

    if (VioReadCellStr(celdas, &cb, f, c, 0) != 0 || cb != 2 * n)
        return 0;
    for (i = 0; i < n; i++) {
        if (celdas[2 * i] != (UCHAR)s[i])
            return 0;
        if (at != 0 && celdas[2 * i + 1] != at)
            return 0;
    }
    return 1;
}

static int cursor_en(ULONG f, ULONG c)
{
    ULONG r = 0xFFFFu, k = 0xFFFFu;

    return VioGetCurPos(&r, &k, 0) == 0 && r == f && k == c;
}

/* Only the documented fields that do not depend on provisional values.
 * Returns 0 if the dimensions do not allow the rest of the program. */
static int modo(void)
{
    APIRET rc;

    llenar(info, 0xEE, sizeof info);
    info[VMI_CB] = VIOMODEINFO_CB;
    info[VMI_CB + 1] = 0;
    rc = VioGetMode(info, 0);
    caso_o(H6_MODO_RC, rc == 0);
    caso_d(H6_MODO_CB, le16(info + VMI_CB), H6_CB_OS2SEL4, H6_CB_OS2CHAR2);
    filas = le16(info + VMI_ROW);
    cols = le16(info + VMI_COL);
    caso_o(H6_MODO_DIM, rc == 0 && filas >= 16 && cols >= 64 && filas * cols <= H6_CELDAS_MAX);
    caso_o(H6_MODO_LONGITUD, le32(info + VMI_BUF_LENGTH) == filas * cols * 2);
    return rc == 0 && filas >= 16 && cols >= 64 && filas * cols <= H6_CELDAS_MAX;
}

/* DosWrite to handle 1 in stream mode: the text lands at the cursor. */
static void flujo(void)
{
    static const char texto[] = "h6: flujo";
    ULONG f = 0, c = 0, n = 0;
    int ok;

    ok = VioGetCurPos(&f, &c, 0) == 0;
    if (ok && c + sizeof texto > cols)
        ok = DosWrite(1, "\r\n", 2, &n) == 0 && VioGetCurPos(&f, &c, 0) == 0;
    caso_o(H6_FLUJO_POS, ok);
    caso_o(H6_FLUJO_WRITE, DosWrite(1, texto, sizeof texto - 1, &n) == 0 && n == sizeof texto - 1);
    caso_o(H6_FLUJO_CURSOR, cursor_en(f, c + sizeof texto - 1));
    caso_o(H6_FLUJO_CELDAS, ver(f, c, texto, 0));
}

static void ansi(void)
{
    ULONG v = 9;

    caso_o(H6_ANSI_INICIAL, VioGetAnsi(&v, 0) == 0 && v == ANSI_ON);
    caso_o(H6_ANSI_CAMBIO, VioSetAnsi(ANSI_OFF, 0) == 0 && VioGetAnsi(&v, 0) == 0 && v == ANSI_OFF
                               && VioSetAnsi(ANSI_ON, 0) == 0 && VioGetAnsi(&v, 0) == 0 && v == ANSI_ON);
}

static void handles(void)
{
    ULONG f, c;

    caso_o(H6_VIO_HANDLE, VioGetCurPos(&f, &c, 1) == ERROR_VIO_INVALID_HANDLE);
    caso_o(H6_KBD_HANDLE, KbdFlushBuffer(1) == ERROR_KBD_INVALID_HANDLE);
}

/* The first call that changes the screen: from here on, screen mode. */
static void borrar(void)
{
    static const UCHAR blanco[2] = { ' ', 0x07 };
    ULONG f, i, cb;
    int ok = 1;

    caso_o(H6_BORRAR, VioScrollUp(0, 0, 0xFFFFu, 0xFFFFu, 0xFFFFu, blanco, 0) == 0);
    for (f = 0; f < filas && ok; f++) {
        cb = 2 * cols;
        if (VioReadCellStr(celdas, &cb, f, 0, 0) != 0 || cb != 2 * cols)
            ok = 0;
        for (i = 0; i < cols && ok; i++)
            if (celdas[2 * i] != ' ' || celdas[2 * i + 1] != 0x07)
                ok = 0;
    }
    caso_o(H6_BORRAR_CELDAS, ok);
}

static void escrituras(void)
{
    /* ESC[0m gives the attribute 0x07 and ESC[1;31m 0x0C (row «ESC[…m en
     * ArcaOS» of docs/fuentes.md). */
    static const char tty[] = "\x1b[0mHola\x1b[1;31mX\x1b[0m";
    static const UCHAR cd[4] = { 'C', 0x1E, 'D', 0x1E };

    caso_o(H6_SETPOS, VioSetCurPos(2, 5, 0) == 0);
    caso_o(H6_GETPOS, cursor_en(2, 5));
    caso_o(H6_TTY, VioWrtTTY(tty, sizeof tty - 1, 0) == 0);
    caso_o(H6_TTY_CELDAS, ver(2, 5, "Hola", 0x07) && ver(2, 9, "X", 0x0C));
    caso_o(H6_TTY_CURSOR, cursor_en(2, 10));
    caso_o(H6_CHARSTR, VioWrtCharStr("abc", 3, 4, 0, 0) == 0);
    caso_o(H6_CHARSTR_CELDAS, ver(4, 0, "abc", 0x07));
    caso_o(H6_CHARSTR_CURSOR, cursor_en(2, 10));
    caso_o(H6_CELLSTR, VioWrtCellStr(cd, sizeof cd, 5, 0, 0) == 0);
    caso_o(H6_CELLSTR_CELDAS, ver(5, 0, "CD", 0x1E));
    /* At the last column the text goes on in the next row. */
    caso_o(H6_AJUSTE, VioWrtCharStr("XY", 2, 6, cols - 1, 0) == 0);
    caso_o(H6_AJUSTE_CELDAS, ver(6, cols - 1, "X", 0x07) && ver(7, 0, "Y", 0x07));
}

static void errores(void)
{
    ULONG cb = 5;

    caso_o(H6_FILA, VioSetCurPos(filas, 0, 0) == ERROR_VIO_ROW);
    caso_o(H6_COLUMNA, VioSetCurPos(0, cols, 0) == ERROR_VIO_COL);
    caso_o(H6_CHARSTR_FILA, VioWrtCharStr("z", 1, filas, 0, 0) == ERROR_VIO_ROW);
    caso_o(H6_ERROR_CURSOR, cursor_en(2, 10));
    /* An odd length is rounded down. */
    llenar(celdas, 0xEE, 8);
    caso_o(H6_LEER_IMPAR, VioReadCellStr(celdas, &cb, 4, 0, 0) == 0 && cb == 4 && celdas[0] == 'a'
                              && celdas[2] == 'b' && celdas[4] == 0xEE);
}

static void desplazar(void)
{
    static const UCHAR punto[2] = { '.', 0x07 };

    caso_o(H6_SCROLL, VioScrollUp(4, 0, 5, cols - 1, 1, punto, 0) == 0);
    caso_o(H6_SCROLL_CELDAS, ver(4, 0, "CD", 0x1E) && ver(5, 0, "...", 0x07));
}

/* DosWrite to handle 1 in screen mode goes through the buffer. */
static void pantalla(void)
{
    static const char texto[] = "h6: pantalla\r\n";
    ULONG n = 0;

    caso_o(H6_PANTALLA_WRITE, VioSetCurPos(10, 0, 0) == 0 && DosWrite(1, texto, sizeof texto - 1, &n) == 0
                                  && n == sizeof texto - 1);
    caso_o(H6_PANTALLA_CELDAS, ver(10, 0, "h6: pantalla", 0x07));
    caso_o(H6_PANTALLA_CURSOR, cursor_en(11, 0));
}

/* KBDKEYINFO without a key: only fbStatus is checked («Lo observado en R1»). */
static UCHAR *tecla_vacia(void)
{
    llenar(info, 0xEE, sizeof info);
    return info;
}

/* The key in info: character, scan code, fbStatus, ucUniChar and VKey. */
static int tecla_es(ULONG ch, UCHAR scan, UCHAR estado, ULONG uni, ULONG vkey)
{
    return le16(info + KKI_CHAR) == ch && info[KKI_SCAN] == scan && info[KKI_STATUS] == estado
           && le16(info + KKI_UNICHAR) == uni && le16(info + KKI_VKEY) == vkey;
}

static void teclado(void)
{
    APIRET rc;

    caso_o(H6_FLUSH, KbdFlushBuffer(0) == 0);
    /* KbdGetStatus: unresolved on os2char2.dll (D-272, 4). The value of 38
     * is the APIRET; the one of 39, fsMask in the high half and
     * chTurnAround in the low one, when the call gives 0. */
    llenar(info, 0xEE, sizeof info);
    info[KI_CB] = KBDINFO_CB;
    info[KI_CB + 1] = 0;
    rc = KbdGetStatus(info, 0);
    caso_s(H6_STATUS, rc);
    caso_s(H6_STATUS_VALORES, rc == 0 ? le16(info + KI_MASK) << 16 | le16(info + KI_TURNAROUND) : 0);
    caso_o(H6_NOWAIT_VACIA, KbdCharIn(tecla_vacia(), IO_NOWAIT, 0) == 0 && info[KKI_STATUS] == 0);
    caso_o(H6_PEEK_VACIA, KbdPeek(tecla_vacia(), 0) == 0 && info[KKI_STATUS] == 0);
    caso_d(H6_IOWAIT, KbdCharIn(tecla_vacia(), 5, 0), H6_WAIT5_OS2SEL4, H6_WAIT5_OS2CHAR2);

    /* The list of keys, on a row of its own. */
    caso_o(H6_LISTA_ESCRIBIR, VioWrtCharStr(H6_LISTA, largo(H6_LISTA), 20, 0, 0) == 0);
    rc = KbdCharIn(tecla_vacia(), IO_WAIT, 0);
    caso_o(H6_TECLA_A, rc == 0 && tecla_es('a', 0x1E, 0x40, 'a', 0));
    /* Intro: KbdPeek until it comes, then the same key without waiting. */
    do
        rc = KbdPeek(tecla_vacia(), 0);
    while (rc == 0 && (info[KKI_STATUS] == 0 || info[KKI_STATUS] == 0xEE));
    caso_o(H6_TECLA_INTRO_PEEK, rc == 0 && tecla_es(0x0D, 0x1C, 0x40, 0x0D, 0x08));
    rc = KbdCharIn(tecla_vacia(), IO_NOWAIT, 0);
    caso_o(H6_TECLA_INTRO, rc == 0 && tecla_es(0x0D, 0x1C, 0x40, 0x0D, 0x08));
    rc = KbdCharIn(tecla_vacia(), IO_WAIT, 0);
    caso_o(H6_TECLA_FLECHA, rc == 0 && tecla_es(0xE0, 0x48, 0x42, 0, 0x16));
    rc = KbdCharIn(tecla_vacia(), IO_WAIT, 0);
    caso_o(H6_TECLA_F1, rc == 0 && tecla_es(0x00, 0x3B, 0x42, 0, 0x20));
}

/* The final screen in one call, read back row by row; the cursor at (0, 0). */
static void final(void)
{
    ULONG f, c, cb;
    int ok = 1;

    for (f = 0; f < filas; f++)
        for (c = 0; c < cols; c++) {
            celdas[2 * (f * cols + c)] = H6_CAR(f, c, cols);
            celdas[2 * (f * cols + c) + 1] = H6_ATR(f, c);
        }
    caso_o(H6_FINAL, VioWrtCellStr(celdas, 2 * filas * cols, 0, 0, 0) == 0);
    for (f = 0; f < filas && ok; f++) {
        cb = 2 * cols;
        if (VioReadCellStr(celdas, &cb, f, 0, 0) != 0 || cb != 2 * cols)
            ok = 0;
        for (c = 0; c < cols && ok; c++)
            if (celdas[2 * c] != H6_CAR(f, c, cols) || celdas[2 * c + 1] != H6_ATR(f, c))
                ok = 0;
    }
    caso_o(H6_FINAL_CELDAS, ok);
    caso_o(H6_FINAL_CURSOR, VioSetCurPos(0, 0, 0) == 0 && cursor_en(0, 0));
}

/* --- Report: «h6: <n><class>=<value> ...» lines on handle 2 ------------------- */

static char linea[160];
static ULONG largo_linea;

static void poner(const char *s)
{
    while (*s && largo_linea < sizeof linea)
        linea[largo_linea++] = *s++;
}

static void poner_dec(ULONG v)
{
    char t[12];
    ULONG n = 0;

    do {
        t[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    while (n && largo_linea < sizeof linea)
        linea[largo_linea++] = t[--n];
}

static void poner_hex(ULONG v)
{
    static const char d[] = "0123456789ABCDEF";
    int i;

    for (i = 28; i >= 0; i -= 4)
        if (largo_linea < sizeof linea)
            linea[largo_linea++] = d[(v >> i) & 0xF];
}

/* Every line takes one row: it is padded with spaces to the width less one
 * and ends with CR LF, so that on the screen of os2sel4 each line of the
 * report is a row (scripts/h6_comprobar.py reads them from COM1). */
static void volcar(ULONG ancho)
{
    ULONG n = 0;

    while (largo_linea < ancho - 1 && largo_linea < sizeof linea - 2)
        linea[largo_linea++] = ' ';
    linea[largo_linea++] = '\r';
    linea[largo_linea++] = '\n';
    DosWrite(2, linea, largo_linea, &n);
    largo_linea = 0;
}

static void informe(void)
{
    ULONG ancho = cols >= 64 && cols <= 132 ? cols : 80, i, en_linea = 0;
    char c[3];

    poner("h6: informe primero=");
    poner_dec(primero);
    volcar(ancho);
    for (i = 1; i <= H6_CASOS; i++) {
        if (en_linea == 0)
            poner("h6:");
        poner(" ");
        poner_dec(i);
        c[0] = corrio[i] ? (char)clase[i] : '?';
        c[1] = '=';
        c[2] = 0;
        poner(c);
        if (!corrio[i])
            poner("-");
        else if (clase[i] == H6_O)
            poner(valor[i] ? "ok" : "no");
        else if (i == H6_STATUS_VALORES)
            poner_hex(valor[i]);
        else
            poner_dec(valor[i]);
        if (++en_linea == 8) {
            volcar(ancho);
            en_linea = 0;
        }
    }
    if (en_linea)
        volcar(ancho);
}

ULONG __syscall h6_main(void)
{
    if (modo()) {
        flujo();
        ansi();
        handles();
        borrar();
        escrituras();
        errores();
        desplazar();
        pantalla();
        teclado();
        final();
    }
    informe();
    return primero;
}
