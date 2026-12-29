/*
 * A console read through the generated stubs (Spec H10, H10c, criterion 3;
 * D-347, 5; D-224, 2): DosRead of the real DOSCALLS map and io.read of the
 * real native client, each chained to the real demultiplexer of io in the
 * console server, which calls a fake kal42_ipc_io_read. It checks that a
 * read of 0 bytes reaches the console, and that a chunk shorter than asked
 * for ends the read after one message, in the message and by the window.
 * The windows of the task and of the server are real memory at their fixed
 * addresses; the fake transport copies the window of the server into the one
 * of the task, as the shared frames do. UBSan only, like test_execpgm.
 */

#define _GNU_SOURCE
#include <string.h>
#include <sys/mman.h>

#include "falso_guest.h"
#include "falso_objclient.h"
#include "falso_transporte.h"
#include "gen_cspace.h"
#include "gen_dispatch.h"
#include "gen_errors.h"
#include "gen_guest.h"
#include "gen_io_client.h"
#include "gen_io_demux.h"
#include "os2name.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

#define ARGS 0x00100000u
#define DATA 0x00200000u
#define DATA_SIZE 0x10000u
#define OUT 0x00290000u
#define DOSCALLS 1u
#define FILLED 0xEEu
#define PID 7u
#define K 1u

static const struct gen_caller os2_caller = { GEN_KIND_OS2, PID, K };
static const struct gen_caller native_caller = { GEN_KIND_NATIVE, PID, K };
static const struct gen_caller *current_caller;
static int n_internal;

/* --- Hooks of the monitor that the dispatch links ------------------------------------------ */

void gen_log_unknown(uint32_t a, uint32_t b) { (void)a; (void)b; }
void gen_log_late_fault(uint32_t a, uint32_t b) { (void)a; (void)b; }
void gen_monitor_yield(void) {}
void gen_monitor_ldt_alloc(uint32_t a, uint32_t s, uint32_t f) { (void)a; (void)s; (void)f; }
void gen_monitor_ldt_free(uint32_t a, uint32_t s) { (void)a; (void)s; }
void gen_monitor_ldt_exit(uint32_t a) { (void)a; }
uint32_t gen_monitor_context(uint32_t p) { (void)p; return 0; }
/* Spec H10, H10d, d2, part 2 c: the return of a signal handler, not used here. */
uint32_t gen_monitor_signal_return(uint32_t pctx, uint32_t signal)
{
    (void)pctx;
    (void)signal;
    return 0;
}
uint32_t gen_monitor_ptr16(uint32_t s, int e, uint32_t *l) { (void)s; (void)e; (void)l; return 0; }
bool gen_monitor_tick_deadline(uint32_t m, gen_word_t *o) { (void)m; (void)o; return true; }
bool gen_monitor_sem_deadline(uint32_t m, gen_word_t *o) { (void)m; (void)o; return true; }
bool gen_monitor_open_mode(uint32_t m, gen_word_t *o) { *o = os2name_modo(m); return true; }
bool gen_monitor_replace_refusal(uint32_t a, gen_word_t *out) { *out = os2name_replace_refusal(a); return true; }
bool gen_monitor_dup_target(uint32_t d, gen_word_t *o) { *o = os2name_destino_dup(d); return true; }
bool gen_monitor_pipe_size(uint32_t c, gen_word_t *o) { *o = os2name_tam_pipe(c); return true; }
uint32_t gen_monitor_file_name(uint32_t a, uint8_t *b, uint32_t c, uint32_t *l) { (void)a; (void)b; (void)c; (void)l; return 0; }
uint32_t gen_monitor_exec_block(uint32_t a, uint32_t b, uint32_t c, uint8_t *d, uint32_t e, uint32_t *f)
{
    (void)a; (void)b; (void)c; (void)d; (void)e; (void)f;
    return 0;
}
uint32_t gen_raise_exception(uint32_t a, uint32_t b, uint32_t c, uint32_t e, uint32_t f)
{
    (void)a; (void)b; (void)c; (void)e; (void)f;
    return 0x4000;
}

uint32_t gen_internal_error(uint32_t a, uint32_t b, uint32_t st)
{
    (void)a;
    (void)b;
    (void)st;
    n_internal++;
    return 0x5000;
}

/* The window of the native thread (lib/transport-sel4/ventana_nativa.c). */
uint8_t *gen_client_window(void)
{
    return GEN_WINDOW_TASK_PTR(K);
}

