/*
 * Host tests of the line engine and of the reads of the console (Spec H10,
 * H10c; D-347, 1, 2, 6 and 7; provisional rules of H10c): lib/consola/line.c
 * and lib/consola/reads.c with a fake key queue, a fake bank of deferred
 * replies and a fake output that records the echo. Spec H10, H10d (D-348, 4
 * and 6): the interruption of the reads with the marks of lib/marks/.
 */

#include <string.h>

#include "line.h"
#include "reads.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

#define LIMIT 437u   /* the provisional limit of DosRead (Spec H10, provisional rules of H10c) */

/* --- Fakes ------------------------------------------------------------------------------- */

static uint8_t echoed[8192];
static uint32_t echoed_n;
static uint32_t column;           /* the column that the fake session reports */
static struct reads *reenter;     /* the echo calls reads_advance on it, as console does */

static void fake_echo(void *ctx, const uint8_t *b, uint32_t n)
{
    (void)ctx;
    CHECK(echoed_n + n <= sizeof echoed);
    if (echoed_n + n <= sizeof echoed) {
        memcpy(echoed + echoed_n, b, n);
        echoed_n += n;
    }
    if (reenter != NULL)
        reads_advance(reenter);
}

static uint32_t fake_column(void *ctx)
{
    (void)ctx;
    return column;
}

static const struct line_fn lfn = { NULL, fake_echo, fake_column };

/* Key queue of the fake session. */
static struct textses_tecla keys[1024];
static uint32_t keys_first, keys_n;

static void put_key(uint8_t ch, int no_char)
{
    struct textses_tecla t = { ch, 0, (uint8_t)no_char, 0, 0 };

    keys[(keys_first + keys_n++) % 1024] = t;
}

static void type(const char *s)
{
    while (*s != 0)
        put_key((uint8_t)*s++, 0);
}

static int fake_key(void *ctx, struct textses_tecla *t)
{
    (void)ctx;
    if (keys_n == 0)
        return 0;
    *t = keys[keys_first];
    keys_first = (keys_first + 1) % 1024;
    keys_n--;
    return 1;
}

/* Bank of deferred replies: tokens 1, 2, 3, ... (0: full when bank_full). */
static uint64_t next_token;
static int bank_full;

static uint64_t fake_defer(void *ctx)
{
    (void)ctx;
    return bank_full ? 0 : ++next_token;
}

#define MAX_ANSWERS 64
static struct answer {
    uint64_t token;
    int kind;              /* 1 line, 2 key, 3 dropped, 4 interrupted (Spec H10, H10d) */
    int by_window;
    uint8_t data[READS_REST_CAP];
    uint32_t n;
    uint8_t ch;
} answers[MAX_ANSWERS];
static int n_answers;

static struct answer *new_answer(uint64_t token, int kind)
{
    struct answer *a = &answers[n_answers < MAX_ANSWERS ? n_answers : MAX_ANSWERS - 1];

    CHECK(n_answers < MAX_ANSWERS);
    n_answers++;
    memset(a, 0, sizeof *a);
    a->token = token;
    a->kind = kind;
    return a;
}

static void fake_answer_line(void *ctx, uint64_t token, const uint8_t *data, uint32_t n)
{
    struct answer *a = new_answer(token, 1);

    (void)ctx;
    a->n = n;
    a->by_window = data == NULL;
    if (data != NULL)
        memcpy(a->data, data, n);
}

static void fake_answer_key(void *ctx, uint64_t token, const struct textses_tecla *t)
{
    (void)ctx;
    new_answer(token, 2)->ch = t->caracter;
}

static void fake_drop(void *ctx, uint64_t token)
{
    (void)ctx;
    new_answer(token, 3);
}

static void fake_answer_interrupted(void *ctx, uint64_t token, uint32_t kind)
{
    (void)ctx;
    new_answer(token, 4)->ch = (uint8_t)kind;
}

static struct reads_op ops[16];
static struct reads rd;
static uint8_t marks_mem[8 * 16];
static struct marks marks;

static void reset(void)
{
    static const struct reads_fn fn = { NULL, fake_key, fake_defer, fake_answer_line, fake_answer_key, fake_drop,
                                        fake_answer_interrupted, { NULL, fake_echo, fake_column } };

    echoed_n = 0;
    column = 0;
    reenter = NULL;
    keys_first = keys_n = 0;
    next_token = 0;
    bank_full = 0;
    n_answers = 0;
    marks_init(&marks, marks_mem, 8, 16);
    reads_init(&rd, ops, 16, &fn, &marks);
}

static int echo_is(const char *s)
{
    return echoed_n == strlen(s) && memcmp(echoed, s, echoed_n) == 0;
}

/* --- Engine ------------------------------------------------------------------------------ */

