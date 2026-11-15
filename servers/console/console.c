/*
 * Console server on COM1 (Spec S7, R4; amendment S8, R5; D-61 to D-65,
 * D-122, D-125). Programs the UART at startup, writes «S7 consola», notifies
 * the root task and serves console (servers and native processes), io (the
 * console object by handle) and objref (objects only). A single thread and
 * one message at a time: every write goes out whole, without interleaving
 * with another (D-63). No byte translation. The references objects registers
 * are kept with lib/objref/ and validate every io operation (D-122).
 *
 * Text session (Spec H6, R5; D-263, D-271): one lib/textses session serves
 * the text service and receives io.write too. In stream mode io.write goes to
 * COM1 unchanged and is applied to the buffer; from the first VIO call that
 * changes the screen or the cursor (decision 3), every request ends with at
 * most one burst drawn from the buffer, only with what changed (D-271, 3).
 * The data stay in the transfer window: no intermediate copy (D-271, 2).
 */

#include <sel4/sel4.h>

#include "gen_console_demux.h"
#include "gen_cspace.h"
#include "gen_io_demux.h"
#include "gen_objref_demux.h"
#include "gen_proclife_demux.h"
#include "gen_text_demux.h"
#include "gen_xfer_demux.h"
#include "gen_task_client.h"
#include "clock.h"
#include "objref.h"
#include "kal42_boot.h"
#include "srvloop.h"
#include "textses.h"
#include "uart.h"

/* Neutral properties of console.query (D-60). */
#define FLAG_CARACTERES 0x1u
#define FLAG_SALIDA 0x2u
#define FLAG_ENTRADA 0x4u  /* no input in the MVP (D-64) */

/* Single object: the console (objid 1), with WRITE and QUERY rights. */
#define OBJ_CONSOLA 1u
#define DERECHOS_ADMITIDOS (OBJREF_WRITE | OBJREF_QUERY)
#define CLASE_DISPOSITIVO 2u   /* io.query: character device */
#define MAX_REFS 256u

/* COM1 with the I/O port cap of servers.toml (D-61). */
static const struct uart_dev uart = { GEN_SLOT_IOPORT, UART_COM1 };

static struct objref_ent refs[MAX_REFS];
static uint32_t vigente[GEN_MAX_TASKS];
static struct objref_tabla tabla;

/* D-271 (1): the whole screen fits in one transfer window. */
_Static_assert(TEXTSES_CELDAS * 2u <= GEN_WINDOW_BYTES, "the screen does not fit in the transfer window");

static struct textses sesion;

/* Counters of text.stats (D-271, 7). */
static struct {
    uint32_t peticiones, com1, rafaga_max, ocupado_max_us, redibujos;
} cont;

/* Writes n bytes to COM1. Returns those written before the first error. */
static uint32_t escribir(const uint8_t *buf, uint32_t n, seL4_Error *err)
{
    uint32_t i;

    *err = seL4_NoError;
    for (i = 0; i < n; i++) {
        *err = uart_putc(&uart, buf[i]);
        if (*err != seL4_NoError)
            break;
    }
    return i;
}

/* The UART error is logged on COM2 (seL4_DebugPutChar). */
static void registrar_error(const char *donde, seL4_Error err)
{
    kal42_puts("consola: error de seL4 ");
    kal42_put_dec(err);
    kal42_puts(" en ");
    kal42_puts(donde);
    kal42_puts("\n");
}

/* --- Bursts of the text session ------------------------------------------------------- */

/* One burst: bytes sent and the first UART error. */
struct rafaga {
    uint32_t n;
    seL4_Error err;
};

static void emitir(void *arg, const uint8_t *p, uint32_t n)
{
    struct rafaga *r = arg;
    uint32_t i;

    for (i = 0; i < n && r->err == seL4_NoError; i++) {
        r->err = uart_putc(&uart, p[i]);
        if (r->err == seL4_NoError)
            r->n++;
    }
}

static uint64_t ahora_ns(void)
{
    os_instant_t t = os_instant(0);

    return clock_now(&t) == OS_OK ? os_instant_v(t) : 0;
}

/* Bytes of one request to COM1, for the counters. */
static void contar_bytes(uint32_t n)
{
    cont.com1 += n;
    if (n > cont.rafaga_max)
        cont.rafaga_max = n;
}

