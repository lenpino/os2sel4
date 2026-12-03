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
 *
 * With OS2_TEXT_REGISTRO (test image h6ba only; Spec H6b, R6), every text
 * request is logged on COM2 as it arrives, before any check: «consola: text
 * <op> pid=<p> tid=<t>» and its inputs (the bytes as n=, suma= and texto=).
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
#include "uart_rx.h"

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


/* The UART error is logged on COM2 (seL4_DebugPutChar). */
static void registrar_error(const char *donde, seL4_Error err)
{
    kal42_puts("consola: error de seL4 ");
    kal42_put_dec(err);
    kal42_puts(" en ");
    kal42_puts(donde);
    kal42_puts("\n");
}

static uint64_t ahora_ns(void)
{
    os_instant_t t = os_instant(0);

    return clock_now(&t) == OS_OK ? os_instant_v(t) : 0;
}

/* --- The UART: a single receive path and the bounded wait (D-271, 6) ------------------ */

/* Limit of the wait for LSR.THRE before one byte (not observed: a choice of
 * os2sel4, about 115 bytes at 115 200 baud; a 16550 that works empties its
 * holding register in 87 µs). Beyond it, IO_ERROR (decision 22 of S8). */
#define ESPERA_TX_MAX_NS 10000000ull

static struct uart_rx_cont rx;
static uint32_t tx_agotadas, irq_vacias;

static void despertar(void);

/* Threads waiting in text.key_read (Spec H6, R6): one slot per thread of every
 * task, as the bank of deferred replies; answered in the order they came. */
static struct espera {
    gen_token_t ficha;
    uint32_t kind, pid;
} esperas[GEN_DEFERRED_SLOTS_CONSOLE];
static uint32_t esperas_ini, esperas_n;
static seL4_Error rx_err;   /* error of the last register read that failed */

static int leer_registro(void *arg, uint32_t reg, uint8_t *v)
{
    seL4_Error err = uart_leer(&uart, reg, v);

    (void)arg;
    if (err != seL4_NoError)
        rx_err = err;
    return err != seL4_NoError;
}

static void entregar(void *arg, const uint8_t *p, uint32_t n)
{
    os_instant_t t = os_instant(0);

    (void)arg;
    clock_now(&t);
    textses_entrada(&sesion, p, n, clock_ms_count(t));
}

/*
 * The single drain (D-271, 6, A): used by the IRQ 4 and by the wait of the
 * transmitter, with the same queue and counters. *lsr gets the last LSR.
 * Returns seL4_NoError or the error of the read that failed.
 */
static seL4_Error drenar(uint8_t *lsr)
{
    rx_err = seL4_NoError;
    return uart_rx_drenar(leer_registro, 0, entregar, 0, &rx, lsr) < 0 ? rx_err : seL4_NoError;
}

/* One burst: bytes sent, the first UART error, whether the wait of the
 * transmitter reached its limit, with the time it measured, and whether the
 * clock failed during it. */
struct rafaga {
    uint32_t n;
    seL4_Error err;
    int agotada;
    uint64_t agotada_us;
    int sin_reloj;
};

/* The first and the last reading of the clock in one wait of the transmitter:
 * only for the line of an exhausted wait (docs/incidencias.md, I-2). */
struct lecturas {
    int hay;
    uint64_t primera, ultima;
};

static int reloj_ns(void *arg, uint64_t *ns)
{
    struct lecturas *l = arg;
    os_instant_t t = os_instant(0);

    if (clock_now(&t) != OS_OK)
        return 1;
    *ns = os_instant_v(t);
    if (!l->hay)
        l->primera = *ns;
    l->hay = 1;
    l->ultima = *ns;
    return 0;
}

/* Waits for THRE draining the receive FIFO meanwhile (D-271, 6), with a limit
 * that holds whatever the clock does (lib/uart, BUG-009), and writes c. */
static void enviar(struct rafaga *r, uint8_t c)
{
    struct lecturas l = { 0, 0, 0 };

    rx_err = seL4_NoError;
    switch (uart_tx_esperar(leer_registro, 0, entregar, 0, &rx, reloj_ns, &l, ESPERA_TX_MAX_NS)) {
    case UART_TX_LISTO:
        break;
    case UART_TX_FALLA_UART:
        r->err = rx_err;
        return;
    case UART_TX_AGOTADA:
        r->agotada = 1;
        r->agotada_us = (l.ultima - l.primera) / 1000u;
        tx_agotadas++;
        return;
    case UART_TX_FALLA_RELOJ:
        r->sin_reloj = 1;
        return;
    }
    r->err = uart_escribir_thr(&uart, c);
    if (r->err == seL4_NoError)
        r->n++;
}

