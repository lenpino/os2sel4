/*
 * Definitions of H6.EXE (Spec H6, R8): the acceptance program of the 32-bit
 * console API. Open Watcom C without runtime (-zl); besides the subset
 * (text32.h) it imports only DosWrite and DosExit (h6.lnk).
 */

#ifndef H6_H
#define H6_H

typedef unsigned long ULONG;
typedef unsigned char UCHAR;
typedef ULONG APIRET;

#include "text32.h"

#define EXIT_PROCESS 1u

/* «Firmas de las 11 APIs»: Control Program API, pp. 90-91 and 277-278. */
APIRET __syscall DosWrite(ULONG hFile, const void *pBuffer, ULONG cbWrite, ULONG *pcbActual);
void __syscall DosExit(ULONG action, ULONG result);

/* The largest screen the program accepts: its buffer holds one screen of
 * cells. */
#define H6_CELDAS_MAX 8192u

/* Keys the program asks for, in this order (decision 7 of the spec; the
 * values are those of «Lo observado en R1», table «Teclas», and of the run of
 * VIOKBD32 for ucUniChar and VKey). The bridge of os2sel4
 * (scripts/h6s_puente.py) waits for this exact text on COM1. */
#define H6_LISTA "H6: pulse en orden: a, Intro, flecha arriba, F1"

/* The final screen: one cell per position, a function of the row and column
 * only, so that scripts/h6_comprobar.py derives it from the dimensions. */
#define H6_CAR(f, c, cols) ((UCHAR)('A' + ((f) * (cols) + (c)) % 26u))
#define H6_ATR(f, c) ((UCHAR)((1u + ((f) + (c)) % 15u) | (((f) % 8u) << 4) | ((c) % 10u == 0 ? 0x80u : 0u)))

/* Classes of the cases (D-272, 5): O, the same result in every reference;
 * D, a documented difference, where only the value defined for each
 * reference is accepted (closed list of the spec); S, unresolved, reported
 * and outside the acceptance (since the close of R8 no case is S). */
#define H6_O 'O'
#define H6_D 'D'
#define H6_S 'S'

/* Cases, numbered in the order they run (guest/h6/README.md). The exit
 * code is the number of the first case whose result does not meet its
 * contract, or 0. */
enum {
    H6_MODO_RC = 1, H6_MODO_CB, H6_MODO_DIM, H6_MODO_LONGITUD,
    H6_FLUJO_POS = 5, H6_FLUJO_WRITE, H6_FLUJO_CURSOR, H6_FLUJO_CELDAS,
    H6_ANSI_INICIAL = 9, H6_ANSI_CAMBIO,
    H6_VIO_HANDLE = 11, H6_KBD_HANDLE,
    H6_BORRAR = 13, H6_BORRAR_CELDAS,
    H6_SETPOS = 15, H6_GETPOS,
    H6_TTY = 17, H6_TTY_CELDAS, H6_TTY_CURSOR,
    H6_CHARSTR = 20, H6_CHARSTR_CELDAS, H6_CHARSTR_CURSOR,
    H6_CELLSTR = 23, H6_CELLSTR_CELDAS,
    H6_AJUSTE = 25, H6_AJUSTE_CELDAS,
    H6_FILA = 27, H6_COLUMNA, H6_CHARSTR_FILA, H6_ERROR_CURSOR,
    H6_LEER_IMPAR = 31,
    H6_SCROLL = 32, H6_SCROLL_CELDAS,
    H6_PANTALLA_WRITE = 34, H6_PANTALLA_CELDAS, H6_PANTALLA_CURSOR,
    H6_FLUSH = 37,
    H6_STATUS = 38, H6_STATUS_VALORES,
    H6_NOWAIT_VACIA = 40, H6_PEEK_VACIA, H6_IOWAIT,
    H6_LISTA_ESCRIBIR = 43,
    H6_TECLA_A = 44, H6_TECLA_INTRO_PEEK, H6_TECLA_INTRO, H6_TECLA_FLECHA, H6_TECLA_F1,
    H6_FINAL = 49, H6_FINAL_CELDAS, H6_FINAL_CURSOR,
    H6_CASOS = 51
};

/* Documented differences (D-272; spec H6, criterion 5): the value of each
 * reference. */
#define H6_CB_OS2SEL4 36u       /* VioGetMode, cb = 36: the rule of R7 */
#define H6_CB_OS2CHAR2 34u      /* the same call on os2char2.dll */
#define H6_WAIT5_OS2SEL4 375u   /* KbdCharIn, Wait = 5: kbd.doc and the 16-bit API */
#define H6_WAIT5_OS2CHAR2 0u    /* the same call on os2char2.dll */
/* KbdGetStatus with cb = 10 over a KBDINFO filled with 0xEE (D-272, 4): 0 with
 * fsMask 0x0009 and chTurnAround 0x000D on os2sel4 (kbd.doc and the 16-bit
 * API); 378 without writing on os2char2.dll, which validates fsMask. */
#define H6_STATUS_OS2SEL4 0u
#define H6_STATUS_OS2CHAR2 378u
#define H6_VALORES_OS2SEL4 0x0009000Du
#define H6_VALORES_OS2CHAR2 0u

#endif