/* Time from t0 to now, for the counters. */
static void contar_ocupado(uint64_t t0)
{
    uint64_t t1 = ahora_ns(), us = t1 > t0 ? (t1 - t0) / 1000u : 0;

    if (us > cont.ocupado_max_us)
        cont.ocupado_max_us = us > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)us;
}

/*
 * Ends a request of the session: draws the pending changes in a single burst
 * (nothing in stream mode) and updates the counters. IO_ERROR if the UART
 * fails; the buffer keeps the change and the next full redraw sends it.
 */
static enum os_status dibujar(uint64_t t0, const char *donde)
{
    struct rafaga r = { 0, seL4_NoError };

    if (sesion.modo == TEXTSES_PANTALLA && sesion.prefijo)
        cont.redibujos++;
    textses_dibujar(&sesion, emitir, &r);
    contar_bytes(r.n);
    contar_ocupado(t0);
    if (r.err != seL4_NoError) {
        registrar_error(donde, r.err);
        textses_desalinear(&sesion);
        return OS_IO_ERROR;
    }
    return OS_OK;
}

/* Writes the whole buf; IO_ERROR if the UART fails (S8 decision 22). */
static enum os_status escribir_todo(const uint8_t *buf, uint32_t n, uint32_t *escritos, const char *donde)
{
    seL4_Error err;

    *escritos = escribir(buf, n, &err);
    if (err != seL4_NoError) {
        registrar_error(donde, err);
        return OS_IO_ERROR;
    }
    return OS_OK;
}

/* --- console: servers and native processes (D-125; S8 decision 42) ------------------- */

static int puede_console(const struct gen_caller *c)
{
    return c->kind == GEN_KIND_NATIVE || c->kind == GEN_KIND_SERVER;
}

enum os_status kal42_ipc_console_write(const struct gen_caller *caller, const uint8_t *buf, uint32_t buf_len,
                                       uint32_t *written)
{
    enum os_status st;

    if (!puede_console(caller))
        return OS_ACCESS_DENIED;
    /* Decision C of the IDL of R5: straight to COM1, a diagnostic path; in
     * screen mode the next drawing is a full redraw. */
    st = escribir_todo(buf, buf_len, written, "console.write");
    contar_bytes(*written);
    textses_desalinear(&sesion);
    return st;
}

enum os_status kal42_ipc_console_query(const struct gen_caller *caller, uint32_t *flags)
{
    if (!puede_console(caller))
        return OS_ACCESS_DENIED;
    *flags = FLAG_CARACTERES | FLAG_SALIDA;
    return OS_OK;
}

enum os_status kal42_ipc_console_stats(const struct gen_caller *caller, uint32_t *n)
{
    if (!puede_console(caller))
        return OS_ACCESS_DENIED;
    *n = tabla.n;
    return OS_OK;
}

/* --- objref: objects only (D-122) ------------------------------------------------------ */

static int es_objects(const struct gen_caller *c)
{
    return c->kind == GEN_KIND_SERVER && c->tid == 0 && c->pid == GEN_SERVER_OBJECTS;
}

enum os_status kal42_ipc_objref_add(const struct gen_caller *caller, os_procid_t proc, os_handle_t h, os_objid_t obj,
                                    uint32_t rights)
{
    enum os_status st;

    if (!es_objects(caller))
        return OS_ACCESS_DENIED;
    if (os_objid_v(obj) != OBJ_CONSOLA)
        return OS_NOT_FOUND;
    if ((rights & ~DERECHOS_ADMITIDOS) != 0)
        return OS_ACCESS_DENIED;
    st = objref_alta(&tabla, proc, h, obj, rights);
    return st == OS_INVALID_ARGUMENT ? OS_ACCESS_DENIED : st;   /* PID out of range: not admitted */
}

enum os_status kal42_ipc_objref_drop(const struct gen_caller *caller, os_procid_t proc, os_handle_t h)
{
    if (es_objects(caller))
        objref_baja(&tabla, proc, h);
    return OS_OK;   /* drop declares no statuses: another caller changes nothing */
}

enum os_status kal42_ipc_objref_drop_all(const struct gen_caller *caller, os_procid_t proc)
{
    if (es_objects(caller))
        objref_baja_total(&tabla, proc);
    return OS_OK;
}

