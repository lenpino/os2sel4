/*
 * Reads of the console input (Spec H10, H10c; D-347): arbitration, ownership
 * of the line and delivery of io.read. The rules are in reads.h.
 */

#include "reads.h"

#define CTRL_Z 0x1Au

void reads_init(struct reads *r, struct reads_op *ops, uint32_t max_ops, const struct reads_fn *fn,
                struct marks *marks)
{
    r->ops = ops;
    r->max_ops = max_ops;
    r->first = r->n = 0;
    r->editing = 0;
    r->rest_first = r->rest_n = 0;
    r->has_rest = 0;
    r->busy = 0;
    r->fn = *fn;
    r->marks = marks;
    line_start(&r->line, 0);
}

uint32_t reads_deliver_io_read(const uint8_t *b, uint32_t n, uint8_t *rest)
{
    uint32_t i;

    for (i = 0; i < n && i < LINE_CAP; i++) {
        if (b[i] == CTRL_Z)
            return i;    /* [PROV] the bytes before Ctrl+Z, without CR LF */
        rest[i] = b[i];
    }
    rest[i] = '\r';
    rest[i + 1] = '\n';
    return i + 2;
}

/* --- The rest ---------------------------------------------------------------------------- */

/* Takes at most len bytes of the rest into dst. A read of 0 bytes leaves the
 * rest; any other read that empties it ends it, a rest of 0 bytes included. */
static uint32_t take(struct reads *r, uint8_t *dst, uint32_t len)
{
    uint32_t m = r->rest_n < len ? r->rest_n : len, i;

    if (len == 0)
        return 0;
    for (i = 0; i < m; i++)
        dst[i] = r->rest[r->rest_first + i];
    r->rest_first += m;
    r->rest_n -= m;
    if (r->rest_n == 0)
        r->has_rest = 0;
    return m;
}

/* The finished line of the engine becomes the rest of the session. */
static void finish(struct reads *r)
{
    r->rest_n = reads_deliver_io_read(r->line.b, r->line.n, r->rest);
    r->rest_first = 0;
    r->has_rest = 1;
    r->editing = 0;
    line_start(&r->line, 0);
}

/* Feeds the line being edited with the keys of the session; 1 if it finished. */
static int feed(struct reads *r)
{
    struct textses_tecla t;

    while (r->fn.key(r->fn.ctx, &t)) {
        if (line_key(&r->line, &r->fn.line, t.caracter, t.no_caracter) == LINE_FINISHED) {
            finish(r);
            return 1;
        }
    }
    return 0;
}

/* --- The queue --------------------------------------------------------------------------- */

static struct reads_op *op_at(struct reads *r, uint32_t i)
{
    return &r->ops[(r->first + i) % r->max_ops];
}

static void pop(struct reads *r)
{
    r->first = (r->first + 1) % r->max_ops;
    r->n--;
}

/* Answers the line read op from the rest. */
static void answer_line(struct reads *r, const struct reads_op *op)
{
    uint8_t tmp[READS_REST_CAP];
    uint32_t m;

    if (op->window != 0) {
        m = take(r, op->window, op->len);
        r->fn.answer_line(r->fn.ctx, op->token, 0, m);
    } else {
        m = take(r, tmp, op->len < READS_REST_CAP ? op->len : READS_REST_CAP);
        r->fn.answer_line(r->fn.ctx, op->token, tmp, m);
    }
}

void reads_advance(struct reads *r)
{
    struct textses_tecla t;

    if (r->busy)
        return;
    r->busy = 1;
    while (r->n > 0) {
        struct reads_op *op = op_at(r, 0);

        if (op->kind == READS_KEY) {
            if (!r->fn.key(r->fn.ctx, &t))
                break;
            pop(r);
            r->fn.answer_key(r->fn.ctx, op->token, &t);
            continue;
        }
        if (!r->editing) {
            if (r->has_rest) {
                pop(r);
                answer_line(r, op);
                continue;
            }
            line_start(&r->line, op->limit);
            r->editing = 1;
        }
        if (!feed(r))
            break;
        pop(r);
        answer_line(r, op);
    }
    r->busy = 0;
}

/* A new record at the end of the queue, with the token of the request in progress. */
static enum os_status queue(struct reads *r, const struct reads_op *op)
{
    struct reads_op *q;
    uint64_t token;

