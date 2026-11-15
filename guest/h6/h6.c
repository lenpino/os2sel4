/*
 * H6.EXE: acceptance program of hito 6 (Spec H6, R8; D-261, D-270). The same
 * source runs on os2sel4 (linked against TEXT32.LIB) and on ArcaOS (against
 * OS2CHAR2.LIB). It takes no arguments and uses only the subset, DosWrite
 * and DosExit. Every check has its own exit code (h6.h); the first one that
 * fails ends the program. What it expects is «Lo observado en R1» of
 * docs/specs/H6.md; the provisional values of R7 are left to the S0 probe
 * VIOKBD32 and are not checked here. VioGetMode is called only with the full
 * cb.
 *
 * The program first writes with DosWrite at the cursor, while the session is
 * still in stream mode (decision 3), and reads it back with VioReadCellStr.
 * Then it clears the screen and exercises every function at fixed positions,
 * writes with DosWrite again in screen mode, reads the keys of H6_LISTA and
 * leaves a final screen that depends only on the dimensions
 * (scripts/h6_comprobar.py).
 */

#include "h6.h"

static ULONG filas, cols;
static UCHAR celdas[H6_CELDAS_MAX * 2];
static UCHAR info[64];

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

/* Only the documented fields that do not depend on provisional values. */
static ULONG modo(void)
{
    llenar(info, 0xEE, sizeof info);
    info[VMI_CB] = VIOMODEINFO_CB;
    info[VMI_CB + 1] = 0;
    if (VioGetMode(info, 0) != 0)
        return H6_MODO_RC;
    if (le16(info + VMI_CB) != VIOMODEINFO_CB)
        return H6_MODO_CB;
    filas = le16(info + VMI_ROW);
    cols = le16(info + VMI_COL);
    if (filas < 16 || cols < 64 || filas * cols > H6_CELDAS_MAX)
        return H6_MODO_DIM;
    if (le32(info + VMI_BUF_LENGTH) != filas * cols * 2)
        return H6_MODO_LONGITUD;
    return H6_OK;
}

/* DosWrite to handle 1 in stream mode: the text lands at the cursor. */
static ULONG flujo(void)
{
    static const char texto[] = "h6: flujo";
    ULONG f, c, n = 0;

    if (VioGetCurPos(&f, &c, 0) != 0)
        return H6_FLUJO_POS;
    if (c + sizeof texto > cols) {
        if (DosWrite(1, "\r\n", 2, &n) != 0)
            return H6_FLUJO_WRITE;
        if (VioGetCurPos(&f, &c, 0) != 0)
            return H6_FLUJO_POS;
    }
    if (DosWrite(1, texto, sizeof texto - 1, &n) != 0 || n != sizeof texto - 1)
        return H6_FLUJO_WRITE;
    if (!cursor_en(f, c + sizeof texto - 1))
        return H6_FLUJO_CURSOR;
    if (!ver(f, c, texto, 0))
        return H6_FLUJO_CELDAS;
    return H6_OK;
}

static ULONG ansi(void)
{
    ULONG v = 9;

    if (VioGetAnsi(&v, 0) != 0 || v != ANSI_ON)
        return H6_ANSI_INICIAL;
    if (VioSetAnsi(ANSI_OFF, 0) != 0 || VioGetAnsi(&v, 0) != 0 || v != ANSI_OFF)
        return H6_ANSI_CAMBIO;
    if (VioSetAnsi(ANSI_ON, 0) != 0 || VioGetAnsi(&v, 0) != 0 || v != ANSI_ON)
        return H6_ANSI_CAMBIO;
    return H6_OK;
}

static ULONG handles(void)
{
    ULONG f, c;

    if (VioGetCurPos(&f, &c, 1) != ERROR_VIO_INVALID_HANDLE)
        return H6_VIO_HANDLE;
    if (KbdFlushBuffer(1) != ERROR_KBD_INVALID_HANDLE)
        return H6_KBD_HANDLE;
    return H6_OK;
}