/* Spec S12, R2 (D-256): there is nothing to open here. */
enum os_status kal42_ipc_objref_open(const struct gen_caller *caller, os_procid_t proc, os_handle_t h, uint32_t flags,
                                     uint32_t mode, os_size_t cbfile, const uint8_t *name, uint32_t name_len,
                                     os_objid_t *obj, uint32_t *rights, uint32_t *action)
{
    (void)caller;
    (void)proc;
    (void)h;
    (void)flags;
    (void)mode;
    (void)cbfile;
    (void)name;
    (void)name_len;
    (void)obj;
    (void)rights;
    (void)action;
    return OS_NOT_SUPPORTED;
}

/*
 * --- xfer and proclife (Spec S11, R2; D-223): a single-loop server, with only
 * synchronous operations: receiving the message is the drain (no operation of
 * the caller can still access its window).
 */
enum os_status kal42_ipc_xfer_drain(const struct gen_caller *caller, os_procid_t proc, uint32_t slot)
{
    (void)caller;
    (void)proc;
    (void)slot;
    return OS_OK;
}

enum os_status kal42_ipc_proclife_exit(const struct gen_caller *caller, os_procid_t proc)
{
    (void)caller;
    (void)proc;
    return OS_OK;
}

/* --- io: by handle, validated with the references (D-122) ------------------------------ */

/* The badge gives the PID index; a server has no references. */
static enum os_status validar(const struct gen_caller *c, os_handle_t h, uint32_t derecho)
{
    os_objid_t obj;

    if (c->kind != GEN_KIND_OS2 && c->kind != GEN_KIND_NATIVE)
        return OS_INVALID_HANDLE;
    return objref_validar(&tabla, c->pid, h, derecho, &obj);
}

enum os_status kal42_ipc_io_write(const struct gen_caller *caller, os_handle_t h, const uint8_t *buf, uint32_t buf_len,
                                  os_size_t total, os_size_t chunk_off, os_size_t *written)
{
    enum os_status st = validar(caller, h, OBJREF_WRITE);
    uint32_t n = 0;

    /* Every chunk goes out as it comes: the console has no space to reserve
     * (Spec S12, R1; D-255, 2). */
    (void)total;
    (void)chunk_off;
    uint64_t t0 = ahora_ns();

    if (st != OS_OK)
        return st;
    /* Decision 3: in stream mode the bytes go to COM1 unchanged (D-63) and to
     * the buffer; in screen mode only to the buffer, and the burst is drawn. */
    if (sesion.modo == TEXTSES_FLUJO) {
        st = escribir_todo(buf, buf_len, &n, "io.write");
        contar_bytes(n);
        struct rafaga nada = { 0, seL4_NoError };

        textses_escribir(&sesion, buf, n);
        textses_dibujar(&sesion, emitir, &nada);   /* stream: forgets the changes, emits nothing */
        contar_ocupado(t0);
    } else {
        textses_escribir(&sesion, buf, buf_len);
        st = dibujar(t0, "io.write");
        n = st == OS_OK ? buf_len : 0;
    }
    *written = os_size(n);
    return st;
}

enum os_status kal42_ipc_io_read(const struct gen_caller *caller, os_handle_t h, uint8_t *buf, uint32_t buf_cap,
                                 os_size_t *n)
{
    enum os_status st = validar(caller, h, 0);

    (void)buf;
    (void)buf_cap;
    (void)n;
    /* Keyboard input is milestone 6 (D-141): NOT_SUPPORTED with any right
     * (Spec S12, R1). */
    return st != OS_OK ? st : OS_NOT_SUPPORTED;
}

enum os_status kal42_ipc_io_flush(const struct gen_caller *caller, os_handle_t h)
{
    return validar(caller, h, OBJREF_WRITE);   /* no buffer: nothing to flush */
}

enum os_status kal42_ipc_io_seek(const struct gen_caller *caller, os_handle_t h, os_offset_t off, uint32_t whence,
                                 os_offset_t *pos)
{
    enum os_status st = validar(caller, h, 0);

    (void)off;
    (void)whence;
    (void)pos;
    /* A character device has no position: NOT_SUPPORTED with any right and
     * any whence, also 3 «invalid» (D-173). */
    return st != OS_OK ? st : OS_NOT_SUPPORTED;
}

enum os_status kal42_ipc_io_query(const struct gen_caller *caller, os_handle_t h, uint32_t *class, uint32_t *flags)
{
    enum os_status st = validar(caller, h, OBJREF_QUERY);

    if (st != OS_OK)
        return st;
    *class = CLASE_DISPOSITIVO;
    *flags = FLAG_CARACTERES | FLAG_SALIDA;
    return OS_OK;
}

