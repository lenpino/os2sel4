/*
 * Neutral line-editing engine of the console (Spec H10, H10c; D-347, 1 and
 * 2, and the provisional rules of H10c). Standalone C, without seL4, without
 * OS/2 headers and without devices: tested in the host (test/consola/).
 *
 * The engine edits one line from key events and echoes every change through
 * line_fn.echo, which the console sends to the active output (D-311). It
 * knows nothing about who reads the line or how it is delivered: the length
 * limit is a parameter of each read (line_start), and the delivery rules of
 * each API live elsewhere (reads.h).
 *
 * Rules (D-347, 1, observed in ArcaOS; provisional rules of H10c, [PROV]):
 *  - A printable byte (0x20 and above) enters the line and is echoed.
 *  - Backspace (0x08) removes the last byte and erases all the cells it was
 *    shown in, with «\b \b» per cell; on an empty line it does nothing.
 *  - Esc (0x1B) drops the line, shows «\» and starts a new line (CR LF).
 *  - Enter (0x0D) ends the line, echoed as CR LF; the line holds no CR.
 *  - Tab (0x09) enters the line as 0x09 and is shown as spaces up to the next
 *    multiple of 8 of the cursor column (line_fn.column).
 *  - Ctrl+Z (0x1A) enters the line and is shown as «^Z» (d4).
 *  - [PROV] Any other control byte (0x00 to 0x1F) enters the line and is
 *    shown as «^X». That includes Ctrl+C (0x03) when console delivers it as
 *    a key, without a subscriber; with os2 subscribed it is a signal (D-348).
 *  - [PROV] A key without a character (arrows and function keys) is ignored.
 *    It is recognized by the flag of the key event, never by its byte.
 *  - The limit counts data bytes, not cells. At the limit any byte that would
 *    enter the line is ignored without sound; Backspace, Esc and Enter still
 *    work.
 */

#pragma once

#include <stdint.h>

/* Storage of the engine. Each API passes its own limit, at most this. */
#define LINE_CAP 512u

/* The most cells one byte is shown in: a Tab at a column multiple of 8. */
#define LINE_MAX_CELLS 8u

struct line_fn {
    void *ctx;
    /* Sends n bytes of echo to the active output of the console. */
    void (*echo)(void *ctx, const uint8_t *b, uint32_t n);
    /* The cursor column of the active session, for the width of a Tab. */
    uint32_t (*column)(void *ctx);
};

struct line {
    uint8_t b[LINE_CAP];
    uint8_t cells[LINE_CAP];   /* cells each byte was shown in */
    uint32_t n;                /* bytes in the line */
    uint32_t limit;            /* the limit of the read that edits it */
};

enum line_result {
    LINE_GOES_ON,   /* the key was taken (or ignored); the line is not finished */
    LINE_FINISHED,  /* Enter: the line is b[0..n), without CR */
};

/* Starts an empty line with the limit of the API that reads it (clipped to
 * LINE_CAP). Echoes nothing. */
void line_start(struct line *l, uint32_t limit);

/*
 * One key event: ch is its character byte and no_char the flag of a key
 * without a character (the ext of the event). Echoes through fn. After
 * LINE_FINISHED the line keeps its bytes until line_start.
 */
enum line_result line_key(struct line *l, const struct line_fn *fn, uint8_t ch, int no_char);