/* Feeds s to a line with the limit and returns the result of the last key. */
static enum line_result edit(struct line *l, const char *s, uint32_t limit)
{
    enum line_result r = LINE_GOES_ON;

    line_start(l, limit);
    while (*s != 0)
        r = line_key(l, &lfn, (uint8_t)*s++, 0);
    return r;
}

static int line_is(const struct line *l, const char *s)
{
    return l->n == strlen(s) && memcmp(l->b, s, l->n) == 0;
}

static void engine_rules_of_arcaos(void)
{
    struct line l;

    reset();   /* d1 */
    CHECK_EQ(edit(&l, "abc\r", LIMIT), LINE_FINISHED);
    CHECK(line_is(&l, "abc"));
    CHECK(echo_is("abc\r\n"));
    reset();   /* d2: Backspace removes one byte from the line and from the screen */
    CHECK_EQ(edit(&l, "abcX\bd\r", LIMIT), LINE_FINISHED);
    CHECK(line_is(&l, "abcd"));
    CHECK(echo_is("abcX\b \bd\r\n"));
    reset();   /* d3: Esc drops the line, shows «\» and starts a new one */
    CHECK_EQ(edit(&l, "abc\x1bxy\r", LIMIT), LINE_FINISHED);
    CHECK(line_is(&l, "xy"));
    CHECK(echo_is("abc\\\r\nxy\r\n"));
    reset();   /* d4: Ctrl+Z enters the line and shows ^Z */
    CHECK_EQ(edit(&l, "\x1a\r", LIMIT), LINE_FINISHED);
    CHECK(line_is(&l, "\x1a"));
    CHECK(echo_is("^Z\r\n"));
    reset();   /* d5 */
    CHECK_EQ(edit(&l, "\r", LIMIT), LINE_FINISHED);
    CHECK_EQ(l.n, 0);
    CHECK(echo_is("\r\n"));
    reset();   /* d6: Tab as 0x09, shown as spaces (the fake column stays 0: 8 spaces) */
    CHECK_EQ(edit(&l, "a\tb\r", LIMIT), LINE_FINISHED);
    CHECK(line_is(&l, "a\tb"));
    CHECK(echo_is("a        b\r\n"));
    reset();   /* Backspace on an empty line: nothing */
    CHECK_EQ(edit(&l, "\b\b", LIMIT), LINE_GOES_ON);
    CHECK_EQ(l.n, 0);
    CHECK_EQ(echoed_n, 0);
}

static void engine_tab_width(void)
{
    static const struct { uint32_t col, w; } cases[] = { { 0, 8 }, { 5, 3 }, { 7, 1 }, { 8, 8 }, { 79, 1 } };
    struct line l;
    unsigned i;

    for (i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        reset();
        column = cases[i].col;
        line_start(&l, LIMIT);
        CHECK_EQ(line_key(&l, &lfn, '\t', 0), LINE_GOES_ON);
        CHECK_EQ(l.n, 1);
        CHECK_EQ(l.b[0], '\t');
        CHECK_EQ(echoed_n, cases[i].w);
        CHECK_EQ(l.cells[0], cases[i].w);
        /* Backspace over the Tab removes one byte and erases all its cells,
         * also when they cross a row break (column 79 then column 0). */
        echoed_n = 0;
        CHECK_EQ(line_key(&l, &lfn, '\b', 0), LINE_GOES_ON);
        CHECK_EQ(l.n, 0);
        CHECK_EQ(echoed_n, 3 * cases[i].w);
    }
}

static void engine_control_bytes(void)
{
    struct line l;

    /* [PROV] table of the spec: A, Ctrl+A, Ctrl+C, arrows and function keys. */
    reset();
    line_start(&l, LIMIT);
    line_key(&l, &lfn, 'A', 0);
    line_key(&l, &lfn, 0x01, 0);
    line_key(&l, &lfn, 0x03, 0);
    line_key(&l, &lfn, 0xE0, 1);    /* an arrow: 0xE0 with the flag (H8) */
    line_key(&l, &lfn, 0x00, 1);    /* F1 */
    line_key(&l, &lfn, 0x00, 1);    /* F3 */
    line_key(&l, &lfn, 'a', 1);     /* a key without a character, whatever its byte */
    CHECK_EQ(line_key(&l, &lfn, '\r', 0), LINE_FINISHED);
    CHECK(line_is(&l, "A\x01\x03"));
    CHECK(echo_is("A^A^C\r\n"));
    /* 0xE0 without the flag is a valid character of a code page. */
    reset();
    line_start(&l, LIMIT);
    line_key(&l, &lfn, 0xE0, 0);
    CHECK(line_is(&l, "\xe0"));
    /* NUL and the last control bytes. */
    reset();
    CHECK_EQ(edit(&l, "", LIMIT), LINE_GOES_ON);
    line_key(&l, &lfn, 0x00, 0);
    line_key(&l, &lfn, 0x1F, 0);
    CHECK_EQ(l.n, 2);
    CHECK(echo_is("^@^_"));
    /* Codes with a rule keep it, whatever key produced them (Ctrl+H, Ctrl+M). */
    reset();
    CHECK_EQ(edit(&l, "ab\x08", LIMIT), LINE_GOES_ON);
    CHECK(line_is(&l, "a"));
    /* Backspace over ^A erases its two cells. */
    reset();
    CHECK_EQ(edit(&l, "x\x01\b", LIMIT), LINE_GOES_ON);
    CHECK(line_is(&l, "x"));
    CHECK(echo_is("x^A\b \b\b \b"));
}

