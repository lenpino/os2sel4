/*
 * Neutral line-editing engine of the console (Spec H10, H10c; D-347, 1 and
 * 2; provisional rules of H10c). The rules are in line.h.
 */

#include "line.h"

#define BACKSPACE 0x08u
#define TAB 0x09u
#define ENTER 0x0Du
#define ESC 0x1Bu

void line_start(struct line *l, uint32_t limit)
{
    l->n = 0;
    l->limit = limit < LINE_CAP ? limit : LINE_CAP;
}

static void echo(const struct line_fn *fn, const uint8_t *b, uint32_t n)
{
    if (n > 0)
        fn->echo(fn->ctx, b, n);
}

/* Puts byte c in the line, shown as the n bytes of shown (one cell each). */
static void put(struct line *l, const struct line_fn *fn, uint8_t c, const uint8_t *shown, uint32_t n)
{
    l->b[l->n] = c;
    l->cells[l->n] = (uint8_t)n;
    l->n++;
    echo(fn, shown, n);
}

/* Backspace: the last byte leaves the line and every cell of it is erased.
 * The «\b» of the output goes back over a row break (lib/textses). */
static void erase(struct line *l, const struct line_fn *fn)
{
    static const uint8_t bs[3] = { '\b', ' ', '\b' };
    uint32_t k;

    if (l->n == 0)
        return;
    l->n--;
    for (k = 0; k < l->cells[l->n]; k++)
        echo(fn, bs, sizeof bs);
}

enum line_result line_key(struct line *l, const struct line_fn *fn, uint8_t ch, int no_char)
{
    uint8_t shown[LINE_MAX_CELLS];
    uint32_t k, w;

    if (no_char)
        return LINE_GOES_ON;   /* [PROV] arrows and function keys: ignored */
    switch (ch) {
    case ENTER:
        echo(fn, (const uint8_t *)"\r\n", 2);
        return LINE_FINISHED;
    case BACKSPACE:
        erase(l, fn);
        return LINE_GOES_ON;
    case ESC:
        l->n = 0;
        echo(fn, (const uint8_t *)"\\\r\n", 3);
        return LINE_GOES_ON;
    default:
        break;
    }
    if (l->n >= l->limit)
        return LINE_GOES_ON;   /* the limit: ignored without sound */
    if (ch == TAB) {
        w = LINE_MAX_CELLS - fn->column(fn->ctx) % LINE_MAX_CELLS;
        for (k = 0; k < w; k++)
            shown[k] = ' ';
        put(l, fn, ch, shown, w);
    } else if (ch < 0x20u) {
        shown[0] = '^';          /* Ctrl+Z (d4) and [PROV] every other control byte */
        shown[1] = (uint8_t)(ch + 0x40u);
        put(l, fn, ch, shown, 2);
    } else {
        put(l, fn, ch, &ch, 1);
    }
    return LINE_GOES_ON;
}