/* --- text: the session (Spec H6, R5; D-263, D-271) ------------------------------------- */

static int puede_text(const struct gen_caller *c)
{
    return c->kind == GEN_KIND_OS2 || c->kind == GEN_KIND_NATIVE;
}

static enum os_status estado(enum textses_estado e)
{
    return e == TEXTSES_FILA ? OS_INVALID_ROW : e == TEXTSES_COLUMNA ? OS_INVALID_COLUMN : OS_OK;
}

/* Every request of text except stats; t0 is when it was received. */
static int recibir(const struct gen_caller *caller, uint64_t *t0)
{
    if (!puede_text(caller))
        return 0;
    cont.peticiones++;
    *t0 = ahora_ns();
    return 1;
}

/* Status of the core, then the drawing of the request (also after a failure,
 * which changes nothing: it emits nothing). */
static enum os_status terminar(enum textses_estado e, uint64_t t0, const char *donde)
{
    enum os_status st = dibujar(t0, donde);

    return e != TEXTSES_OK ? estado(e) : st;
}

/* Decision B of the IDL of R5: every chunk is one more write of the same
 * interpreter; a sequence cut between chunks goes on in the next one. */
enum os_status kal42_ipc_text_tty(const struct gen_caller *caller, const uint8_t *buf, uint32_t buf_len,
                                  os_size_t *written)
{
    uint64_t t0;
    enum os_status st;

    if (!recibir(caller, &t0))
        return OS_ACCESS_DENIED;
    st = terminar(textses_vio_tty(&sesion, buf, buf_len), t0, "text.tty");
    *written = os_size(buf_len);
    return st;
}

enum os_status kal42_ipc_text_write_chars(const struct gen_caller *caller, uint32_t row, uint32_t col,
                                          const uint8_t *buf, uint32_t buf_len)
{
    uint64_t t0;

    if (!recibir(caller, &t0))
        return OS_ACCESS_DENIED;
    return terminar(textses_vio_caracteres(&sesion, buf, buf_len, row, col), t0, "text.write_chars");
}

enum os_status kal42_ipc_text_write_cells(const struct gen_caller *caller, uint32_t row, uint32_t col,
                                          const uint8_t *buf, uint32_t buf_len)
{
    uint64_t t0;

    if (!recibir(caller, &t0))
        return OS_ACCESS_DENIED;
    return terminar(textses_vio_celdas(&sesion, buf, buf_len, row, col), t0, "text.write_cells");
}

/* The cells go straight to the window of the caller (D-271, 2). */
enum os_status kal42_ipc_text_read_cells(const struct gen_caller *caller, uint32_t row, uint32_t col, uint8_t *buf,
                                         uint32_t buf_cap, uint32_t *n)
{
    uint64_t t0;
    uint32_t cb = buf_cap;
    enum textses_estado e;

    if (!recibir(caller, &t0))
        return OS_ACCESS_DENIED;
    e = textses_vio_leer(&sesion, buf, &cb, row, col);
    *n = cb;
    contar_ocupado(t0);
    return estado(e);
}

enum os_status kal42_ipc_text_scroll_up(const struct gen_caller *caller, uint32_t top, uint32_t left,
                                        uint32_t bottom, uint32_t right, uint32_t lines, const uint8_t *cell,
                                        uint32_t cell_len)
{
    uint64_t t0;

    if (!recibir(caller, &t0))
        return OS_ACCESS_DENIED;
    if (cell_len != 2)
        return OS_INVALID_ARGUMENT;
    return terminar(textses_vio_desplazar(&sesion, top, left, bottom, right, lines, cell), t0, "text.scroll_up");
}

enum os_status kal42_ipc_text_cursor_get(const struct gen_caller *caller, uint32_t *row, uint32_t *col)
{
    uint64_t t0;

    if (!recibir(caller, &t0))
        return OS_ACCESS_DENIED;
    textses_vio_cursor(&sesion, row, col);
    return OS_OK;
}

enum os_status kal42_ipc_text_cursor_set(const struct gen_caller *caller, uint32_t row, uint32_t col)
{
    uint64_t t0;

    if (!recibir(caller, &t0))
        return OS_ACCESS_DENIED;
    return terminar(textses_vio_poner_cursor(&sesion, row, col), t0, "text.cursor_set");
}

enum os_status kal42_ipc_text_ansi_get(const struct gen_caller *caller, uint32_t *on)
{
    uint64_t t0;

