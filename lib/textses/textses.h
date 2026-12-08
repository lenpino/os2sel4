/*
 * Pure core of the text session (Spec H6, R4; D-263, D-266): a buffer of
 * rows x columns cells (character and attribute), the cursor, the TTY write
 * with its controls and the ANSI interpreter of the closed list (decision 2
 * of H6), the cell operations of VIO, the mode machine of decision 3, the
 * changed regions and their drawing as terminal sequences, and the keyboard
 * queue with the translator of input sequences (decision 7).
 *
 * Neutral C: no seL4, no OS/2 header (rule A1), no external symbols. The
 * behaviour follows «Lo observado en R1» of docs/specs/H6.md (ArcaOS 20.45,
 * probe VIOKBD, 16-bit VIO in a window). What the probe did not observe is
 * marked «not observed» where it is decided. Statuses are neutral; the facade
 * maps them to APIRET.
 */

#pragma once

#include <stdint.h>

/* Dimensions of the session (D-266), defined only here. */
#define TEXTSES_FILAS 25u
#define TEXTSES_COLUMNAS 80u
#define TEXTSES_CELDAS (TEXTSES_FILAS * TEXTSES_COLUMNAS)

/* Attribute after ESC[0m and of a new session (observed: 0x07). */
#define TEXTSES_ATRIBUTO_NORMAL 0x07u

/* Longest parameter list of an ANSI sequence kept by the interpreter; more
 * parameters are dropped (not observed). */
#define TEXTSES_ANSI_PARAMS 8u

/* Capacity of the keyboard queue (not observed in OS/2: a full queue drops
 * the new key and counts it). */
#define TEXTSES_COLA 32u

enum textses_estado {
    TEXTSES_OK = 0,
    TEXTSES_FILA,     /* row out of range (VIO 358) */
    TEXTSES_COLUMNA,  /* column out of range (VIO 359) */
};

enum textses_modo {
    TEXTSES_FLUJO = 0,   /* io.write goes to COM1 unchanged (D-63) */
    TEXTSES_PANTALLA,    /* COM1 is drawn from the buffer */
};

struct textses_celda {
    uint8_t c, a;   /* character and attribute */
};

/* Interpreter of output sequences: ESC, ESC[ and its parameters. */
struct textses_ansi {
    uint8_t fase;                       /* 0 text, 1 after ESC, 2 inside ESC[ */
    uint8_t privada;                    /* ESC[? ... */
    uint8_t n;                          /* parameters seen, at most TEXTSES_ANSI_PARAMS + 1 */
    uint8_t hay_digito;                 /* the current parameter has digits */
    uint16_t p[TEXTSES_ANSI_PARAMS];
};

/* Neutral key event (decision 7): character, scan code, shift state, whether
 * the key is not a character (an arrow or a function key) and time in ms. */
struct textses_tecla {
    uint8_t caracter, scan;
    uint8_t no_caracter;
    uint16_t estado;
    uint64_t tiempo;
};

struct textses {
    struct textses_celda celda[TEXTSES_CELDAS];
    uint32_t fila, col;                 /* cursor */
    uint8_t ansi_activo;                /* VioSetAnsi; on by default */
    uint8_t atributo;                   /* attribute of ANSI */
    struct textses_ansi ansi;
    enum textses_modo modo;
    uint8_t prefijo;                    /* the full redraw is pending */
    uint8_t cursor_movido;              /* the terminal cursor must be placed */
    uint16_t atr_terminal;              /* attribute the terminal has; 0xFFFF unknown */
    /* What the terminal shows after the last drawing (valid when prefijo is 0):
     * a region is trimmed to the cells that differ, so writing the same content
     * again sends nothing (D-271, 3). */
    struct textses_celda sombra[TEXTSES_CELDAS];
    /* Changed region of each row: columns [desde, hasta); empty if equal. */
    uint8_t desde[TEXTSES_FILAS], hasta[TEXTSES_FILAS];
    /* Keyboard. */
    struct textses_tecla cola[TEXTSES_COLA];
    uint32_t cola_ini, cola_n;
    uint32_t teclas_perdidas;           /* full queue */
    uint32_t secuencias_descartadas;    /* unknown input sequences */
    uint8_t entrada_fase;               /* 0, after ESC, after ESC[, after ESC O */
};

