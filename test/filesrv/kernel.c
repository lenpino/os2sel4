/*
 * The IPC and the callers: in place of lib/transport-sel4 and of the receive of
 * lib/srvloop. The bank of deferred replies is that of production, over the slots that
 * are here. See kernel.h.
 */

#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <sel4/sel4.h>

#include "gen_files_client.h"
#include "gen_io_client.h"
#include "gen_objref_client.h"
#include "gen_objref_const.h"
#include "gen_proclife_client.h"
#include "gen_route.h"
#include "gen_task_client.h"
#include "gen_xfer_client.h"
#include "kal42_boot.h"
#include "kernel.h"
#include "srvloop.h"
#include "transport_sel4.h"

struct message {
    struct gen_msg m;
    uint8_t seg[GEN_MSG_SEGS][GEN_MAX_BYTES];
};

static const struct gen_caller callers[WHO] = {
    [P1A] = { GEN_KIND_OS2, 1, 1 }, [P1B] = { GEN_KIND_OS2, 1, 2 }, [P2A] = { GEN_KIND_OS2, 2, 1 },
    [N3A] = { GEN_KIND_NATIVE, 3, 1 }, [OBJECTS] = { GEN_KIND_SERVER, GEN_SERVER_OBJECTS, 0 },
    [PROC] = { GEN_KIND_SERVER, GEN_SERVER_PROC, 0 }, [OS2] = { GEN_KIND_SERVER, GEN_SERVER_OS2, 0 },
};

static struct {
    int busy, queued;
    struct op op;
    struct message m;
} threads[WHO];
static enum who endpoint[WHO];
static unsigned waiting;
static uint64_t notification;
/* The caller of the last message received. If it was stopped before the answer, the kernel took its
 * reply cap away: the answer and SaveCaller do nothing and do not fail. */
enum { NOBODY = -1, STOPPED = -2 };
static int reply_to = NOBODY;
static int saved[4096];                      /* the caller in each slot, plus 1 */
/* The segment buffers are of each thread: the server, and the client that runs. */
static uint8_t server_seg[GEN_MSG_SEGS][GEN_MAX_BYTES], client_seg[GEN_MSG_SEGS][GEN_MAX_BYTES];
static int in_client;

struct answer answers[WHO];
int kernel_slept;
uint64_t kernel_told;
unsigned kernel_received, kernel_serial[WHO];
unsigned char *test_windows, *test_stacks;

static void die(const char *what)
{
    printf("kernel: %s\n", what);
    abort();
}

uint32_t gen_max_bytes(void)
{
    return GEN_MAX_BYTES;
}

uint8_t *gen_seg_buf(unsigned i)
{
    return in_client ? client_seg[i] : server_seg[i];
}

/* What goes in the registers. */
static void pack(struct message *to, const struct gen_msg *m)
{
    uint32_t i;

    to->m = *m;
    for (i = 0; i < GEN_MSG_SEGS; i++) {
        to->m.seg_len[i] = i < m->nsegs ? m->seg_len[i] : 0;
        if (to->m.seg_len[i] > GEN_MAX_BYTES)
            die("a segment too long");
        if (to->m.seg_len[i] != 0)
            memcpy(to->seg[i], m->seg[i], to->m.seg_len[i]);
    }
}

/* And out of them, to the segment buffers of the thread that runs. */
static void unpack(struct gen_msg *m, const struct message *from)
{
    uint32_t i;

    *m = from->m;
    for (i = 0; i < GEN_MSG_SEGS; i++) {
        m->seg[i] = gen_seg_buf(i);
        memcpy(m->seg[i], from->seg[i], m->seg_len[i]);
    }
}

/* ---- the clients: a request is encoded, and its generated client left; to decode the
 * answer it is called again, with the same arguments, and finds the answer there. */

static jmp_buf encoded;
static int decoding;
static struct message *wire;
static const struct op *calling;

void gen_call(enum gen_server server, const struct gen_msg *req, struct gen_msg *rep)
{
    (void)server;
    if (decoding) {
        unpack(rep, wire);
        return;
    }
    pack(wire, req);
    longjmp(encoded, 1);
}