/* Types n bytes of c into a line with the limit; returns its length. */
static uint32_t fill(struct line *l, uint32_t n, uint8_t c)
{
    uint32_t i;

    for (i = 0; i < n; i++)
        line_key(l, &lfn, c, 0);
    return l->n;
}

static void engine_limit(void)
{
    struct line l;
    uint32_t i;

    /* 436, 437 and 438 characters: the 438th is ignored, without echo. */
    reset();
    line_start(&l, LIMIT);
    CHECK_EQ(fill(&l, 436, 'a'), 436);
    CHECK_EQ(echoed_n, 436);
    CHECK_EQ(fill(&l, 1, 'b'), 437);
    CHECK_EQ(echoed_n, 437);
    CHECK_EQ(fill(&l, 1, 'c'), 437);
    CHECK_EQ(echoed_n, 437);
    CHECK_EQ(l.b[436], 'b');
    /* At the limit a Tab and a control byte are ignored too; Backspace works,
     * and then a character enters again. */
    line_key(&l, &lfn, '\t', 0);
    line_key(&l, &lfn, 0x01, 0);
    CHECK_EQ(l.n, 437);
    CHECK_EQ(echoed_n, 437);
    line_key(&l, &lfn, '\b', 0);
    CHECK_EQ(l.n, 436);
    line_key(&l, &lfn, 'x', 0);
    CHECK_EQ(l.n, 437);
    CHECK_EQ(l.b[436], 'x');
    /* Enter is always accepted. */
    CHECK_EQ(line_key(&l, &lfn, '\r', 0), LINE_FINISHED);
    CHECK_EQ(l.n, 437);
    /* Esc at the limit drops the line. */
    line_start(&l, LIMIT);
    fill(&l, 438, 'a');
    line_key(&l, &lfn, 0x1B, 0);
    CHECK_EQ(l.n, 0);
    /* The limit counts data, not cells: 437 bytes with control bytes. */
    reset();
    line_start(&l, LIMIT);
    for (i = 0; i < 200; i++)
        line_key(&l, &lfn, 0x01, 0);
    fill(&l, 300, 'a');
    CHECK_EQ(l.n, 437);
    CHECK_EQ(echoed_n, 200 * 2 + 237);
    /* A limit above the storage is clipped to it. */
    line_start(&l, LINE_CAP + 100);
    CHECK_EQ(l.limit, LINE_CAP);
}

/* --- Delivery of io.read ----------------------------------------------------------------- */

static void delivery_io_read(void)
{
    static const struct { const char *in; uint32_t n; const char *out; uint32_t m; } cases[] = {
        { "abc", 3, "abc\r\n", 5 },          /* abc, Enter */
        { "", 0, "\r\n", 2 },                /* Enter */
        { "\x1a", 1, "", 0 },                /* Ctrl+Z, Enter (d4) */
        { "abc\x1a", 4, "abc", 3 },          /* [PROV] abc, Ctrl+Z, Enter */
        { "abc\x1a" "def", 7, "abc", 3 },    /* [PROV] abc, Ctrl+Z, def, Enter */
        { "a\x01\t", 3, "a\x01\t\r\n", 5 },  /* control bytes are data */
    };
    uint8_t rest[READS_REST_CAP];
    uint8_t big[LINE_CAP];
    unsigned i;

    for (i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        uint32_t m = reads_deliver_io_read((const uint8_t *)cases[i].in, cases[i].n, rest);

        CHECK_EQ(m, cases[i].m);
        CHECK(memcmp(rest, cases[i].out, cases[i].m) == 0);
    }
    /* A line of the limit and its CR LF stay below GEN_MAX_BYTES (440). */
    memset(big, 'a', sizeof big);
    CHECK_EQ(reads_deliver_io_read(big, LIMIT, rest), 439);
    CHECK_EQ(reads_deliver_io_read(big, LINE_CAP, rest), READS_REST_CAP);
}

/* --- Reads: one reader ------------------------------------------------------------------- */

#define P1 3u
#define P2 4u