/* --- The fake console: io of the server ----------------------------------------------------- */

/* What io.read received, and what it answers. */
static struct {
    int calls;
    uint64_t total, offset;
    uint32_t cap;
    int by_window;
} seen[8];
static int n_seen;
static const char *reply_line;   /* the line the console delivers in each chunk */
/* Deferred mode, as the console since H10c (D-347, 4): io.read keeps the
 * read with gen_io_read_defer and answers it later with gen_io_read_reply,
 * by the window (data already in it) or with the bytes in the reply. */
static int deferring;
static gen_token_t token;
static uint32_t pending_cap;
static int pending_window;

enum os_status kal42_ipc_io_read(const struct gen_caller *caller, os_handle_t h, os_size_t total, os_size_t chunk_off,
                                 uint8_t *buf, uint32_t buf_cap, os_size_t *n)
{
    uint32_t m = (uint32_t)strlen(reply_line);

    (void)h;
    if (n_seen < 8) {
        seen[n_seen].total = os_size_v(total);
        seen[n_seen].offset = os_size_v(chunk_off);
        seen[n_seen].cap = buf_cap;
        seen[n_seen].by_window = buf == (uint8_t *)GEN_WINDOW_SERVER(caller->pid, caller->tid);
    }
    n_seen++;
    if (m > buf_cap)
        m = buf_cap;
    if (deferring) {
        token = gen_io_read_defer(caller);
        CHECK(token != 0);
        pending_cap = buf_cap;
        pending_window = buf == (uint8_t *)GEN_WINDOW_SERVER(caller->pid, caller->tid);
        return OS_OK;
    }
    memcpy(buf, reply_line, m);
    *n = os_size(m);
    return OS_OK;
}

/* The line is finished: the console answers the read it kept. */
static void answer_kept(void)
{
    uint32_t m = (uint32_t)strlen(reply_line);

    if (m > pending_cap)
        m = pending_cap;
    if (pending_window) {
        memcpy((void *)GEN_WINDOW_SERVER(PID, K), reply_line, m);
        gen_io_read_reply(token, OS_OK, NULL, 0, os_size(m));
    } else {
        gen_io_read_reply(token, OS_OK, (const uint8_t *)reply_line, m, os_size(m));
    }
}

enum os_status kal42_ipc_io_write(const struct gen_caller *c, os_handle_t h, const uint8_t *b, uint32_t l, os_size_t t,
                                  os_size_t o, os_size_t *w)
{
    (void)c; (void)h; (void)b; (void)l; (void)t; (void)o; (void)w;
    return OS_NOT_SUPPORTED;
}

enum os_status kal42_ipc_io_flush(const struct gen_caller *c, os_handle_t h)
{
    (void)c; (void)h;
    return OS_OK;
}

enum os_status kal42_ipc_io_seek(const struct gen_caller *c, os_handle_t h, os_offset_t o, uint32_t w, os_offset_t *p)
{
    (void)c; (void)h; (void)o; (void)w; (void)p;
    return OS_NOT_SUPPORTED;
}

enum os_status kal42_ipc_io_query(const struct gen_caller *c, os_handle_t h, uint32_t *k, uint32_t *f)
{
    (void)c; (void)h; (void)k; (void)f;
    return OS_OK;
}

enum os_status kal42_ipc_io_stat(const struct gen_caller *caller, os_handle_t h, uint32_t *attr, uint32_t *valid,
                                 uint64_t *size, uint64_t *allocated, uint64_t *created, uint64_t *accessed,
                                 uint64_t *written)
{
    (void)caller; (void)h;
    *attr = *valid = 0;
    *size = *allocated = *created = *accessed = *written = 0;
    return OS_OK;
}

enum os_status kal42_ipc_io_set_stat(const struct gen_caller *caller, os_handle_t h, uint32_t mask, uint32_t attr,
                                     uint64_t created, uint64_t accessed, uint64_t written)
{
    (void)caller; (void)h; (void)mask; (void)attr; (void)created; (void)accessed; (void)written;
    return OS_OK;
}

/* The transport takes the request to the demultiplexer of the console, as
 * the server loop does, and copies the window of the server into the one of
 * the task. */