static void emitir(void *arg, const uint8_t *p, uint32_t n)
{
    struct rafaga *r = arg;
    uint32_t i;

    for (i = 0; i < n && r->err == seL4_NoError && !r->agotada && !r->sin_reloj; i++)
        enviar(r, p[i]);
}

/* The failure of a burst, on COM2: the seL4 error or the exhausted wait. */
static int fallo_rafaga(const struct rafaga *r, const char *donde)
{
    if (r->agotada) {
        kal42_puts("consola: espera del transmisor agotada en ");
        kal42_puts(donde);
        kal42_puts(" us=");
        kal42_put_dec(r->agotada_us);
        kal42_puts("\n");
        return 1;
    }
    if (r->sin_reloj) {
        kal42_puts("consola: reloj fallido en la espera del transmisor en ");
        kal42_puts(donde);
        kal42_puts("\n");
        return 1;
    }
    if (r->err != seL4_NoError) {
        registrar_error(donde, r->err);
        return 1;
    }
    return 0;
}

/* --- Bursts of the text session ------------------------------------------------------- */

/* Bytes of one request to COM1, for the counters. */
static void contar_bytes(uint32_t n)
{
    cont.com1 += n;
    if (n > cont.rafaga_max)
        cont.rafaga_max = n;
}

/* Busy time of a request (text.stats; D-271, 7): from its reception to the
 * end of all its work, after the reply, so that the keyboard operations and
 * the answers to the waiting threads after the drawing count (BUG-012). */
static struct textses_ocupado ocupado;

static void fin_ocupado(void)
{
    textses_ocupado_fin(&ocupado, ahora_ns());
    cont.ocupado_max_us = ocupado.max_us;
}

static void medir(void)
{
    textses_ocupado_inicio(&ocupado, ahora_ns());
    srv_after_reply(fin_ocupado);
}

/*
 * Ends a request of the session: draws the pending changes in a single burst
 * (nothing in stream mode) and updates the counters. IO_ERROR if the UART
 * fails; the buffer keeps the change and the next full redraw sends it.
 */
static enum os_status dibujar(const char *donde)
{
    struct rafaga r = { 0, seL4_NoError, 0, 0, 0 };

    if (sesion.modo == TEXTSES_PANTALLA && sesion.prefijo)
        cont.redibujos++;
    textses_dibujar(&sesion, emitir, &r);
    contar_bytes(r.n);
    despertar();   /* keys drained while waiting for the transmitter */
    if (fallo_rafaga(&r, donde)) {
        textses_desalinear(&sesion);
        return OS_IO_ERROR;
    }
    return OS_OK;
}

/* Writes the whole buf; IO_ERROR if the UART fails or the wait of the
 * transmitter reaches its limit (S8 decision 22; D-271, 6, C). */
static enum os_status escribir_todo(const uint8_t *buf, uint32_t n, uint32_t *escritos, const char *donde)
{
    struct rafaga r = { 0, seL4_NoError, 0, 0, 0 };

    emitir(&r, buf, n);
    *escritos = r.n;
    despertar();
    return fallo_rafaga(&r, donde) ? OS_IO_ERROR : OS_OK;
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

/* Spec H7, R4 (D-295, 1): no object with two ends here. */
enum os_status kal42_ipc_objref_create_pair(const struct gen_caller *caller, os_procid_t proc, os_handle_t h_r,
                                            os_handle_t h_w, os_size_t size, os_objid_t *obj, uint32_t *rights_r,
                                            uint32_t *rights_w)
{
    (void)caller;
    (void)proc;
    (void)h_r;
    (void)h_w;
    (void)size;
    (void)obj;
    (void)rights_r;
    (void)rights_w;
    return OS_NOT_SUPPORTED;
}

/*
 * --- xfer and proclife (Spec S11, R2; D-223): a single-loop server whose
 * operations with a window are all synchronous (text.key_read, the only
 * deferred one, has no window): receiving the message is the drain (no
 * operation of the caller can still access its window).
 */
enum os_status kal42_ipc_xfer_drain(const struct gen_caller *caller, os_procid_t proc, uint32_t slot)
{
    (void)caller;
    (void)proc;
    (void)slot;
    return OS_OK;
}

/* proclife.exit (D-198): drops the keyboard waits of the process without
 * answering (D-200, gen_defer_drop), keeping the order of the others. */
enum os_status kal42_ipc_proclife_exit(const struct gen_caller *caller, os_procid_t proc)
{
    uint32_t i, n = esperas_n, quedan = 0;