static uint8_t buf[READS_REST_CAP];
static uint8_t window[16384];

/* A line read of len bytes by (pid, tid) into the message buffer. */
static enum os_status read_line(uint32_t pid, uint32_t tid, uint32_t len, uint32_t *n, int *deferred)
{
    memset(buf, 0xEE, sizeof buf);
    return reads_line(&rd, pid, tid, buf, len, 0, 0, LIMIT, n, deferred);
}

static int answer_is(int i, uint64_t token, const char *s)
{
    return i < n_answers && answers[i].kind == 1 && answers[i].token == token && answers[i].n == strlen(s) &&
           memcmp(answers[i].data, s, answers[i].n) == 0;
}

static void reads_wait_for_a_line(void)
{
    uint32_t n;
    int deferred;

    reset();
    CHECK_EQ(read_line(P1, 1, 128, &n, &deferred), OS_OK);
    CHECK_EQ(deferred, 1);
    CHECK_EQ(n_answers, 0);
    type("ab");
    reads_advance(&rd);
    CHECK_EQ(n_answers, 0);
    CHECK(echo_is("ab"));
    type("c\r");
    reads_advance(&rd);
    CHECK(answer_is(0, 1, "abc\r\n"));
    CHECK(echo_is("abc\r\n"));
}

static void reads_type_ahead(void)
{
    uint32_t n;
    int deferred;

    reset();
    type("hola\rresto");
    CHECK_EQ(read_line(P1, 1, 128, &n, &deferred), OS_OK);
    CHECK_EQ(deferred, 0);
    CHECK_EQ(n, 6);
    CHECK(memcmp(buf, "hola\r\n", 6) == 0);
    CHECK_EQ(keys_n, 5);   /* the next keys stay in the queue of the session */
    CHECK(echo_is("hola\r\n"));
}

static void reads_by_window(void)
{
    uint32_t n;
    int deferred;

    reset();
    memset(window, 0xEE, sizeof window);
    CHECK_EQ(reads_line(&rd, P1, 1, window, sizeof window, 1, 0, LIMIT, &n, &deferred), OS_OK);
    CHECK_EQ(deferred, 1);
    type("xy\r");
    reads_advance(&rd);
    CHECK_EQ(n_answers, 1);
    CHECK_EQ(answers[0].by_window, 1);
    CHECK_EQ(answers[0].n, 4);
    CHECK(memcmp(window, "xy\r\n", 4) == 0);
    CHECK_EQ(window[4], 0xEE);   /* a chunk shorter than asked for ends the call */
}

static void reads_short_buffer(void)
{
    uint32_t n;
    int deferred;

    reset();   /* d7 and d7b */
    read_line(P1, 1, 4, &n, &deferred);
    type("abcdefgh\r");
    reads_advance(&rd);
    CHECK(answer_is(0, 1, "abcd"));
    CHECK_EQ(read_line(P1, 1, 128, &n, &deferred), OS_OK);
    CHECK_EQ(deferred, 0);
    CHECK_EQ(n, 6);
    CHECK(memcmp(buf, "efgh\r\n", 6) == 0);
    reset();   /* d9: exactly the buffer, CR LF included; the next read waits */
    read_line(P1, 1, 6, &n, &deferred);
    type("abcd\r");
    reads_advance(&rd);
    CHECK(answer_is(0, 1, "abcd\r\n"));
    CHECK_EQ(read_line(P1, 1, 128, &n, &deferred), OS_OK);
    CHECK_EQ(deferred, 1);
    reset();   /* a partial read that splits CR from LF */
    read_line(P1, 1, 3, &n, &deferred);
    type("ab\r");
    reads_advance(&rd);
    CHECK(answer_is(0, 1, "ab\r"));
    CHECK_EQ(read_line(P1, 1, 128, &n, &deferred), OS_OK);
    CHECK_EQ(deferred, 0);
    CHECK_EQ(n, 1);
    CHECK_EQ(buf[0], '\n');
    CHECK_EQ(read_line(P1, 1, 128, &n, &deferred), OS_OK);
    CHECK_EQ(deferred, 1);
}