uint8_t *gen_client_window(void)
{
    const struct gen_caller *c = &callers[calling->who];

    return c->kind == GEN_KIND_SERVER ? 0 : test_windows + (c->pid * GEN_MAX_THREADS + c->tid) * GEN_WINDOW_BYTES;
}

enum os_status objclient_route(uint32_t index, uint32_t *server, os_handle_t *h)
{
    (void)index;
    *server = GEN_SERVER_FILES;
    *h = calling->h;
    return OS_OK;
}

void objclient_forget(uint32_t index)
{
    (void)index;
}

static void say(struct answer *a, const char *f, ...)
{
    size_t n = strlen(a->text);
    va_list v;

    va_start(v, f);
    vsnprintf(a->text + n, sizeof a->text - n, f, v);
    va_end(v);
}

static uint32_t hash(const uint8_t *p, uint64_t n)
{
    uint32_t h = 2166136261u;

    while (n--)
        h = (h ^ *p++) * 16777619u;
    return h;
}

static uint32_t len(const char *s)
{
    return s == 0 ? 0 : (uint32_t)strlen(s);
}

#define F GEN_SERVER_FILES

static void client(const struct op *o, struct answer *a)
{
    static uint8_t data[GEN_WINDOW_BYTES];
    uint32_t i, u[6] = { 0 };
    uint64_t v[6] = { 0 };
    os_size_t n = os_size(0);
    os_offset_t pos = os_offset(0);
    os_objid_t obj = os_objid(0);

    memset(a, 0, sizeof *a);
    switch (o->kind) {
    case OP_OPEN:
        a->st = gen_objref_open(F, o->proc, o->h, o->disp, o->mode, os_size(o->size), 0, o->path, len(o->path), &obj,
                                &u[0], &u[1]);
        a->obj = os_objid_v(obj);
        say(a, "rights=%x action=%u", u[0], u[1]);
        break;
    case OP_ADD:
        a->st = gen_objref_add(F, o->proc, o->h, os_objid(o->obj), o->mode);
        break;
    case OP_DROP:
        a->st = gen_objref_drop(F, o->proc, o->h);
        break;
    case OP_DROP_ALL:
        a->st = gen_objref_drop_all(F, o->proc);
        break;
    case OP_EXIT:
        a->st = gen_proclife_exit(F, o->proc);
        break;
    case OP_DRAIN:
        a->st = gen_xfer_drain(F, o->proc, o->hold);
        break;
    case OP_WRITE:
        for (i = 0; i < o->size && i < sizeof data; i++)
            data[i] = (uint8_t)(o->seed + i * 7u + i / 251u);
        a->st = gen_io_write(0, data, o->size, &n);
        say(a, "n=%llu", (unsigned long long)os_size_v(n));
        break;
    case OP_READ:
        a->st = gen_io_read(0, data, o->size, &n);
        say(a, "n=%llu data=%08x", (unsigned long long)os_size_v(n), hash(data, os_size_v(n)));
        break;
    case OP_SEEK:
        a->st = gen_io_seek(0, os_offset(o->off), o->mode, &pos);
        say(a, "pos=%lld", (long long)os_offset_v(pos));
        break;
    case OP_FLUSH:
        a->st = gen_io_flush(0);
        break;
    case OP_QUERY:
        a->st = gen_io_query(0, &u[0], &u[1]);
        say(a, "class=%u flags=%x", u[0], u[1]);
        break;
    case OP_IO_STAT:
        a->st = gen_io_stat(0, &u[0], &u[1], &v[0], &v[1], &v[2], &v[3], &v[4]);
        break;
    case OP_IO_SET:
        a->st = gen_io_set_stat(0, o->mode, o->disp, o->size, o->size, o->size);
        break;
    case OP_HOLD:
        a->st = gen_files_hold(F, o->proc, o->mode, o->path, len(o->path), &a->hold, &v[4], &v[0]);
        break;
    case OP_RELEASE:
        a->st = gen_files_release(F, o->proc, o->hold);
        break;
    case OP_READ_HOLD:
        a->st = gen_files_read(F, o->proc, o->hold, (uint64_t)o->off, data, 400, &n);
        say(a, "n=%llu data=%08x", (unsigned long long)os_size_v(n), hash(data, os_size_v(n)));
        break;
    case OP_LIST_HOLD:
    case OP_LIST:
        a->st = gen_files_list(F, o->proc, o->hold, o->size, o->path, len(o->path), &u[2], &u[3], &u[0], &v[0], &v[1],
                               &u[1], &v[4], data, 255, &u[4]);
        say(a, "next=%u end=%u name=%.*s", u[2], u[3], (int)u[4], (const char *)data);
        break;
    case OP_EXISTS:
        a->st = gen_files_exists(F, o->path, len(o->path), &u[0]);
        break;
    case OP_REMOVE:
        a->st = gen_files_remove(F, o->path, len(o->path));
        break;
    case OP_RENAME:
        a->st = gen_files_rename(F, o->path, len(o->path), o->to, len(o->to));
        break;
    case OP_MKDIR:
        a->st = gen_files_make_dir(F, o->path, len(o->path));
        break;
    case OP_RMDIR:
        a->st = gen_files_remove_dir(F, o->path, len(o->path));
        break;
    case OP_STAT:
        a->st = gen_files_stat(F, o->path, len(o->path), &u[0], &u[1], &v[0], &v[1], &v[2], &v[3], &v[4]);
        break;
    case OP_SET:
        a->st = gen_files_set_stat(F, GEN_OBJREF_MODE_WRITE, o->mode, o->disp, o->size, o->size, o->size, o->path, len(o->path));
        break;
    default:
        die("request unknown");
    }
    if (o->kind == OP_IO_STAT || o->kind == OP_STAT || o->kind == OP_LIST || o->kind == OP_LIST_HOLD ||
        o->kind == OP_EXISTS || o->kind == OP_HOLD)
        say(a, " attr=%x valid=%x size=%llu alloc=%llu %llu %llu %llu", u[0], u[1], (unsigned long long)v[0],
            (unsigned long long)v[1], (unsigned long long)v[2], (unsigned long long)v[3],
            o->kind == OP_HOLD ? 0 : (unsigned long long)v[4]);
    say(a, " status=%u", (unsigned)a->st);
}