void textses_init(struct textses *s);

/* --- Output ------------------------------------------------------------------- */

/* Bytes of io.write (DosWrite to handles 0 to 2): the same interpreter as
 * VioWrtTTY (observed), without changing the mode. */
void textses_escribir(struct textses *s, const uint8_t *p, uint32_t n);

/* VIO. Each one that succeeds and changes the screen or the cursor moves
 * the session to screen mode (decision 3). */
enum textses_estado textses_vio_tty(struct textses *s, const uint8_t *p, uint32_t n);
enum textses_estado textses_vio_poner_cursor(struct textses *s, uint32_t fila, uint32_t col);
void textses_vio_cursor(const struct textses *s, uint32_t *fila, uint32_t *col);
enum textses_estado textses_vio_caracteres(struct textses *s, const uint8_t *p, uint32_t n, uint32_t fila,
                                           uint32_t col);
enum textses_estado textses_vio_celdas(struct textses *s, const uint8_t *p, uint32_t cb, uint32_t fila,
                                       uint32_t col);
/* *cb: bytes asked on entry, bytes copied on return. */
enum textses_estado textses_vio_leer(const struct textses *s, uint8_t *out, uint32_t *cb, uint32_t fila,
                                     uint32_t col);
enum textses_estado textses_vio_desplazar(struct textses *s, uint32_t arriba, uint32_t izq, uint32_t abajo,
                                          uint32_t der, uint32_t lineas, const uint8_t celda[2]);
void textses_vio_poner_ansi(struct textses *s, int activo);
int textses_vio_ansi(const struct textses *s);

/* --- Drawing ------------------------------------------------------------------ */

/* Receives the bytes of the drawing, one call per byte run. */
typedef void (*textses_emisor)(void *arg, const uint8_t *p, uint32_t n);

/* In screen mode, the pending redraw (prefix and every cell) or the changed
 * regions, and the cursor, as sequences of the closed list; then nothing is
 * pending. In stream mode it only forgets the changes (the bytes went to COM1
 * unchanged). */
void textses_dibujar(struct textses *s, textses_emisor emitir, void *arg);

/* Bytes reached COM1 without the buffer (console.write, decision C of the IDL
 * of R5): in screen mode the terminal no longer matches the buffer, so the next
 * drawing is a full redraw. In stream mode nothing changes. */
void textses_desalinear(struct textses *s);

/* Fixed prefix of the full redraw (decision 3). */
extern const uint8_t textses_prefijo[];
extern const uint32_t textses_prefijo_largo;

/* --- Keyboard ------------------------------------------------------------------ */

/* Bytes received from the terminal at time ms. */
void textses_entrada(struct textses *s, const uint8_t *p, uint32_t n, uint64_t ms);
/* A neutral key event already decoded by its backend (Spec H8, R2; D-309, 4):
 * the same queue and the same enqueuing as textses_entrada, so a full queue
 * drops the key and counts it in teclas_perdidas. It does not touch the state
 * of the terminal translator: a sequence cut in the input of the terminal
 * goes on with its next bytes. */
void textses_tecla_poner(struct textses *s, const struct textses_tecla *t);
/* 1 and the first key (removed with sacar), or 0 if the queue is empty. */
int textses_tecla_ver(const struct textses *s, struct textses_tecla *t);
int textses_tecla_sacar(struct textses *s, struct textses_tecla *t);
void textses_teclado_vaciar(struct textses *s);

/* --- Busy time of a request (text.stats, D-271, 7) -------------------------------- */

/*
 * The longest time a request kept the server busy, in µs. The window opens
 * when the request is received and closes after all its work, the keyboard
 * operations and the answers to the waiting threads included (BUG-012): the
 * server opens it with inicio and closes it once, with fin, after the reply.
 */
struct textses_ocupado {
    uint64_t t0;
    int abierta;
    uint32_t max_us;
};

void textses_ocupado_inicio(struct textses_ocupado *o, uint64_t ns);
/* Closes the window at ns: max_us keeps the longest; a fin without inicio,
 * or a second fin, changes nothing; an ns before t0 counts 0; saturates at
 * 0xFFFFFFFF µs. */
void textses_ocupado_fin(struct textses_ocupado *o, uint64_t ns);

