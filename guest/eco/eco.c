/*
 * ECO.EXE: the demonstration program of the interactive console (Spec H8,
 * R5). It clears the screen, writes a header and echoes every key with
 * VioWrtTTY until Esc:
 *  - a printable character (0x20 to 0x7E) as it is;
 *  - Enter as CR LF, Backspace as backspace, space, backspace, Tab as Tab;
 *  - any other key as «<cc:ss>», its chChar and chScan in hexadecimal (an
 *    arrow, a function key, an editing key or Ctrl+letter), so that the key
 *    can be seen on the screen.
 * Esc ends the program with DosExit(EXIT_PROCESS, 0). A failed KbdCharIn
 * ends it with 1, a failed VioWrtTTY with 2, a failed VioScrollUp with 3.
 *
 * Open Watcom C without runtime (-zl); it imports only the subset of TEXT32
 * (guest/h6/text32.h) and DosExit (eco.lnk). The structures are bytes with
 * the offsets of «KBDKEYINFO de 32 bits» (docs/fuentes.md).
 */

typedef unsigned long ULONG;
typedef unsigned char UCHAR;
typedef ULONG APIRET;

#include "text32.h"

#define ESC 0x1Bu
#define CR 0x0Du
#define BS 0x08u
#define TAB 0x09u
#define ATR_NORMAL 0x07u

static const char cabecera[] = "os2sel4: ECO (Spec H8, R5). Escriba; Esc termina.\r\n\r\n";
static const char hex[] = "0123456789ABCDEF";

static ULONG largo(const char *s)
{
    ULONG n = 0;

    while (s[n] != 0)
        n++;
    return n;
}

static int escribir(const char *p, ULONG n)
{
    return VioWrtTTY(p, n, 0) != 0;
}

ULONG __syscall eco_main(void)
{
    static const UCHAR blanco[2] = { ' ', ATR_NORMAL };
    UCHAR info[KBDKEYINFO_CB];
    char marca[7];

    /* The whole screen: one write of every cell (the measurement of R5). */
    if (VioScrollUp(0, 0, 0xFFFFu, 0xFFFFu, 0xFFFFu, blanco, 0) != 0)
        return 3;
    if (VioSetCurPos(0, 0, 0) != 0 || escribir(cabecera, largo(cabecera)))
        return 2;
    for (;;) {
        UCHAR c, s;

        if (KbdCharIn(info, IO_WAIT, 0) != 0)
            return 1;
        c = info[KKI_CHAR];
        s = info[KKI_SCAN];
        if (c == ESC && s == 0x01u)
            break;
        if (c == CR) {
            if (escribir("\r\n", 2))
                return 2;
        } else if (c == BS) {
            if (escribir("\b \b", 3))
                return 2;
        } else if ((c >= 0x20u && c <= 0x7Eu) || c == TAB) {
            if (escribir((const char *)&c, 1))
                return 2;
        } else {
            marca[0] = '<';
            marca[1] = hex[c >> 4];
            marca[2] = hex[c & 0xFu];
            marca[3] = ':';
            marca[4] = hex[s >> 4];
            marca[5] = hex[s & 0xFu];
            marca[6] = '>';
            if (escribir(marca, sizeof marca))
                return 2;
        }
    }
    return 0;
}