static void to_console(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    CHECK_EQ(s, GEN_SERVER_CONSOLE);
    if (!deferring) {
        CHECK_EQ(gen_io_demux(current_caller, req, rep), GEN_DEMUX_REPLY);
    } else {
        /* The transport of a deferred reply: the words, and the bytes of the
         * reply copied into the segment the caller receives. */
        CHECK_EQ(gen_io_demux(current_caller, req, rep), GEN_DEMUX_NO_REPLY);
        CHECK_EQ(ft_n_respuestas_diferidas, 0);
        answer_kept();
        CHECK_EQ(ft_n_respuestas_diferidas, 1);
        CHECK_EQ(ft_ficha_respondida, token);
        rep->label = ft_respuesta_diferida.label;
        rep->nwords = ft_respuesta_diferida.nwords;
        memcpy(rep->w, ft_respuesta_diferida.w, sizeof rep->w);
        rep->seg_len[0] = ft_respuesta_diferida.seg_len[0];
        if (rep->seg_len[0] != 0)
            memcpy(rep->seg[0], ft_respuesta_diferida.seg[0], rep->seg_len[0]);
        ft_n_respuestas_diferidas = 0;
    }
    if (rep->nwords > 1 && req->w[1] != 0)
        memcpy(GEN_WINDOW_TASK_PTR(K), (const void *)GEN_WINDOW_SERVER(PID, K), (size_t)rep->w[1]);
}

static void prepare(const struct gen_caller *c, const char *line)
{
    fg_reiniciar();
    ft_reiniciar();
    fo_reiniciar();
    fg_mapear(ARGS, 0x1000, 0);
    fg_mapear(DATA, DATA_SIZE, 1);
    fg_mapear(OUT, 0x1000, 1);
    memset(fg_ptr(DATA), FILLED, DATA_SIZE);
    gen_set_guest_limit(GEN_GUEST_LIMIT_DEFAULT);
    fo_instalar(0, GEN_SERVER_CONSOLE, 1);
    ft_responder = to_console;
    current_caller = c;
    reply_line = line;
    n_seen = 0;
    n_internal = 0;
    deferring = 0;
    ft_ficha_siguiente = 77;
    memset(seen, 0, sizeof seen);
}

/* DosRead(0, DATA, cb, OUT) through the dispatch of the monitor. */
static uint32_t dos_read(uint32_t cb)
{
    const uint32_t a[4] = { 0, DATA, cb, OUT };

    memcpy(fg_ptr(ARGS), a, sizeof a);
    return gen_dispatch(&os2_caller, (DOSCALLS << 16) | 281u, ARGS);
}

/* --- Cases ------------------------------------------------------------------------------------ */

static void zero_bytes_reach_console(void)
{
    prepare(&os2_caller, "z\r\n");
    CHECK_EQ(dos_read(0), 0);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(n_seen, 1);
    CHECK_EQ(seen[0].cap, 0);
    CHECK_EQ(seen[0].total, 0);
    CHECK_EQ(seen[0].offset, 0);
    CHECK_EQ(seen[0].by_window, 0);
    CHECK_EQ(fg_leer32(OUT), 0);
    CHECK_EQ(n_internal, 0);
}

static void short_chunk_in_message(void)
{
    prepare(&os2_caller, "abc\r\n");
    CHECK_EQ(dos_read(128), 0);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(seen[0].cap, 128);
    CHECK_EQ(seen[0].by_window, 0);
    CHECK_EQ(fg_leer32(OUT), 5);
    CHECK(memcmp(fg_ptr(DATA), "abc\r\n", 5) == 0);
    CHECK_EQ(*fg_ptr(DATA + 5), FILLED);
}

/* Three windows asked for: the first chunk comes back short (a line), and the
 * read ends there; the console never sees a second chunk (D-347, 5). */
static void short_chunk_by_window(void)
{
    prepare(&os2_caller, "abcd\r\n");
    CHECK_EQ(dos_read(3 * GEN_WINDOW_BYTES - 7), 0);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(n_seen, 1);
    CHECK_EQ(seen[0].cap, GEN_WINDOW_BYTES);
    CHECK_EQ(seen[0].by_window, 1);
    CHECK_EQ(seen[0].total, 3 * GEN_WINDOW_BYTES - 7);
    CHECK_EQ(fg_leer32(OUT), 6);
    CHECK(memcmp(fg_ptr(DATA), "abcd\r\n", 6) == 0);
    CHECK_EQ(*fg_ptr(DATA + 6), FILLED);
    CHECK_EQ(n_internal, 0);
}