/* The first call that changes the screen: from here on, screen mode. */
static ULONG borrar(void)
{
    static const UCHAR blanco[2] = { ' ', 0x07 };
    ULONG f, i, cb;

    if (VioScrollUp(0, 0, 0xFFFFu, 0xFFFFu, 0xFFFFu, blanco, 0) != 0)
        return H6_BORRAR;
    for (f = 0; f < filas; f++) {
        cb = 2 * cols;
        if (VioReadCellStr(celdas, &cb, f, 0, 0) != 0 || cb != 2 * cols)
            return H6_BORRAR_CELDAS;
        for (i = 0; i < cols; i++)
            if (celdas[2 * i] != ' ' || celdas[2 * i + 1] != 0x07)
                return H6_BORRAR_CELDAS;
    }
    return H6_OK;
}

static ULONG escrituras(void)
{
    /* ESC[0m gives the attribute 0x07 and ESC[1;31m 0x0C (row «ESC[…m en
     * ArcaOS» of docs/fuentes.md). */
    static const char tty[] = "\x1b[0mHola\x1b[1;31mX\x1b[0m";
    static const UCHAR cd[4] = { 'C', 0x1E, 'D', 0x1E };

    if (VioSetCurPos(2, 5, 0) != 0)
        return H6_SETPOS;
    if (!cursor_en(2, 5))
        return H6_GETPOS;
    if (VioWrtTTY(tty, sizeof tty - 1, 0) != 0)
        return H6_TTY;
    if (!ver(2, 5, "Hola", 0x07) || !ver(2, 9, "X", 0x0C))
        return H6_TTY_CELDAS;
    if (!cursor_en(2, 10))
        return H6_TTY_CURSOR;
    if (VioWrtCharStr("abc", 3, 4, 0, 0) != 0)
        return H6_CHARSTR;
    if (!ver(4, 0, "abc", 0x07))
        return H6_CHARSTR_CELDAS;
    if (!cursor_en(2, 10))
        return H6_CHARSTR_CURSOR;
    if (VioWrtCellStr(cd, sizeof cd, 5, 0, 0) != 0)
        return H6_CELLSTR;
    if (!ver(5, 0, "CD", 0x1E))
        return H6_CELLSTR_CELDAS;
    /* At the last column the text goes on in the next row. */
    if (VioWrtCharStr("XY", 2, 6, cols - 1, 0) != 0)
        return H6_AJUSTE;
    if (!ver(6, cols - 1, "X", 0x07) || !ver(7, 0, "Y", 0x07))
        return H6_AJUSTE_CELDAS;
    return H6_OK;
}

static ULONG errores(void)
{
    ULONG cb = 5;

    if (VioSetCurPos(filas, 0, 0) != ERROR_VIO_ROW)
        return H6_FILA;
    if (VioSetCurPos(0, cols, 0) != ERROR_VIO_COL)
        return H6_COLUMNA;
    if (VioWrtCharStr("z", 1, filas, 0, 0) != ERROR_VIO_ROW)
        return H6_CHARSTR_FILA;
    if (!cursor_en(2, 10))
        return H6_ERROR_CURSOR;
    /* An odd length is rounded down. */
    llenar(celdas, 0xEE, 8);
    if (VioReadCellStr(celdas, &cb, 4, 0, 0) != 0 || cb != 4 || celdas[0] != 'a' || celdas[2] != 'b'
        || celdas[4] != 0xEE)
        return H6_LEER_IMPAR;
    return H6_OK;
}

static ULONG desplazar(void)
{
    static const UCHAR punto[2] = { '.', 0x07 };

    if (VioScrollUp(4, 0, 5, cols - 1, 1, punto, 0) != 0)
        return H6_SCROLL;
    if (!ver(4, 0, "CD", 0x1E) || !ver(5, 0, "...", 0x07))
        return H6_SCROLL_CELDAS;
    return H6_OK;
}

/* DosWrite to handle 1 in screen mode goes through the buffer. */
static ULONG pantalla(void)
{
    static const char texto[] = "h6: pantalla\r\n";
    ULONG n = 0;

    if (VioSetCurPos(10, 0, 0) != 0 || DosWrite(1, texto, sizeof texto - 1, &n) != 0 || n != sizeof texto - 1)
        return H6_PANTALLA_WRITE;
    if (!ver(10, 0, "h6: pantalla", 0x07))
        return H6_PANTALLA_CELDAS;
    if (!cursor_en(11, 0))
        return H6_PANTALLA_CURSOR;
    return H6_OK;
}

/* KBDKEYINFO without a key: only fbStatus is checked («Lo observado en R1»). */
static UCHAR *tecla_vacia(void)
{
    llenar(info, 0xEE, sizeof info);
    return info;
}