static void reads_zero_bytes(void)
{
    uint32_t waiting, n;
    int editing, deferred;
    int32_t rest;

    reset();   /* d8: waits for a line and leaves it; d8b returns it at once */
    CHECK_EQ(read_line(P1, 1, 0, &n, &deferred), OS_OK);
    CHECK_EQ(deferred, 1);
    type("z\r");
    reads_advance(&rd);
    CHECK_EQ(n_answers, 1);
    CHECK_EQ(answers[0].n, 0);
    reads_counts(&rd, &waiting, &editing, &rest);
    CHECK_EQ(rest, 3);
    CHECK_EQ(read_line(P1, 1, 0, &n, &deferred), OS_OK);   /* a rest already there: at once */
    CHECK_EQ(deferred, 0);
    CHECK_EQ(n, 0);
    CHECK_EQ(read_line(P1, 1, 128, &n, &deferred), OS_OK);
    CHECK_EQ(deferred, 0);
    CHECK_EQ(n, 3);
    CHECK(memcmp(buf, "z\r\n", 3) == 0);
    /* 0 bytes with type-ahead of a whole line: at once, the line stays. */
    reset();
    type("q\r");
    CHECK_EQ(read_line(P1, 1, 0, &n, &deferred), OS_OK);
    CHECK_EQ(deferred, 0);
    CHECK_EQ(n, 0);
    reads_counts(&rd, &waiting, &editing, &rest);
    CHECK_EQ(rest, 3);
}

static void reads_ctrl_z(void)
{
    uint32_t n;
    int deferred;

    /* Provisional rules of H10c, table of Ctrl+Z. */
    reset();   /* Ctrl+Z, Enter: 0 bytes; a read after it works normally */
    read_line(P1, 1, 128, &n, &deferred);
    type("\x1a\r");
    reads_advance(&rd);
    CHECK(answer_is(0, 1, ""));
    CHECK_EQ(read_line(P1, 1, 128, &n, &deferred), OS_OK);
    CHECK_EQ(deferred, 1);
    type("abc\r");
    reads_advance(&rd);
    CHECK(answer_is(1, 2, "abc\r\n"));
    reset();   /* abc, Ctrl+Z, Enter: 3 bytes */
    read_line(P1, 1, 128, &n, &deferred);
    type("abc\x1a\r");
    reads_advance(&rd);
    CHECK(answer_is(0, 1, "abc"));
    CHECK(echo_is("abc^Z\r\n"));
    reset();   /* abc, Ctrl+Z, def, Enter: 3 bytes */
    read_line(P1, 1, 128, &n, &deferred);
    type("abc\x1a" "def\r");
    reads_advance(&rd);
    CHECK(answer_is(0, 1, "abc"));
    CHECK_EQ(read_line(P1, 1, 128, &n, &deferred), OS_OK);
    CHECK_EQ(deferred, 1);
    reset();   /* abc, Ctrl+Z, Enter, buffer of 2 bytes: ab, then c; no CR LF added */
    read_line(P1, 1, 2, &n, &deferred);
    type("abc\x1a\r");
    reads_advance(&rd);
    CHECK(answer_is(0, 1, "ab"));
    CHECK_EQ(read_line(P1, 1, 2, &n, &deferred), OS_OK);
    CHECK_EQ(deferred, 0);
    CHECK_EQ(n, 1);
    CHECK_EQ(buf[0], 'c');
    CHECK_EQ(read_line(P1, 1, 2, &n, &deferred), OS_OK);
    CHECK_EQ(deferred, 1);
}

static void reads_limit(void)
{
    uint32_t n, i;
    int deferred;

    reset();
    read_line(P1, 1, 440, &n, &deferred);
    for (i = 0; i < 438; i++)
        put_key('a', 0);
    put_key('\r', 0);
    reads_advance(&rd);
    CHECK_EQ(n_answers, 1);
    CHECK_EQ(answers[0].n, 439);
    CHECK_EQ(answers[0].data[436], 'a');
    CHECK_EQ(answers[0].data[437], '\r');
    CHECK_EQ(answers[0].data[438], '\n');
}

static void reads_continuation(void)
{
    uint32_t n;
    int deferred;

    reset();
    CHECK_EQ(reads_line(&rd, P1, 1, buf, 16, 0, 1, LIMIT, &n, &deferred), OS_OK);   /* never waits */
    CHECK_EQ(deferred, 0);
    CHECK_EQ(n, 0);
    read_line(P1, 1, 2, &n, &deferred);
    type("abc\r");
    reads_advance(&rd);
    CHECK_EQ(reads_line(&rd, P1, 1, buf, 16, 0, 1, LIMIT, &n, &deferred), OS_OK);
    CHECK_EQ(n, 3);
    CHECK(memcmp(buf, "c\r\n", 3) == 0);
}

static void reads_bank_full(void)
{
    uint32_t waiting, n;
    int editing, deferred;
    int32_t rest;

    reset();
    bank_full = 1;
    type("ab");
    CHECK_EQ(read_line(P1, 1, 128, &n, &deferred), OS_IO_ERROR);
    CHECK_EQ(deferred, 0);
    reads_counts(&rd, &waiting, &editing, &rest);
    CHECK_EQ(waiting, 0);
    CHECK_EQ(editing, 0);
    CHECK_EQ(rest, -1);
}

/* The echo of console may answer waiting threads (despertar): a reentrant
 * reads_advance must return at once and the running one go on. */