    (void)caller;
    for (i = 0; i < n; i++) {
        struct espera e = esperas[(esperas_ini + i) % GEN_DEFERRED_SLOTS_CONSOLE];

        if (e.kind != GEN_KIND_SERVER && e.pid == os_procid_index(proc))
            gen_defer_drop(e.ficha);
        else
            esperas[(esperas_ini + quedan++) % GEN_DEFERRED_SLOTS_CONSOLE] = e;
    }
    esperas_n = quedan;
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

    if (st != OS_OK)
        return st;
    medir();
    /* Decision 3: in stream mode the bytes go to COM1 unchanged (D-63) and to
     * the buffer; in screen mode only to the buffer, and the burst is drawn. */
    if (sesion.modo == TEXTSES_FLUJO) {
        st = escribir_todo(buf, buf_len, &n, "io.write");
        contar_bytes(n);
        struct rafaga nada = { 0, seL4_NoError, 0, 0, 0 };

        textses_escribir(&sesion, buf, n);
        textses_dibujar(&sesion, emitir, &nada);   /* stream: forgets the changes, emits nothing */
    } else {
        textses_escribir(&sesion, buf, buf_len);
        st = dibujar("io.write");
        n = st == OS_OK ? buf_len : 0;
    }
    *written = os_size(n);
    return st;
}

enum os_status kal42_ipc_io_read(const struct gen_caller *caller, os_handle_t h, os_size_t total, os_size_t chunk_off,
                                 uint8_t *buf, uint32_t buf_cap, os_size_t *n)
{
    enum os_status st = validar(caller, h, 0);

    (void)total;       /* Spec H7, R4 (D-296, 2): every chunk is answered on its own */
    (void)chunk_off;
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

#ifdef OS2_TEXT_REGISTRO
/* --- Log of the text requests (Spec H6b, R6: the test of the segmented ABI) -------------- */

#define REG_TEXTO_MAX 96u

static void reg_op(const struct gen_caller *c, const char *op)
{
    kal42_puts("consola: text ");
    kal42_puts(op);
    kal42_puts(" pid=");
    kal42_put_dec(c->pid);
    kal42_puts(" tid=");
    kal42_put_dec(c->tid);
}

static void reg_num(const char *k, uint32_t v)
{
    kal42_puts(" ");
    kal42_puts(k);
    kal42_puts("=");
    kal42_put_dec(v);
}

/* The length, the sum of the bytes and the first REG_TEXTO_MAX of them, printable ASCII or \xHH. */
static void reg_bytes(const uint8_t *b, uint32_t n)
{
    static const char d[] = "0123456789abcdef";
    char e[2] = { 0, 0 };
    uint32_t i, suma = 0;

    for (i = 0; i < n; i++)
        suma += b[i];
    reg_num("n", n);
    reg_num("suma", suma);
    kal42_puts(" texto=\"");
    for (i = 0; i < n && i < REG_TEXTO_MAX; i++) {
        if (b[i] >= 0x20u && b[i] < 0x7Fu && b[i] != '"' && b[i] != '\\') {
            e[0] = (char)b[i];
            kal42_puts(e);
        } else {
            kal42_puts("\\x");
            e[0] = d[b[i] >> 4];
            kal42_puts(e);
            e[0] = d[b[i] & 0xFu];
            kal42_puts(e);
        }
    }
    kal42_puts("\"");
}

static void reg_fin(void)
{
    kal42_puts("\n");
}

#define REG(x) (x)
#else
#define REG(x) ((void)0)
#endif

/* Every request of text except stats: counted, and its busy time measured. */
static int recibir(const struct gen_caller *caller)
{
    if (!puede_text(caller))
        return 0;
    cont.peticiones++;
    medir();
    return 1;
}

/* Status of the core, then the drawing of the request (also after a failure,
 * which changes nothing: it emits nothing). */
static enum os_status terminar(enum textses_estado e, const char *donde)
{
    enum os_status st = dibujar(donde);

    return e != TEXTSES_OK ? estado(e) : st;
}

/* Decision B of the IDL of R5: every chunk is one more write of the same
 * interpreter; a sequence cut between chunks goes on in the next one. */
enum os_status kal42_ipc_text_tty(const struct gen_caller *caller, const uint8_t *buf, uint32_t buf_len,
                                  os_size_t *written)
{
    enum os_status st;

    REG((reg_op(caller, "tty"), reg_bytes(buf, buf_len), reg_fin()));
    if (!recibir(caller))
        return OS_ACCESS_DENIED;
    st = terminar(textses_vio_tty(&sesion, buf, buf_len), "text.tty");
    *written = os_size(buf_len);
    return st;
}

enum os_status kal42_ipc_text_write_chars(const struct gen_caller *caller, uint32_t row, uint32_t col,
                                          const uint8_t *buf, uint32_t buf_len)
{

    REG((reg_op(caller, "write_chars"), reg_num("row", row), reg_num("col", col), reg_bytes(buf, buf_len),
         reg_fin()));
    if (!recibir(caller))
        return OS_ACCESS_DENIED;
    return terminar(textses_vio_caracteres(&sesion, buf, buf_len, row, col), "text.write_chars");
}

enum os_status kal42_ipc_text_write_cells(const struct gen_caller *caller, uint32_t row, uint32_t col,
                                          const uint8_t *buf, uint32_t buf_len)
{

    REG((reg_op(caller, "write_cells"), reg_num("row", row), reg_num("col", col), reg_bytes(buf, buf_len),
         reg_fin()));
    if (!recibir(caller))
        return OS_ACCESS_DENIED;
    return terminar(textses_vio_celdas(&sesion, buf, buf_len, row, col), "text.write_cells");
}

/* The cells go straight to the window of the caller (D-271, 2). */
enum os_status kal42_ipc_text_read_cells(const struct gen_caller *caller, uint32_t row, uint32_t col, uint8_t *buf,
                                         uint32_t buf_cap, uint32_t *n)
{
    uint32_t cb = buf_cap;
    enum textses_estado e;

    REG((reg_op(caller, "read_cells"), reg_num("row", row), reg_num("col", col), reg_num("cap", buf_cap),
         reg_fin()));
    if (!recibir(caller))
        return OS_ACCESS_DENIED;
    e = textses_vio_leer(&sesion, buf, &cb, row, col);
    *n = cb;
    return estado(e);
}

enum os_status kal42_ipc_text_scroll_up(const struct gen_caller *caller, uint32_t top, uint32_t left,
                                        uint32_t bottom, uint32_t right, uint32_t lines, const uint8_t *cell,
                                        uint32_t cell_len)
{

    REG((reg_op(caller, "scroll_up"), reg_num("top", top), reg_num("left", left), reg_num("bottom", bottom),
         reg_num("right", right), reg_num("lines", lines), reg_bytes(cell, cell_len), reg_fin()));
    if (!recibir(caller))
        return OS_ACCESS_DENIED;
    if (cell_len != 2)
        return OS_INVALID_ARGUMENT;
    return terminar(textses_vio_desplazar(&sesion, top, left, bottom, right, lines, cell), "text.scroll_up");
}

enum os_status kal42_ipc_text_cursor_get(const struct gen_caller *caller, uint32_t *row, uint32_t *col)
{

    REG((reg_op(caller, "cursor_get"), reg_fin()));
    if (!recibir(caller))
        return OS_ACCESS_DENIED;
    textses_vio_cursor(&sesion, row, col);
    return OS_OK;
}

enum os_status kal42_ipc_text_cursor_set(const struct gen_caller *caller, uint32_t row, uint32_t col)
{

    REG((reg_op(caller, "cursor_set"), reg_num("row", row), reg_num("col", col), reg_fin()));
    if (!recibir(caller))
        return OS_ACCESS_DENIED;
    return terminar(textses_vio_poner_cursor(&sesion, row, col), "text.cursor_set");
}

enum os_status kal42_ipc_text_ansi_get(const struct gen_caller *caller, uint32_t *on)
{

    REG((reg_op(caller, "ansi_get"), reg_fin()));
    if (!recibir(caller))
        return OS_ACCESS_DENIED;
    *on = (uint32_t)textses_vio_ansi(&sesion);
    return OS_OK;
}

enum os_status kal42_ipc_text_ansi_set(const struct gen_caller *caller, uint32_t on)
{

    REG((reg_op(caller, "ansi_set"), reg_num("on", on), reg_fin()));
    if (!recibir(caller))
        return OS_ACCESS_DENIED;
    textses_vio_poner_ansi(&sesion, on != 0);
    return OS_OK;
}

enum os_status kal42_ipc_text_mode(const struct gen_caller *caller, uint32_t *rows, uint32_t *cols,
                                   uint32_t *buf_bytes)
{

    REG((reg_op(caller, "mode"), reg_fin()));
    if (!recibir(caller))
        return OS_ACCESS_DENIED;
    *rows = TEXTSES_FILAS;
    *cols = TEXTSES_COLUMNAS;
    *buf_bytes = TEXTSES_CELDAS * 2u;
    return OS_OK;
}

/*
 * --- Keyboard (Spec H6, R6; D-266, D-271, 5): the IRQ 4 drains the FIFO into the
 * queue of lib/textses; key_read with an empty queue defers its reply (D-200)
 * and the waiting threads are answered in the order they came, when a key
 * arrives, without polling.
 */

/* The keys of decision 7 are ASCII: their code point is the character itself;
 * an arrow or a function key has none (Spec H6, R7). */
static void tecla_a_salidas(const struct textses_tecla *t, uint32_t *character, uint32_t *unicode, uint32_t *scan,
                            uint32_t *state, uint32_t *ext, uint32_t *ms)
{
    *character = t->caracter;
    *unicode = t->no_caracter ? 0u : t->caracter;
    *scan = t->scan;
    *state = t->estado;
    *ext = t->no_caracter;
    *ms = (uint32_t)t->tiempo;
}

/* Answers the waiting threads while there are keys. */
static void despertar(void)
{
    struct textses_tecla t;
    uint32_t c, u, sc, st, ext, ms;

    while (esperas_n > 0 && textses_tecla_sacar(&sesion, &t)) {
        struct espera *e = &esperas[esperas_ini];

        esperas_ini = (esperas_ini + 1) % GEN_DEFERRED_SLOTS_CONSOLE;
        esperas_n--;
        tecla_a_salidas(&t, &c, &u, &sc, &st, &ext, &ms);
        gen_text_key_read_reply(e->ficha, OS_OK, 1, c, u, sc, st, ext, ms);
    }
}

/* Drains what came during the request and answers the waiting threads. */
static void tras_peticion(void)
{
    uint8_t lsr;

    drenar(&lsr);
    despertar();
}

/* how of text.key_read (Spec H6, R7). */
#define KEY_SIN_ESPERA 0u
#define KEY_CON_ESPERA 1u
#define KEY_VER 2u

enum os_status kal42_ipc_text_key_read(const struct gen_caller *caller, uint32_t how, uint32_t *present,
                                       uint32_t *character, uint32_t *unicode, uint32_t *scan, uint32_t *state,
                                       uint32_t *ext, uint32_t *ms)
{
    struct textses_tecla t;
    gen_token_t ficha;

    REG((reg_op(caller, "key_read"), reg_num("how", how), reg_fin()));
    if (how == KEY_VER)
        return kal42_ipc_text_key_peek(caller, present, character, unicode, scan, state, ext, ms);
    if (!recibir(caller))
        return OS_ACCESS_DENIED;
    if (how != KEY_SIN_ESPERA && how != KEY_CON_ESPERA)
        return OS_INVALID_ARGUMENT;
    tras_peticion();
    if (esperas_n == 0 && textses_tecla_sacar(&sesion, &t)) {
        *present = 1;
        tecla_a_salidas(&t, character, unicode, scan, state, ext, ms);
        return OS_OK;
    }
    *present = *character = *unicode = *scan = *state = *ext = *ms = 0;
    if (how == KEY_SIN_ESPERA)
        return OS_OK;
    ficha = esperas_n < GEN_DEFERRED_SLOTS_CONSOLE ? gen_text_key_read_defer(caller) : 0;
    if (ficha == 0) {
        /* stubgen sizes the bank for every possible thread: this should never happen. */
        kal42_puts("consola: aviso: banco de esperas de teclado lleno\n");
        return OS_QUOTA_EXCEEDED;
    }
    esperas[(esperas_ini + esperas_n) % GEN_DEFERRED_SLOTS_CONSOLE] =
        (struct espera){ ficha, caller->kind, caller->pid };
    esperas_n++;
    return OS_OK;   /* ignored: the demultiplexer sees the deferral */
}

enum os_status kal42_ipc_text_key_peek(const struct gen_caller *caller, uint32_t *present, uint32_t *character,
                                       uint32_t *unicode, uint32_t *scan, uint32_t *state, uint32_t *ext,
                                       uint32_t *ms)
{
    struct textses_tecla t;

    REG((reg_op(caller, "key_peek"), reg_fin()));
    if (!recibir(caller))
        return OS_ACCESS_DENIED;
    tras_peticion();
    *present = (uint32_t)textses_tecla_ver(&sesion, &t);
    if (*present)
        tecla_a_salidas(&t, character, unicode, scan, state, ext, ms);
    else
        *character = *unicode = *scan = *state = *ext = *ms = 0;
    return OS_OK;
}

enum os_status kal42_ipc_text_key_flush(const struct gen_caller *caller)
{

    REG((reg_op(caller, "key_flush"), reg_fin()));
    if (!recibir(caller))
        return OS_ACCESS_DENIED;
    tras_peticion();
    textses_teclado_vaciar(&sesion);
    return OS_OK;
}

enum os_status kal42_ipc_text_key_status(const struct gen_caller *caller, uint32_t *state)
{

    REG((reg_op(caller, "key_status"), reg_fin()));
    if (!recibir(caller))
        return OS_ACCESS_DENIED;
    *state = 0;
    return OS_OK;
}

enum os_status kal42_ipc_text_key_stats(const struct gen_caller *caller, uint32_t *rx_bytes, uint32_t *overruns,
                                        uint32_t *line_errors, uint32_t *keys_lost, uint32_t *seq_dropped,
                                        uint32_t *irq_empty, uint32_t *tx_timeouts)
{
    if (!puede_console(caller))
        return OS_ACCESS_DENIED;
    *rx_bytes = rx.bytes;
    *overruns = rx.desbordes;
    *line_errors = rx.errores;
    *keys_lost = sesion.teclas_perdidas;
    *seq_dropped = sesion.secuencias_descartadas;
    *irq_empty = irq_vacias;
    *tx_timeouts = tx_agotadas;
    return OS_OK;
}

/* IRQ 4: drain, acknowledge, drain again (a byte that came between the drain
 * and the acknowledgement gives no new edge), and answer the waiting threads.
 * An interrupt with the FIFO empty is acknowledged without error and counted
 * (D-271, 6, A). */
void srv_notify(uint64_t bits)
{
    uint32_t antes = rx.vacias;
    uint8_t lsr;

    if ((bits & KAL42_NOTIFY_IRQ) == 0)
        return;
    drenar(&lsr);
    if (rx.vacias != antes)
        irq_vacias++;
    seL4_IRQHandler_Ack(GEN_SLOT_IRQ);
    drenar(&lsr);
    despertar();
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
    uint32_t n;

    textses_init(&sesion);   /* before the first drain */
    err = uart_init(&uart);
    if (err != seL4_NoError)
        registrar_error("uart_init", err);
    escribir_todo((const uint8_t *)saludo, sizeof saludo - 1, &n, "saludo");
#ifdef GEN_IRQ_PIN_CONSOLE
    /* Keyboard by the IRQ 4 (D-64, D-266), in the images whose servers.toml
     * gives console the interrupt. */
    err = uart_rx_activar(&uart);
    if (err != seL4_NoError)
        registrar_error("uart_rx_activar", err);
#endif
    objref_init(&tabla, refs, MAX_REFS, vigente, GEN_MAX_TASKS);
    srv_defer_init(GEN_DEFERRED_SLOTS_CONSOLE);
    gen_task_ready();
    srv_loop(servicios, sizeof servicios / sizeof servicios[0]);
}