static void as_client(const struct op *o, struct message *m, struct answer *a)
{
    static struct answer none;

    calling = o;
    wire = m;
    decoding = a != 0;
    in_client = 1;
    if (decoding) {
        client(o, a);
    } else if (setjmp(encoded) == 0) {
        client(o, &none);
        die("a client did not call");
    }
    in_client = 0;
}

void kernel_call(const struct op *o)
{
    enum who w = o->who;

    if (threads[w].busy)
        die("a thread calls twice");
    threads[w].op = *o;
    threads[w].busy = threads[w].queued = 1;
    answers[w].done = 0;
    kernel_serial[w]++;
    as_client(&threads[w].op, &threads[w].m, 0);
    endpoint[waiting++] = w;
}

int kernel_busy(enum who w)
{
    return threads[w].busy;
}

void kernel_stop(enum who w)
{
    unsigned i, k;

    for (i = k = 0; i < waiting; i++) {
        if (endpoint[i] != w)
            endpoint[k++] = endpoint[i];
    }
    waiting = k;
    for (i = 0; i < sizeof saved / sizeof saved[0]; i++) {
        if (saved[i] == (int)w + 1)
            saved[i] = -1;       /* the kernel deletes the reply cap */
    }
    if (reply_to == (int)w)
        reply_to = STOPPED;
    threads[w].busy = threads[w].queued = 0;
}

void kernel_signal(uint64_t bits)
{
    notification |= bits;
}

int kernel_waiting(void)
{
    return waiting != 0 || notification != 0;
}

/* ---- the calls of the server */

static void deliver(int to, const struct gen_msg *rep)
{
    static struct message m;

    pack(&m, rep);
    threads[to].busy = 0;
    as_client(&threads[to].op, &m, &answers[to]);
    answers[to].done = 1;
}