static void reads_reentrant_echo(void)
{
    uint32_t n;
    int deferred;

    reset();
    reenter = &rd;
    read_line(P1, 1, 128, &n, &deferred);
    read_line(P2, 1, 128, &n, &deferred);
    type("uno\rdos\r");
    reads_advance(&rd);
    CHECK_EQ(n_answers, 2);
    CHECK(answer_is(0, 1, "uno\r\n"));
    CHECK(answer_is(1, 2, "dos\r\n"));
}

/* --- Reads: arbitration and ownership ---------------------------------------------------- */

static void reads_two_threads(void)
{
    uint32_t n;
    int deferred;

    reset();
    read_line(P1, 1, 128, &n, &deferred);
    read_line(P1, 2, 128, &n, &deferred);
    CHECK_EQ(deferred, 1);
    type("uno\r");
    reads_advance(&rd);
    CHECK_EQ(n_answers, 1);
    CHECK(answer_is(0, 1, "uno\r\n"));
    type("dos\r");
    reads_advance(&rd);
    CHECK(answer_is(1, 2, "dos\r\n"));
    /* The rest of a short read goes to the next read in the queue at once. */
    reset();
    read_line(P1, 1, 2, &n, &deferred);
    read_line(P1, 2, 128, &n, &deferred);
    type("abcd\r");
    reads_advance(&rd);
    CHECK(answer_is(0, 1, "ab"));
    CHECK(answer_is(1, 2, "cd\r\n"));
}

static void reads_line_and_key(void)
{
    struct textses_tecla t;
    uint32_t n;
    int got, deferred;

    /* A line read first: the key read waits until the line is delivered. */
    reset();
    read_line(P1, 1, 128, &n, &deferred);
    CHECK_EQ(reads_key(&rd, P1, 2, 1, &t, &got, &deferred), OS_OK);
    CHECK_EQ(got, 0);
    CHECK_EQ(deferred, 1);
    type("ab\rk");
    reads_advance(&rd);
    CHECK_EQ(n_answers, 2);
    CHECK(answer_is(0, 1, "ab\r\n"));
    CHECK_EQ(answers[1].kind, 2);
    CHECK_EQ(answers[1].token, 2);
    CHECK_EQ(answers[1].ch, 'k');
    /* A key read first: it gets the first key, the line read the rest. */
    reset();
    reads_key(&rd, P1, 2, 1, &t, &got, &deferred);
    read_line(P1, 1, 128, &n, &deferred);
    type("qxy\r");
    reads_advance(&rd);
    CHECK_EQ(answers[0].kind, 2);
    CHECK_EQ(answers[0].ch, 'q');
    CHECK(answer_is(1, 2, "xy\r\n"));
    CHECK(echo_is("xy\r\n"));
    /* A key read without a wait while a line read owns the input: nothing. */
    reset();
    read_line(P1, 1, 128, &n, &deferred);
    put_key('z', 0);
    CHECK_EQ(reads_key(&rd, P1, 2, 0, &t, &got, &deferred), OS_OK);
    CHECK_EQ(got, 0);
    CHECK_EQ(deferred, 0);
    CHECK_EQ(keys_n, 1);
    /* With the queue empty it takes the key at once. */
    reset();
    put_key('z', 0);
    CHECK_EQ(reads_key(&rd, P1, 2, 0, &t, &got, &deferred), OS_OK);
    CHECK_EQ(got, 1);
    CHECK_EQ(t.caracter, 'z');
}

static void reads_end_of_thread_while_editing(void)
{
    uint32_t waiting, n;
    int editing, deferred;
    int32_t rest;

    reset();
    read_line(P1, 1, 128, &n, &deferred);
    read_line(P2, 1, 128, &n, &deferred);
    type("xyz");
    reads_advance(&rd);
    reads_drain(&rd, P1, 1);   /* the line being edited is dropped */
    CHECK_EQ(n_answers, 1);
    CHECK_EQ(answers[0].kind, 3);
    CHECK_EQ(answers[0].token, 1);
    reads_counts(&rd, &waiting, &editing, &rest);
    CHECK_EQ(waiting, 1);
    CHECK_EQ(editing, 1);      /* the next read owns a new, empty line */
    CHECK_EQ(rest, -1);
    type("ok\r");
    reads_advance(&rd);
    CHECK(answer_is(1, 2, "ok\r\n"));
    /* A drain of another thread changes nothing. */
    reset();
    read_line(P1, 1, 128, &n, &deferred);
    type("ab");
    reads_advance(&rd);
    reads_drain(&rd, P1, 2);
    reads_drain(&rd, P2, 1);
    CHECK_EQ(n_answers, 0);
    type("\r");
    reads_advance(&rd);
    CHECK(answer_is(0, 1, "ab\r\n"));
}