    if (!recibir(caller, &t0))
        return OS_ACCESS_DENIED;
    *on = (uint32_t)textses_vio_ansi(&sesion);
    return OS_OK;
}

enum os_status kal42_ipc_text_ansi_set(const struct gen_caller *caller, uint32_t on)
{
    uint64_t t0;

    if (!recibir(caller, &t0))
        return OS_ACCESS_DENIED;
    textses_vio_poner_ansi(&sesion, on != 0);
    return OS_OK;
}

enum os_status kal42_ipc_text_mode(const struct gen_caller *caller, uint32_t *rows, uint32_t *cols)
{
    uint64_t t0;

    if (!recibir(caller, &t0))
        return OS_ACCESS_DENIED;
    *rows = TEXTSES_FILAS;
    *cols = TEXTSES_COLUMNAS;
    return OS_OK;
}

/* Keyboard: R6 (IRQ 4, the queue and the deferred wait of key_read). */
enum os_status kal42_ipc_text_key_read(const struct gen_caller *caller, uint32_t wait, uint32_t *present,
                                       uint32_t *character, uint32_t *scan, uint32_t *state, uint32_t *ext,
                                       uint32_t *ms)
{
    uint64_t t0;

    (void)wait;
    (void)present;
    (void)character;
    (void)scan;
    (void)state;
    (void)ext;
    (void)ms;
    return recibir(caller, &t0) ? OS_NOT_SUPPORTED : OS_ACCESS_DENIED;
}

enum os_status kal42_ipc_text_key_peek(const struct gen_caller *caller, uint32_t *present, uint32_t *character,
                                       uint32_t *scan, uint32_t *state, uint32_t *ext, uint32_t *ms)
{
    uint64_t t0;

    (void)present;
    (void)character;
    (void)scan;
    (void)state;
    (void)ext;
    (void)ms;
    return recibir(caller, &t0) ? OS_NOT_SUPPORTED : OS_ACCESS_DENIED;
}

enum os_status kal42_ipc_text_key_flush(const struct gen_caller *caller)
{
    uint64_t t0;

    return recibir(caller, &t0) ? OS_NOT_SUPPORTED : OS_ACCESS_DENIED;
}

enum os_status kal42_ipc_text_key_status(const struct gen_caller *caller, uint32_t *state)
{
    uint64_t t0;

    (void)state;
    return recibir(caller, &t0) ? OS_NOT_SUPPORTED : OS_ACCESS_DENIED;
}

/* Servers and native processes, as console.stats (S8 decision 42). */
enum os_status kal42_ipc_text_stats(const struct gen_caller *caller, uint32_t *requests, uint32_t *com1_bytes,
                                    uint32_t *burst_max, uint32_t *busy_max_us, uint32_t *redraws)
{
    if (!puede_console(caller))
        return OS_ACCESS_DENIED;
    *requests = cont.peticiones;
    *com1_bytes = cont.com1;
    *burst_max = cont.rafaga_max;
    *busy_max_us = cont.ocupado_max_us;
    *redraws = cont.redibujos;
    return OS_OK;
}

#ifdef GEN_CHECK_STATUS
/* An undeclared status is a test failure (D-128): «consola: » on COM2. */
void gen_status_undeclared(uint32_t label, uint32_t status)
{
    kal42_puts("consola: estado no declarado etiqueta=");
    kal42_put_hex(label);
    kal42_puts(" estado=");
    kal42_put_dec(status);
    kal42_puts("\n");
}
#endif

static const struct srv_service servicios[] = {
    { 6, gen_console_demux },
    { 9, gen_io_demux },
    { 10, gen_objref_demux },
    { 16, gen_xfer_demux },
    { 13, gen_proclife_demux },
    { 18, gen_text_demux },
};

int main(void)
{
    static const char saludo[] = "S7 consola\r\n";
    seL4_Error err;

    err = uart_init(&uart);
    if (err != seL4_NoError)
        registrar_error("uart_init", err);
    escribir((const uint8_t *)saludo, sizeof saludo - 1, &err);
    if (err != seL4_NoError)
        registrar_error("saludo", err);
    objref_init(&tabla, refs, MAX_REFS, vigente, GEN_MAX_TASKS);
    textses_init(&sesion);
    srv_defer_init(GEN_DEFERRED_SLOTS_CONSOLE);
    gen_task_ready();
    srv_loop(servicios, sizeof servicios / sizeof servicios[0]);
}