static int tecla_es(UCHAR ch, UCHAR scan, UCHAR estado)
{
    return le16(info + KKI_CHAR) == ch && info[KKI_SCAN] == scan && info[KKI_STATUS] == estado;
}

static ULONG teclado(void)
{
    if (KbdFlushBuffer(0) != 0)
        return H6_FLUSH;
    llenar(info, 0xEE, sizeof info);
    info[KI_CB] = KBDINFO_CB;
    info[KI_CB + 1] = 0;
    if (KbdGetStatus(info, 0) != 0)
        return H6_STATUS;
    if (le16(info + KI_CB) != KBDINFO_CB || le16(info + KI_MASK) != 0x0009 || le16(info + KI_TURNAROUND) != 0x000D)
        return H6_STATUS_VALORES;
    if (KbdCharIn(tecla_vacia(), IO_NOWAIT, 0) != 0 || info[KKI_STATUS] != 0)
        return H6_NOWAIT_VACIA;
    if (KbdPeek(tecla_vacia(), 0) != 0 || info[KKI_STATUS] != 0)
        return H6_PEEK_VACIA;
    if (KbdCharIn(tecla_vacia(), 5, 0) != ERROR_KBD_INVALID_IOWAIT)
        return H6_IOWAIT;

    /* The list of keys, on a row of its own. */
    if (VioWrtCharStr(H6_LISTA, largo(H6_LISTA), 20, 0, 0) != 0)
        return H6_LISTA_ESCRIBIR;
    if (KbdCharIn(tecla_vacia(), IO_WAIT, 0) != 0 || !tecla_es('a', 0x1E, 0x40))
        return H6_TECLA_A;
    /* Intro: KbdPeek until it comes, then the same key without waiting. */
    do {
        if (KbdPeek(tecla_vacia(), 0) != 0)
            return H6_TECLA_INTRO_PEEK;
    } while (info[KKI_STATUS] == 0 || info[KKI_STATUS] == 0xEE);
    if (!tecla_es(0x0D, 0x1C, 0x40))
        return H6_TECLA_INTRO_PEEK;
    if (KbdCharIn(tecla_vacia(), IO_NOWAIT, 0) != 0 || !tecla_es(0x0D, 0x1C, 0x40))
        return H6_TECLA_INTRO;
    if (KbdCharIn(tecla_vacia(), IO_WAIT, 0) != 0 || !tecla_es(0xE0, 0x48, 0x42))
        return H6_TECLA_FLECHA;
    if (KbdCharIn(tecla_vacia(), IO_WAIT, 0) != 0 || !tecla_es(0x00, 0x3B, 0x42))
        return H6_TECLA_F1;
    return H6_OK;
}

/* The final screen in one call, read back row by row; the cursor at (0, 0). */
static ULONG final(void)
{
    ULONG f, c, cb;

    for (f = 0; f < filas; f++)
        for (c = 0; c < cols; c++) {
            celdas[2 * (f * cols + c)] = H6_CAR(f, c, cols);
            celdas[2 * (f * cols + c) + 1] = H6_ATR(f, c);
        }
    if (VioWrtCellStr(celdas, 2 * filas * cols, 0, 0, 0) != 0)
        return H6_FINAL;
    for (f = 0; f < filas; f++) {
        cb = 2 * cols;
        if (VioReadCellStr(celdas, &cb, f, 0, 0) != 0 || cb != 2 * cols)
            return H6_FINAL_CELDAS;
        for (c = 0; c < cols; c++)
            if (celdas[2 * c] != H6_CAR(f, c, cols) || celdas[2 * c + 1] != H6_ATR(f, c))
                return H6_FINAL_CELDAS;
    }
    if (VioSetCurPos(0, 0, 0) != 0 || !cursor_en(0, 0))
        return H6_FINAL_CURSOR;
    return H6_OK;
}

ULONG __syscall h6_main(void)
{
    static ULONG (*const pasos[])(void) = {
        modo, flujo, ansi, handles, borrar, escrituras, errores, desplazar, pantalla, teclado, final,
    };
    ULONG i, r;

    for (i = 0; i < sizeof pasos / sizeof pasos[0]; i++) {
        r = pasos[i]();
        if (r != H6_OK)
            return r;
    }
    return H6_OK;
}