static void reads_end_of_process(void)
{
    struct textses_tecla t;
    uint32_t waiting, n;
    int editing, deferred, got;
    int32_t rest;

    /* A process with a pending read and a waiting key read: both dropped, in
     * order; the read of the other process keeps its place. */
    reset();
    read_line(P1, 1, 128, &n, &deferred);
    reads_key(&rd, P1, 2, 1, &t, &got, &deferred);
    read_line(P2, 3, 128, &n, &deferred);
    type("x");
    reads_advance(&rd);
    reads_exit(&rd, P1);
    CHECK_EQ(n_answers, 2);
    CHECK_EQ(answers[0].kind, 3);
    CHECK_EQ(answers[0].token, 1);
    CHECK_EQ(answers[1].kind, 3);
    CHECK_EQ(answers[1].token, 2);
    reads_counts(&rd, &waiting, &editing, &rest);
    CHECK_EQ(waiting, 1);
    type("y\r");
    reads_advance(&rd);
    CHECK(answer_is(2, 3, "y\r\n"));
    /* A finished line partly consumed stays in the session after the end of
     * the process that read it. */
    reset();
    read_line(P1, 1, 2, &n, &deferred);
    type("abcdef\r");
    reads_advance(&rd);
    CHECK(answer_is(0, 1, "ab"));
    reads_exit(&rd, P1);
    CHECK_EQ(read_line(P2, 1, 128, &n, &deferred), OS_OK);
    CHECK_EQ(deferred, 0);
    CHECK_EQ(n, 6);
    CHECK(memcmp(buf, "cdef\r\n", 6) == 0);
}

/* --- Interruption (Spec H10, H10d, section 3; D-348, 4 and 6) ---------------------------- */

static void reads_raise_pending(void)
{
    struct textses_tecla t;
    uint32_t waiting, n;
    int editing, deferred, got;
    int32_t rest;

    /* A pending line read that is editing: INTERRUPTED once, its line is
     * dropped, the keys still in the queue stay, in order. */
    reset();
    read_line(P1, 1, 128, &n, &deferred);
    type("ab");
    reads_advance(&rd);
    reads_raise(&rd, P1, 1);
    CHECK_EQ(n_answers, 1);
    CHECK_EQ(answers[0].kind, 4);
    CHECK_EQ(answers[0].token, 1);
    CHECK_EQ(answers[0].ch, READS_LINE);
    reads_counts(&rd, &waiting, &editing, &rest);
    CHECK_EQ(waiting, 0);
    CHECK_EQ(editing, 0);
    CHECK_EQ(rest, -1);
    reads_raise(&rd, P1, 1);   /* a second raise answers nothing */
    CHECK_EQ(n_answers, 1);
    /* A pending key read: INTERRUPTED with its kind. */
    reset();
    reads_key(&rd, P1, 1, 1, &t, &got, &deferred);
    CHECK_EQ(deferred, 1);
    reads_raise(&rd, P1, 1);
    CHECK_EQ(n_answers, 1);
    CHECK_EQ(answers[0].kind, 4);
    CHECK_EQ(answers[0].ch, READS_KEY);
    /* The read of another thread, first in the queue and editing, goes on
     * with its line; only the read of the marked thread leaves. */
    reset();
    read_line(P2, 1, 128, &n, &deferred);
    read_line(P1, 1, 128, &n, &deferred);
    type("xy");
    reads_advance(&rd);
    reads_raise(&rd, P1, 1);
    CHECK_EQ(n_answers, 1);
    CHECK_EQ(answers[0].token, 2);
    CHECK_EQ(answers[0].kind, 4);
    type("z\r");
    reads_advance(&rd);
    CHECK(answer_is(1, 1, "xyz\r\n"));
}