void srv_answer(const struct gen_msg *rep)
{
    if (reply_to == NOBODY)
        die("an answer without a caller");
    if (reply_to != STOPPED)
        deliver(reply_to, rep);
    reply_to = NOBODY;
}

enum srv_received srv_receive(int wait, const struct gen_msg *answer, struct gen_caller *caller, struct gen_msg *req,
                              uint64_t *bits)
{
    enum who w;

    if (answer != 0)
        srv_answer(answer);
    memset(server_seg, 0xA5, sizeof server_seg);   /* the next message writes there */
    reply_to = NOBODY;
    if (notification != 0) {
        *bits = notification;
        notification = 0;
        return SRV_NOTICE;
    }
    if (waiting == 0) {
        kernel_slept = wait;
        return SRV_NOTHING;
    }
    w = endpoint[0];
    memmove(endpoint, endpoint + 1, --waiting * sizeof endpoint[0]);
    threads[w].queued = 0;
    kernel_received++;
    reply_to = (int)w;
    *caller = callers[w];
    unpack(req, &threads[w].m);
    return SRV_MESSAGE;
}

void transport_reply_saved(seL4_CPtr cap, const struct gen_msg *rep)
{
    if (saved[cap] == 0)
        die("a send to an empty slot");
    if (saved[cap] > 0)
        deliver(saved[cap] - 1, rep);
    saved[cap] = 0;
}

int srv_dispatch(const struct srv_service *services, unsigned n, const struct gen_caller *caller,
                 const struct gen_msg *req, struct gen_msg *rep)
{
    unsigned i;

    for (i = 0; i < n; i++) {
        if (services[i].id == req->label >> 8)
            return services[i].demux(caller, req, rep);
    }
    die("a service that files does not serve");
    return 0;
}

void srv_deliver_notice(uint64_t bits)
{
    kernel_told |= bits;
}

seL4_Error seL4_CNode_SaveCaller(seL4_CPtr root, seL4_Word index, uint8_t depth)
{
    (void)root;
    (void)depth;
    if (saved[index] != 0 || reply_to == NOBODY)
        die("SaveCaller with a full slot or without a caller");
    saved[index] = reply_to == STOPPED ? -1 : reply_to + 1;
    reply_to = NOBODY;
    return seL4_NoError;
}

seL4_Error seL4_CNode_Delete(seL4_CPtr root, seL4_Word index, uint8_t depth)
{
    (void)root;
    (void)depth;
    if (saved[index] > 0)
        die("a caller was dropped, and its thread waits for ever");
    saved[index] = 0;
    return seL4_NoError;
}

void seL4_DebugPutChar(char c)
{
    putchar(c);
}

void kal42_puts(const char *s)
{
    printf("%s", s);
}

void kal42_put_dec(uint64_t n)
{
    printf("%llu", (unsigned long long)n);
}

void kal42_put_hex(uint64_t n)
{
    printf("0x%llx", (unsigned long long)n);
}

void kal42_halt(void)
{
    fflush(stdout);
    _Exit(42);
}

enum os_status gen_task_ready(void)
{
    return OS_OK;
}

void kernel_init(void)
{
    test_windows = calloc(GEN_MAX_TASKS * GEN_MAX_THREADS, GEN_WINDOW_BYTES);
    if (test_windows == 0)
        die("no memory");
}

const char *op_text(const struct op *o)
{
    static const char *const names[OP_KINDS] = {
        "none", "open", "add", "drop", "drop_all", "exit", "drain", "write", "read", "seek", "flush", "query", "io.stat",
        "io.set", "hold", "release", "read_hold", "list_hold", "exists", "list", "remove", "rename", "mkdir", "rmdir",
        "stat", "set",
    };
    static char t[4][200];
    static int k;

    k = (k + 1) % 4;
    snprintf(t[k], sizeof t[k], "%d:%s(p%u h%llx %s%s%s m%x d%x n%u @%lld r%x)", (int)o->who, names[o->kind],
             os_procid_index(o->proc), (unsigned long long)os_handle_v(o->h), o->path ? o->path : "",
             o->to ? " -> " : "", o->to ? o->to : "", o->mode, o->disp, o->size, (long long)o->off, o->hold);
    return t[k];
}