/* A line that fills the only chunk exactly ends the read too (d9). */
static void exact_fill(void)
{
    prepare(&os2_caller, "abcd\r\n");
    CHECK_EQ(dos_read(6), 0);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(fg_leer32(OUT), 6);
}

/* The same through the native client (D-101). */
static void native_client(void)
{
    uint8_t b[3 * GEN_WINDOW_BYTES];
    os_size_t n = os_size(99);

    prepare(&native_caller, "z\r\n");
    CHECK_EQ(gen_io_read(0, b, 0, &n), OS_OK);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(seen[0].cap, 0);
    CHECK_EQ(seen[0].total, 0);
    CHECK_EQ(os_size_v(n), 0);

    prepare(&native_caller, "nativo\r\n");
    memset(b, FILLED, sizeof b);
    CHECK_EQ(gen_io_read(0, b, 128, &n), OS_OK);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(seen[0].by_window, 0);
    CHECK_EQ(os_size_v(n), 8);
    CHECK(memcmp(b, "nativo\r\n", 8) == 0);

    prepare(&native_caller, "ventana\r\n");
    memset(b, FILLED, sizeof b);
    CHECK_EQ(gen_io_read(0, b, sizeof b, &n), OS_OK);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(seen[0].by_window, 1);
    CHECK_EQ(seen[0].cap, GEN_WINDOW_BYTES);
    CHECK_EQ(os_size_v(n), 9);
    CHECK(memcmp(b, "ventana\r\n", 9) == 0);
    CHECK_EQ(b[9], FILLED);
}

/* The same cases with the deferred reply of the console (D-347, 4). */
static void deferred(void)
{
    uint8_t b[3 * GEN_WINDOW_BYTES];
    os_size_t n = os_size(99);

    prepare(&os2_caller, "z\r\n");
    deferring = 1;
    CHECK_EQ(dos_read(0), 0);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(seen[0].cap, 0);
    CHECK_EQ(fg_leer32(OUT), 0);

    prepare(&os2_caller, "abc\r\n");
    deferring = 1;
    CHECK_EQ(dos_read(128), 0);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(fg_leer32(OUT), 5);
    CHECK(memcmp(fg_ptr(DATA), "abc\r\n", 5) == 0);
    CHECK_EQ(*fg_ptr(DATA + 5), FILLED);

    prepare(&os2_caller, "abcd\r\n");
    deferring = 1;
    CHECK_EQ(dos_read(3 * GEN_WINDOW_BYTES - 7), 0);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(seen[0].by_window, 1);
    CHECK_EQ(fg_leer32(OUT), 6);
    CHECK(memcmp(fg_ptr(DATA), "abcd\r\n", 6) == 0);
    CHECK_EQ(*fg_ptr(DATA + 6), FILLED);

    prepare(&native_caller, "ventana\r\n");
    deferring = 1;
    memset(b, FILLED, sizeof b);
    CHECK_EQ(gen_io_read(0, b, sizeof b, &n), OS_OK);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(seen[0].by_window, 1);
    CHECK_EQ(os_size_v(n), 9);
    CHECK(memcmp(b, "ventana\r\n", 9) == 0);
    CHECK_EQ(b[9], FILLED);

    prepare(&native_caller, "nativo\r\n");
    deferring = 1;
    memset(b, FILLED, sizeof b);
    CHECK_EQ(gen_io_read(0, b, 0, &n), OS_OK);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(seen[0].cap, 0);
    CHECK_EQ(os_size_v(n), 0);
    CHECK_EQ(b[0], FILLED);
    CHECK_EQ(n_internal, 0);
}

int main(void)
{
    const void *v = mmap((void *)GEN_WINDOW_TASK_BASE, 0x1000000, PROT_READ | PROT_WRITE,
                         MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    const void *w = mmap((void *)GEN_WINDOW_SERVER_BASE, 0x4000000, PROT_READ | PROT_WRITE,
                         MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);

    if (v != (void *)GEN_WINDOW_TASK_BASE || w != (void *)GEN_WINDOW_SERVER_BASE) {
        perror("mmap de las ventanas");
        return 2;
    }
    PRUEBA(zero_bytes_reach_console);
    PRUEBA(short_chunk_in_message);
    PRUEBA(short_chunk_by_window);
    PRUEBA(exact_fill);
    PRUEBA(native_client);
    PRUEBA(deferred);
    return PRUEBA_FIN();
}