static void reads_mark_on_arrival(void)
{
    struct textses_tecla t;
    uint32_t waiting, n;
    int editing, deferred, got;
    int32_t rest;

    /* With the mark, a read that would wait answers INTERRUPTED at once and
     * takes no key from the queue of the session. */
    reset();
    reads_raise(&rd, P1, 1);
    type("ab");
    CHECK_EQ(read_line(P1, 1, 128, &n, &deferred), OS_INTERRUPTED);
    CHECK_EQ(deferred, 0);
    CHECK_EQ(reads_key(&rd, P1, 1, 1, &t, &got, &deferred), OS_OK);   /* a key there: it finishes */
    CHECK_EQ(got, 1);
    CHECK_EQ(t.caracter, 'a');
    reads_counts(&rd, &waiting, &editing, &rest);
    CHECK_EQ(editing, 0);
    /* A key read that would wait answers INTERRUPTED; one without a wait
     * answers OK with nothing. */
    reset();
    reads_raise(&rd, P1, 1);
    CHECK_EQ(reads_key(&rd, P1, 1, 1, &t, &got, &deferred), OS_INTERRUPTED);
    CHECK_EQ(reads_key(&rd, P1, 1, 0, &t, &got, &deferred), OS_OK);
    CHECK_EQ(got, 0);
    /* A line read with a rest finishes, mark or not (guarantee 4). */
    reset();
    read_line(P2, 1, 2, &n, &deferred);
    type("abcd\r");
    reads_advance(&rd);
    reads_raise(&rd, P1, 1);
    CHECK_EQ(read_line(P1, 1, 128, &n, &deferred), OS_OK);
    CHECK_EQ(n, 4);
    CHECK(memcmp(buf, "cd\r\n", 4) == 0);
    /* Another thread of the same process is not marked. */
    reset();
    reads_raise(&rd, P1, 1);
    CHECK_EQ(read_line(P1, 2, 128, &n, &deferred), OS_OK);
    CHECK_EQ(deferred, 1);
    /* A continuation never waits, so the mark does not change it. */
    reset();
    reads_raise(&rd, P1, 1);
    CHECK_EQ(reads_line(&rd, P1, 1, buf, 8, 0, 1, LIMIT, &n, &deferred), OS_OK);
    CHECK_EQ(n, 0);
    /* D-128, precision of 24 December 2026 (pcbActual = 0 with 95): a
     * continuation chunk with the mark set and a rest gives the rest, never
     * INTERRUPTED, and leaves the mark for the next request. */
    reset();
    read_line(P1, 1, 2, &n, &deferred);
    type("abcd\r");
    reads_advance(&rd);
    reads_raise(&rd, P1, 1);
    CHECK_EQ(marks_test(&marks, P1, 1), 1);
    CHECK_EQ(reads_line(&rd, P1, 1, buf, 8, 0, 1, LIMIT, &n, &deferred), OS_OK);
    CHECK_EQ(n, 4);
    CHECK(memcmp(buf, "cd\r\n", 4) == 0);
    CHECK_EQ(deferred, 0);
    CHECK_EQ(marks_test(&marks, P1, 1), 1);
}

static void reads_life_of_the_mark(void)
{
    uint32_t n;
    int deferred;

    /* clear, xfer.drain and proclife.exit end the mark. */
    reset();
    reads_raise(&rd, P1, 1);
    CHECK_EQ(marks_count(&marks), 1);
    reads_clear(&rd, P1, 1);
    CHECK_EQ(marks_count(&marks), 0);
    CHECK_EQ(read_line(P1, 1, 128, &n, &deferred), OS_OK);
    CHECK_EQ(deferred, 1);
    reset();
    reads_raise(&rd, P1, 1);
    reads_raise(&rd, P1, 2);
    reads_drain(&rd, P1, 1);
    CHECK_EQ(marks_count(&marks), 1);
    reads_exit(&rd, P1);
    CHECK_EQ(marks_count(&marks), 0);
    /* raise against xfer.drain, in both orders: the read ends exactly once. */
    reset();
    read_line(P1, 1, 128, &n, &deferred);
    reads_raise(&rd, P1, 1);
    reads_drain(&rd, P1, 1);
    CHECK_EQ(n_answers, 1);
    CHECK_EQ(answers[0].kind, 4);
    CHECK_EQ(marks_count(&marks), 0);
    reset();
    read_line(P1, 1, 128, &n, &deferred);
    reads_drain(&rd, P1, 1);
    reads_raise(&rd, P1, 1);
    CHECK_EQ(n_answers, 1);
    CHECK_EQ(answers[0].kind, 3);
    CHECK_EQ(marks_count(&marks), 1);   /* the personality clears it before the reuse */
}

int main(void)
{
    PRUEBA(engine_rules_of_arcaos);
    PRUEBA(engine_tab_width);
    PRUEBA(engine_control_bytes);
    PRUEBA(engine_limit);
    PRUEBA(delivery_io_read);
    PRUEBA(reads_wait_for_a_line);
    PRUEBA(reads_type_ahead);
    PRUEBA(reads_by_window);
    PRUEBA(reads_short_buffer);
    PRUEBA(reads_zero_bytes);
    PRUEBA(reads_ctrl_z);
    PRUEBA(reads_limit);
    PRUEBA(reads_continuation);
    PRUEBA(reads_bank_full);
    PRUEBA(reads_reentrant_echo);
    PRUEBA(reads_two_threads);
    PRUEBA(reads_line_and_key);
    PRUEBA(reads_end_of_thread_while_editing);
    PRUEBA(reads_end_of_process);
    PRUEBA(reads_raise_pending);
    PRUEBA(reads_mark_on_arrival);
    PRUEBA(reads_life_of_the_mark);
    return PRUEBA_FIN();
}