    if (r->n >= r->max_ops || (token = r->fn.defer(r->fn.ctx)) == 0)
        return OS_IO_ERROR;
    q = op_at(r, r->n);
    *q = *op;
    q->token = token;
    r->n++;
    return OS_OK;
}

enum os_status reads_line(struct reads *r, uint32_t pid, uint32_t tid, uint8_t *buf, uint32_t len, int window,
                          int continuation, uint32_t limit, uint32_t *n, int *deferred)
{
    struct reads_op op;
    enum os_status st;

    *n = 0;
    *deferred = 0;
    if (continuation) {
        if (r->n == 0 && r->has_rest)
            *n = take(r, buf, len);
        return OS_OK;
    }
    if (marks_decide(r->marks, pid, tid, r->n == 0 && r->has_rest) == MARKS_INTERRUPTED)
        return OS_INTERRUPTED;
    if (r->n == 0) {
        if (!r->has_rest) {
            /* It owns the input now: the type-ahead may finish its line. */
            line_start(&r->line, limit);
            r->editing = 1;
            r->busy = 1;
            feed(r);
            r->busy = 0;
        }
        if (r->has_rest) {
            *n = take(r, buf, len);
            return OS_OK;
        }
    }
    op.kind = READS_LINE;
    op.pid = pid;
    op.tid = tid;
    op.token = 0;
    op.len = len;
    op.limit = limit;
    op.window = window ? buf : 0;
    if ((st = queue(r, &op)) != OS_OK) {
        if (r->n == 0) {
            r->editing = 0;   /* nobody owns the line: drop it */
            line_start(&r->line, 0);
        }
        return st;
    }
    *deferred = 1;
    return OS_OK;
}

enum os_status reads_key(struct reads *r, uint32_t pid, uint32_t tid, int wait, struct textses_tecla *t, int *got,
                         int *deferred)
{
    struct reads_op op;
    enum os_status st;

    *got = 0;
    *deferred = 0;
    if (r->n == 0 && r->fn.key(r->fn.ctx, t)) {
        *got = 1;
        return OS_OK;
    }
    if (!wait)
        return OS_OK;
    if (marks_decide(r->marks, pid, tid, 0) == MARKS_INTERRUPTED)
        return OS_INTERRUPTED;
    op.kind = READS_KEY;
    op.pid = pid;
    op.tid = tid;
    op.token = 0;
    op.len = op.limit = 0;
    op.window = 0;
    if ((st = queue(r, &op)) != OS_OK)
        return st;
    *deferred = 1;
    return OS_OK;
}

/* --- Cancellation ------------------------------------------------------------------------ */

/* Takes the reads of pid, of thread tid or of any thread with all, out of
 * the queue, keeping the order of the others: dropped without a reply, or
 * answered INTERRUPTED with interrupted. The line of a first read taken out
 * is dropped too; the rest stays. */
static void cancel(struct reads *r, uint32_t pid, uint32_t tid, int all, int interrupted)
{
    uint32_t i, n = r->n, kept = 0;

    for (i = 0; i < n; i++) {
        struct reads_op op = *op_at(r, i);
        int out = op.pid == pid && (all || op.tid == tid);

        if (out && i == 0 && r->editing) {
            r->editing = 0;
            line_start(&r->line, 0);
        }
        if (out && interrupted)
            r->fn.answer_interrupted(r->fn.ctx, op.token, op.kind);
        else if (out)
            r->fn.drop(r->fn.ctx, op.token);
        if (!out)
            *op_at(r, kept++) = op;
    }
    r->n = kept;
    reads_advance(r);
}

void reads_drain(struct reads *r, uint32_t pid, uint32_t tid)
{
    marks_clear(r->marks, pid, tid);
    cancel(r, pid, tid, 0, 0);
}

void reads_exit(struct reads *r, uint32_t pid)
{
    marks_clear_process(r->marks, pid);
    cancel(r, pid, 0, 1, 0);
}

void reads_raise(struct reads *r, uint32_t pid, uint32_t tid)
{
    marks_set(r->marks, pid, tid);
    cancel(r, pid, tid, 0, 1);
}

void reads_clear(struct reads *r, uint32_t pid, uint32_t tid)
{
    marks_clear(r->marks, pid, tid);
}

void reads_counts(const struct reads *r, uint32_t *waiting, int *editing, int32_t *rest)
{
    *waiting = r->n;
    *editing = r->editing;
    *rest = r->has_rest ? (int32_t)r->rest_n : -1;
}
