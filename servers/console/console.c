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
 * Console of Spec H8 (R2; D-306, D-307): the drawing and the input go through
 * the contracts and the minimal router of lib/consola. The serial backend of
 * COM1 (serie.c) is behind them; the requests of text work on the session of
 * the caller, which with one session is the active one.
 *
 * Output by image (Spec H8, R3; D-311): an image whose servers.toml gives
 * console device memory (device_memory) draws on the VGA text backend and not
 * on COM1; every other image draws on COM1, as before. The input of the
 * terminal of COM1 stays in both. In the VGA image the counters com1 and
 * rafaga_max of text.stats count the bytes the VGA backend wrote (2 per
 * cell), and redibujos the drawings that wrote every cell. Every request that
 * draws is measured with lib/clock (the update of lib/textses, the drawing
 * of the backend and the cells written), and each call of text.stats writes
 * the maximum and the total since the previous call on COM2, as «consola med
 * vga …», without changing text.stats.
 *
 * Input by image (Spec H8, R4; D-309, D-311): an image built with CONSOLA_PS2
 * (its CMakeLists adds the source of the backend) reads the keyboard through
 * the 8042 controller with the IRQ of servers.toml (pin 1) instead of the
 * receive interrupt of COM1. Its events go to the queue of the session with
 * textses_tecla_poner, the same queue and rules as the terminal of COM1
 * (D-309, 3). text.key_stats then gives the bytes of the keyboard, the
 * interrupts without data and the dropped keys in rx_bytes, irq_empty and
 * seq_dropped, and each call writes every counter of the backend on COM2
 * («consola ps2 …»), the bytes of the auxiliary device included.
 *
 * Interactive image (Spec H8, R5; D-311): with CONSOLA_SIN_COM1 the image
 * gives console no COM1 (its ports and the UART are never touched: no
 * greeting, no drain), and console.write, which the VGA backend does not
 * draw, is counted (calls and bytes) and the count goes on COM2 with the
 * other counters. With CONSOLA_REGISTRO_TECLAS every key that key_read
 * delivers is written on COM2 («consola tecla …»), followed by the counters
 * of the PS/2 backend and of the VGA backend since the previous key; the
 * same counters are written when a process ends (proclife.exit).
 *
 * With OS2_TEXT_REGISTRO (test image h6ba only; Spec H6b, R6), every text
 * request is logged on COM2 as it arrives, before any check: «consola: text
 * <op> pid=<p> tid=<t>» and its inputs (the bytes as n=, suma= and texto=).
 *
 * Line input (Spec H10, H10c; D-347): io.read on the console object reads
 * one line with the engine and the delivery rules of lib/consola (line.c,
 * reads.c), up to LIMITE_IO_READ data bytes (a provisional value, D-347, 2).
 * A read without a finished line waits with a deferred reply (defers of
 * servers.toml); io.read and text.key_read with wait share one queue in
 * arrival order (D-347, 6). xfer.drain and proclife.exit cancel, without a
 * reply, the reads of the thread or of the process that ends (D-223; D-347,
 * 7). With os2 subscribed, Ctrl+C is a signal (D-348); without a subscriber,
 * console delivers the key 0x03. The README gives the details.
 */

#include <sel4/sel4.h>

#include "gen_console_demux.h"
#include "gen_cspace.h"
#include "gen_interrupt_demux.h"
#include "gen_io_demux.h"
#include "gen_objref_demux.h"
#include "gen_proclife_demux.h"
#include "gen_text_demux.h"
#include "gen_xfer_demux.h"
#include "gen_task_client.h"
#include "clock.h"
#include "consola.h"
#include "objref.h"
#include "kal42_boot.h"
#include "marks.h"
#include "reads.h"
#include "serie.h"
#include "srvloop.h"
#include "textses.h"
#include "transport_sel4.h"
#ifdef GEN_DEVMEM_PADDR_CONSOLE
#include "vga.h"
#define CONSOLA_VGA 1
#endif
#ifdef CONSOLA_PS2
#include "i8042.h"
#endif

/* Neutral properties of console.query (D-60). */
#define FLAG_CARACTERES 0x1u
#define FLAG_SALIDA 0x2u
#define FLAG_ENTRADA 0x4u  /* given since the maintenance after H10c (I-12): the console reads with io.read */

/* Single object: the console (objid 1), with READ (Spec H10, H10c), WRITE and
 * QUERY rights. */
#define OBJ_CONSOLA 1u
#define DERECHOS_ADMITIDOS (OBJREF_READ | OBJREF_WRITE | OBJREF_QUERY)
#define CLASE_DISPOSITIVO 2u   /* io.query: character device */
#define MAX_REFS 256u

/* Length limit of a line read by io.read (Spec H10, H10c; D-347, 2;
 * «Provisional rules of H10c»): a provisional value of os2sel4, not a limit
 * documented by OS/2. The line with its CR LF stays below GEN_MAX_BYTES, so a
 * line never fills a transfer chunk; if the transfer changes, the limit is
 * reviewed explicitly. */
#define LIMITE_IO_READ 437u
_Static_assert(LIMITE_IO_READ + 2u < GEN_MAX_BYTES, "a line of io.read and its CR LF must stay below GEN_MAX_BYTES");
_Static_assert(LIMITE_IO_READ <= LINE_CAP, "the line engine cannot hold the limit of io.read");

static struct objref_ent refs[MAX_REFS];
static uint32_t vigente[GEN_MAX_TASKS];
static struct objref_tabla tabla;

/* D-271 (1): the whole screen fits in one transfer window. */
_Static_assert(TEXTSES_CELDAS * 2u <= GEN_WINDOW_BYTES, "the screen does not fit in the transfer window");

static struct textses sesion;

/* The router (D-306): one session, and the output backend of the image (D-311). */
#ifdef CONSOLA_VGA
static const struct consola_salida *const salidas[] = { &vga_salida };
#else
static const struct consola_salida *const salidas[] = { &serie_salida };
#endif
static struct consola cons;

/* Spec H10, H10d (D-348): the interruption marks of the reads (lib/marks/)
 * and the break key of the router (text.break_subscribe). */
static uint8_t marcas_mem[GEN_MAX_TASKS * GEN_MAX_THREADS];
static struct marks marcas;
static struct consola_break ruptura;

/* Counters of text.stats (D-271, 7). */
static struct {
    uint32_t peticiones, com1, rafaga_max, ocupado_max_us, redibujos;
} cont;


static uint64_t ahora_ns(void)
{
    os_instant_t t = os_instant(0);

    return clock_now(&t) == OS_OK ? os_instant_v(t) : 0;
}

#ifndef CONSOLA_PS2
static uint32_t irq_vacias;   /* IRQ 4 with the FIFO empty */
#endif

static void despertar(void);
static void tras_peticion(void);
#ifdef CONSOLA_REGISTRO_TECLAS
static void contadores_publicar(void);
#endif

/* Reads of the input (Spec H10, H10c; D-347, 6): the line reads of io.read
 * and the key reads of text.key_read wait in one queue, in the order they
 * came (lib/consola/reads.h); one record per thread of every task, as the
 * bank of deferred replies (Spec H6, R6). */
static struct reads_op ops_lectura[GEN_DEFERRED_SLOTS_CONSOLE];
static struct reads lecturas;

/* The request in progress, for diferir: its caller and whether it is io.read. */
static const struct gen_caller *actual;
static int actual_io_read;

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

#ifdef CONSOLA_VGA
/* console.write in the VGA image (Spec H8, R5): calls and bytes. */
static uint32_t vga_directo_llamadas, vga_directo_bytes;

/* Measurements of R3 (Spec H8, «Lo que fija R2 para R3»), per request that
 * draws, in ns: the update of lib/textses (from the reception to the
 * drawing), the drawing of the VGA backend and the cells it wrote. */
static struct {
    uint64_t t0;
    uint32_t peticiones;
    uint64_t textses_total, vga_total, celdas_total;
    uint64_t textses_max, vga_max;
    uint32_t celdas_max;
} med;

static void med_publicar(void)
{
    kal42_puts("consola med vga peticiones=");
    kal42_put_dec(med.peticiones);
    kal42_puts(" textses_ns_max=");
    kal42_put_dec(med.textses_max);
    kal42_puts(" textses_ns_total=");
    kal42_put_dec(med.textses_total);
    kal42_puts(" vga_ns_max=");
    kal42_put_dec(med.vga_max);
    kal42_puts(" vga_ns_total=");
    kal42_put_dec(med.vga_total);
    kal42_puts(" celdas_max=");
    kal42_put_dec(med.celdas_max);
    kal42_puts(" celdas_total=");
    kal42_put_dec(med.celdas_total);
    kal42_puts("\n");
    med.peticiones = med.celdas_max = 0;
    med.textses_total = med.vga_total = med.celdas_total = med.textses_max = med.vga_max = 0;
}
#endif

static void medir(void)
{
    uint64_t ns = ahora_ns();

    textses_ocupado_inicio(&ocupado, ns);
#ifdef CONSOLA_VGA
    med.t0 = ns;
#endif
    srv_after_reply(fin_ocupado);
}

/*
 * Ends a request of the session: the outputs draw the pending changes of the
 * active session in a single burst (nothing in stream mode) and the counters
 * are updated. IO_ERROR if an output fails; the backend logs it.
 */
static enum os_status dibujar(const char *donde)
{
    struct consola_res r;
#ifdef CONSOLA_VGA
    uint64_t t1 = ahora_ns(), t2;

    r = consola_dibujar(&cons, donde);
    t2 = ahora_ns();
    if (vga_celdas == TEXTSES_CELDAS)
        cont.redibujos++;
    if (med.t0 != 0) {
        uint64_t tt = t1 - med.t0, tv = t2 - t1;

        med.peticiones++;
        med.textses_total += tt;
        med.vga_total += tv;
        med.celdas_total += vga_celdas;
        if (tt > med.textses_max)
            med.textses_max = tt;
        if (tv > med.vga_max)
            med.vga_max = tv;
        if (vga_celdas > med.celdas_max)
            med.celdas_max = vga_celdas;
        med.t0 = 0;
    }
#else
    struct textses *activa = consola_activa(&cons);

    if (activa->modo == TEXTSES_PANTALLA && activa->prefijo)
        cont.redibujos++;
    r = consola_dibujar(&cons, donde);
#endif
    contar_bytes(r.enviados);
    despertar();   /* keys drained while waiting for the transmitter */
    return r.falla ? OS_IO_ERROR : OS_OK;
}

/* Writes the whole buf outside the session; IO_ERROR if an output fails or
 * the wait of the transmitter reaches its limit (S8 decision 22; D-271, 6, C). */
static enum os_status escribir_todo(const uint8_t *buf, uint32_t n, uint32_t *escritos, const char *donde)
{
    struct consola_res r = consola_directo(&cons, buf, n, donde);

    *escritos = r.enviados;
    despertar();
    return r.falla ? OS_IO_ERROR : OS_OK;
}

/* --- Functions of the reads (Spec H10, H10c; D-347) ------------------------------------- */

/*
 * The echo of the line engine goes to the active output (D-311) as io.write:
 * in stream mode to COM1 unchanged and to the buffer, otherwise to the buffer
 * and drawn. A failure of the output is logged by the backend; the line goes
 * on. despertar, called inside, does not reenter the reads (reads_advance).
 */
static void eco(void *ctx, const uint8_t *b, uint32_t n)
{
    (void)ctx;
#ifndef CONSOLA_VGA
    if (sesion.modo == TEXTSES_FLUJO) {
        uint32_t m = 0;

        (void)escribir_todo(b, n, &m, "eco");
        contar_bytes(m);
        textses_escribir(&sesion, b, m);
        (void)consola_dibujar(&cons, "eco");   /* stream: forgets the changes, emits nothing */
        return;
    }
#endif
    textses_escribir(&sesion, b, n);
    (void)dibujar("eco");
}

/* The cursor column of the session, for the width of a Tab. */
static uint32_t columna(void *ctx)
{
    (void)ctx;
    return sesion.col;
}

static int sacar_tecla(void *ctx, struct textses_tecla *t)
{
    (void)ctx;
    return textses_tecla_sacar(&sesion, t);
}

static uint64_t diferir(void *ctx)
{
    (void)ctx;
    return actual_io_read ? gen_io_read_defer(actual) : gen_text_key_read_defer(actual);
}

/* data = 0: the bytes are already in the window of the caller. */
static void responder_linea(void *ctx, uint64_t ficha, const uint8_t *data, uint32_t n)
{
    (void)ctx;
    gen_io_read_reply(ficha, OS_OK, data, data != 0 ? n : 0, os_size(n));
}

static void responder_tecla(void *ctx, uint64_t ficha, const struct textses_tecla *t);

static void descartar(void *ctx, uint64_t ficha)
{
    (void)ctx;
    gen_defer_drop(ficha);
}

/* Spec H10, H10d: a waiting read interrupted by interrupt.raise. */
static void responder_interrumpida(void *ctx, uint64_t ficha, uint32_t kind)
{
    (void)ctx;
    if (kind == READS_LINE)
        gen_io_read_reply(ficha, OS_INTERRUPTED, 0, 0, os_size(0));
    else
        gen_text_key_read_reply(ficha, OS_INTERRUPTED, 0, 0, 0, 0, 0, 0, 0);
}

static const struct reads_fn fn_lecturas = {
    0, sacar_tecla, diferir, responder_linea, responder_tecla, descartar, responder_interrumpida,
    { 0, eco, columna },
};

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
#ifdef CONSOLA_VGA
    /* Spec H8, R5: the VGA backend does not draw it; it is counted, not lost
     * in silence (spec, «Lo que fija R3 para R4 a R6»). */
    vga_directo_llamadas++;
    vga_directo_bytes += buf_len;
#endif
    return st;
}

enum os_status kal42_ipc_console_query(const struct gen_caller *caller, uint32_t *flags)
{
    if (!puede_console(caller))
        return OS_ACCESS_DENIED;
    *flags = FLAG_CARACTERES | FLAG_SALIDA | FLAG_ENTRADA;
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
                                     uint32_t mode, os_size_t cbfile, uint32_t refuse_attrs, const uint8_t *name,
                                     uint32_t name_len, os_objid_t *obj, uint32_t *rights, uint32_t *action)
{
    (void)caller;
    (void)proc;
    (void)h;
    (void)flags;
    (void)mode;
    (void)cbfile;
    (void)refuse_attrs;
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
 * --- xfer and proclife (Spec S11, R2; D-223). Since H10c a line read of
 * io.read may wait with the window of its caller (D-347, 4): xfer.drain drops
 * without answering every read of the slot before it answers, so after it no
 * operation of (proc, slot) can reach its window. A line being edited by a
 * dropped read is dropped too (D-347, 7). Key reads of the slot (they have no
 * window) are dropped as well: their thread will never take the key.
 */
enum os_status kal42_ipc_xfer_drain(const struct gen_caller *caller, os_procid_t proc, uint32_t slot)
{
    (void)caller;
    reads_drain(&lecturas, os_procid_index(proc), slot);
    return OS_OK;
}

/* --- interrupt (Spec H10, H10d, section 3; D-348, 4): only the personality
 * (callers, checked by the demultiplexer). raise answers the waiting read of
 * the thread INTERRUPTED and marks it; clear ends the mark. The rules are in
 * lib/consola/reads.h. */
enum os_status kal42_ipc_interrupt_raise(const struct gen_caller *caller, os_procid_t proc, uint32_t tid)
{
    (void)caller;
    reads_raise(&lecturas, os_procid_index(proc), tid);
    return OS_OK;
}

enum os_status kal42_ipc_interrupt_clear(const struct gen_caller *caller, os_procid_t proc, uint32_t tid)
{
    (void)caller;
    reads_clear(&lecturas, os_procid_index(proc), tid);
    return OS_OK;
}

/* proclife.exit (D-198): drops the reads of the process without answering
 * (D-200, gen_defer_drop), keeping the order of the others; the rest of a
 * finished line stays in the session (D-347, 7). */
enum os_status kal42_ipc_proclife_exit(const struct gen_caller *caller, os_procid_t proc)
{
    (void)caller;
    reads_exit(&lecturas, os_procid_index(proc));
#ifdef CONSOLA_REGISTRO_TECLAS
    contadores_publicar();   /* the counters when a process ends (Spec H8, R5) */
#endif
#ifdef OS2_PRUEBA_SENAL
    srv_defer_report("console", marks_count(&marcas));   /* test image h10de (Spec H10, H10d, section 5) */
#endif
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
     * the buffer; in screen mode only to the buffer, and the burst is drawn.
     * VGA shows the session in both modes (Spec H8, R3): always the second. */
#ifndef CONSOLA_VGA
    if (sesion.modo == TEXTSES_FLUJO) {
        st = escribir_todo(buf, buf_len, &n, "io.write");
        contar_bytes(n);
        textses_escribir(&sesion, buf, n);
        (void)consola_dibujar(&cons, "io.write");   /* stream: forgets the changes, emits nothing */
        *written = os_size(n);
        return st;
    }
#endif
    textses_escribir(&sesion, buf, buf_len);
    st = dibujar("io.write");
    n = st == OS_OK ? buf_len : 0;
    *written = os_size(n);
    return st;
}

/*
 * io.read (Spec H10, H10c; D-347): a line read of the console. Order of
 * idl/core/io.toml: the reference, then the right READ (the operation is
 * supported). The keys that came during the request are drained first. A
 * read that cannot be served at once waits with a deferred reply (D-347, 4);
 * a chunk that is not the first of the call never waits (D-296, 2). buf is
 * the window of the caller above the threshold (D-222).
 */
enum os_status kal42_ipc_io_read(const struct gen_caller *caller, os_handle_t h, os_size_t total, os_size_t chunk_off,
                                 uint8_t *buf, uint32_t buf_cap, os_size_t *n)
{
    enum os_status st = validar(caller, h, OBJREF_READ);
    uint32_t m = 0;
    int diferida = 0;

    (void)total;   /* every chunk is answered on its own (Spec H7, R4; D-296, 2) */
    *n = os_size(0);
    if (st != OS_OK)
        return st;
    tras_peticion();
    actual = caller;
    actual_io_read = 1;
    st = reads_line(&lecturas, caller->pid, caller->tid, buf, buf_cap,
                    buf == (uint8_t *)GEN_WINDOW_SERVER(caller->pid, caller->tid), os_size_v(chunk_off) != 0,
                    LIMITE_IO_READ, &m, &diferida);
    if (st == OS_INTERRUPTED)
        return st;   /* Spec H10, H10d: the thread is marked; nothing was read */
    if (st != OS_OK) {
        /* stubgen sizes the bank for every possible thread: this should never happen. */
        kal42_puts("consola: aviso: banco de lecturas lleno\n");
        return OS_IO_ERROR;
    }
    *n = os_size(m);
    return OS_OK;   /* ignored if it was deferred: the demultiplexer sees the deferral */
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
    *flags = FLAG_CARACTERES | FLAG_SALIDA | FLAG_ENTRADA;
    return OS_OK;
}

/* Spec SG, R2 (D-352): the console has no metadata of a file. */
enum os_status kal42_ipc_io_stat(const struct gen_caller *caller, os_handle_t h, uint32_t *attr, uint32_t *valid,
                                 uint64_t *size, uint64_t *allocated, uint64_t *created, uint64_t *accessed,
                                 uint64_t *written)
{
    enum os_status st = validar(caller, h, 0);

    *attr = *valid = 0;
    *size = *allocated = *created = *accessed = *written = 0;
    return st != OS_OK ? st : OS_NOT_SUPPORTED;
}

enum os_status kal42_ipc_io_set_stat(const struct gen_caller *caller, os_handle_t h, uint32_t mask, uint32_t attr,
                                     uint64_t created, uint64_t accessed, uint64_t written)
{
    enum os_status st = validar(caller, h, 0);

    (void)mask;
    (void)attr;
    (void)created;
    (void)accessed;
    (void)written;
    return st != OS_OK ? st : OS_NOT_SUPPORTED;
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
#ifdef CONSOLA_PS2
/* The counters of the PS/2 backend on COM2 (Spec H8, R4 and R5). */
static void ps2_publicar(void)
{
    struct i8042_cont k;

    i8042_contadores(&k);
    kal42_puts("consola ps2 bytes=");
    kal42_put_dec(k.bytes);
    kal42_puts(" aux=");
    kal42_put_dec(k.aux);
    kal42_puts(" descartadas=");
    kal42_put_dec(k.descartadas);
    kal42_puts(" vacias=");
    kal42_put_dec(k.vacias);
    kal42_puts(" fallas=");
    kal42_put_dec(k.fallas);
    kal42_puts(" perdidas=");
    kal42_put_dec(sesion.teclas_perdidas);
    kal42_puts("\n");
}
#endif

#ifdef CONSOLA_REGISTRO_TECLAS
/* Spec H8, R5: the counters of the interactive image on COM2. */
static void contadores_publicar(void)
{
#ifdef CONSOLA_PS2
    ps2_publicar();
#endif
#ifdef CONSOLA_VGA
    med_publicar();
    kal42_puts("consola vga console_write llamadas=");
    kal42_put_dec(vga_directo_llamadas);
    kal42_puts(" bytes=");
    kal42_put_dec(vga_directo_bytes);
    kal42_puts("\n");
#endif
}

/* Spec H8, R5: a key that key_read delivers, as its outputs (TEXT32 builds
 * KBDKEYINFO from them), and the counters since the previous key. */
static void registrar_tecla(const struct textses_tecla *t)
{
    kal42_puts("consola tecla caracter=");
    kal42_put_hex(t->caracter);
    kal42_puts(" unicode=");
    kal42_put_hex(t->no_caracter ? 0u : t->caracter);
    kal42_puts(" scan=");
    kal42_put_hex(t->scan);
    kal42_puts(" estado=");
    kal42_put_hex(t->estado);
    kal42_puts(" ext=");
    kal42_put_hex(t->no_caracter);
    kal42_puts("\n");
    contadores_publicar();
}
#define REGISTRAR_TECLA(t) registrar_tecla(t)
#else
#define REGISTRAR_TECLA(t) ((void)0)
#endif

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

/* Serves the reads that wait with the keys of the session (Spec H10, H10c):
 * the line being edited takes them, or the key reads in their order. */
static void despertar(void)
{
    reads_advance(&lecturas);
}

/* Answers a deferred key read with its key. */
static void responder_tecla(void *ctx, uint64_t ficha, const struct textses_tecla *t)
{
    uint32_t c, u, sc, st, ext, ms;

    (void)ctx;
    tecla_a_salidas(t, &c, &u, &sc, &st, &ext, &ms);
    REGISTRAR_TECLA(t);
    gen_text_key_read_reply(ficha, OS_OK, 1, c, u, sc, st, ext, ms);
}

/* Drains what came during the request and answers the waiting threads. */
static void tras_peticion(void)
{
#ifndef CONSOLA_SIN_COM1
    uint8_t lsr;

    serie_drenar(&lsr);
#endif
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
    int hay = 0, diferida = 0;
    enum os_status st;

    REG((reg_op(caller, "key_read"), reg_num("how", how), reg_fin()));
    if (how == KEY_VER)
        return kal42_ipc_text_key_peek(caller, present, character, unicode, scan, state, ext, ms);
    if (!recibir(caller))
        return OS_ACCESS_DENIED;
    if (how != KEY_SIN_ESPERA && how != KEY_CON_ESPERA)
        return OS_INVALID_ARGUMENT;
    tras_peticion();
    /* Spec H10, H10c (D-347, 6): the key reads wait in the queue of the line
     * reads, in the order they came; without a wait, a key only when no read
     * waits. */
    actual = caller;
    actual_io_read = 0;
    st = reads_key(&lecturas, caller->pid, caller->tid, how == KEY_CON_ESPERA, &t, &hay, &diferida);
    if (st == OS_INTERRUPTED) {   /* Spec H10, H10d: the thread is marked */
        *present = *character = *unicode = *scan = *state = *ext = *ms = 0;
        return st;
    }
    if (st != OS_OK) {
        /* stubgen sizes the bank for every possible thread: this should never happen. */
        kal42_puts("consola: aviso: banco de esperas de teclado lleno\n");
        *present = *character = *unicode = *scan = *state = *ext = *ms = 0;
        return OS_QUOTA_EXCEEDED;
    }
    if (hay) {
        *present = 1;
        tecla_a_salidas(&t, character, unicode, scan, state, ext, ms);
        REGISTRAR_TECLA(&t);
        return OS_OK;
    }
    *present = *character = *unicode = *scan = *state = *ext = *ms = 0;
    return OS_OK;   /* ignored if it was deferred: the demultiplexer sees the deferral */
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
#ifdef CONSOLA_PS2
    *state = i8042_estado();   /* the state of the translator between key presses (BUG-016) */
#else
    *state = 0;                /* COM1 sends characters, not presses: no state */
#endif
    return OS_OK;
}

enum os_status kal42_ipc_text_key_stats(const struct gen_caller *caller, uint32_t *rx_bytes, uint32_t *overruns,
                                        uint32_t *line_errors, uint32_t *keys_lost, uint32_t *seq_dropped,
                                        uint32_t *irq_empty, uint32_t *tx_timeouts)
{
    if (!puede_console(caller))
        return OS_ACCESS_DENIED;
#ifdef CONSOLA_PS2
    struct i8042_cont k;

    i8042_contadores(&k);
    ps2_publicar();
    *rx_bytes = k.bytes;
    *overruns = *line_errors = 0;
    *keys_lost = sesion.teclas_perdidas;
    *seq_dropped = k.descartadas + sesion.secuencias_descartadas;
    *irq_empty = k.vacias;
    *tx_timeouts = serie_tx_agotadas;
#else
    *rx_bytes = serie_rx.bytes;
    *overruns = serie_rx.desbordes;
    *line_errors = serie_rx.errores;
    *keys_lost = sesion.teclas_perdidas;
    *seq_dropped = sesion.secuencias_descartadas;
    *irq_empty = irq_vacias;
    *tx_timeouts = serie_tx_agotadas;
#endif
    return OS_OK;
}

/* IRQ 4: drain, acknowledge, drain again (a byte that came between the drain
 * and the acknowledgement gives no new edge), and answer the waiting threads.
 * An interrupt with the FIFO empty is acknowledged without error and counted
 * (D-271, 6, A). */
void srv_notify(uint64_t bits)
{
    if ((bits & KAL42_NOTIFY_IRQ) == 0)
        return;
#ifdef CONSOLA_PS2
    /* IRQ 1 (Spec H8, R4), in the same order; an interrupt without data is
     * tolerated and counted (seen in A and B in R1). */
    i8042_drenar(1);
    seL4_IRQHandler_Ack(GEN_SLOT_IRQ);
    i8042_drenar(0);
#else
    uint32_t antes = serie_rx.vacias;
    uint8_t lsr;

    serie_drenar(&lsr);
    if (serie_rx.vacias != antes)
        irq_vacias++;
    seL4_IRQHandler_Ack(GEN_SLOT_IRQ);
    serie_drenar(&lsr);
#endif
    despertar();
}

/* Servers and native processes, as console.stats (S8 decision 42). */
enum os_status kal42_ipc_text_stats(const struct gen_caller *caller, uint32_t *requests, uint32_t *com1_bytes,
                                    uint32_t *burst_max, uint32_t *busy_max_us, uint32_t *redraws)
{
    if (!puede_console(caller))
        return OS_ACCESS_DENIED;
#ifdef CONSOLA_VGA
    med_publicar();
#endif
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

/* --- Break key (Spec H10, H10d, section 2, rule 1; D-348). Only the
 * personality (callers, checked by the demultiplexer); the rules are in
 * lib/consola/consola.h. */
static void avisar_ruptura(void *ctx, uint32_t servidor)
{
    (void)ctx;
    transport_signal(GEN_SLOT_NOTIFY_BREAK(servidor));
}

enum os_status kal42_ipc_text_break_subscribe(const struct gen_caller *caller, uint32_t on)
{
    if (caller->kind != GEN_KIND_SERVER)
        return OS_ACCESS_DENIED;
    consola_break_subscribe(&cons, caller->pid, on != 0);
    return OS_OK;
}

enum os_status kal42_ipc_text_break_take(const struct gen_caller *caller, uint32_t *count, uint32_t *session)
{
    *count = *session = 0;
    if (caller->kind != GEN_KIND_SERVER || consola_break_take(&cons, caller->pid, count, session) != 0)
        return OS_ACCESS_DENIED;
    return OS_OK;
}

static const struct srv_service servicios[] = {
    { 6, gen_console_demux },
    { 9, gen_io_demux },
    { 10, gen_objref_demux },
    { 16, gen_xfer_demux },
    { 13, gen_proclife_demux },
    { 18, gen_text_demux },
    { 20, gen_interrupt_demux },
};

int main(void)
{
    static const char saludo[] = "S7 consola\r\n";
    uint32_t n;

    textses_init(&sesion);   /* before the first drain */
    consola_init(&cons, &sesion, 1, salidas, sizeof salidas / sizeof salidas[0]);
    consola_break_init(&cons, &ruptura, avisar_ruptura, 0);   /* before the first key */
    marks_init(&marcas, marcas_mem, GEN_MAX_TASKS, GEN_MAX_THREADS);
#ifndef CONSOLA_SIN_COM1
    serie_init(&cons);
#endif
#ifdef CONSOLA_VGA
    vga_init();
#endif
#ifndef CONSOLA_SIN_COM1
    escribir_todo((const uint8_t *)saludo, sizeof saludo - 1, &n, "saludo");
#else
    (void)saludo;
    (void)n;
#endif
#if defined(CONSOLA_PS2)
    /* Keyboard by the 8042 and the IRQ 1 (Spec H8, R4). A byte left in the
     * output buffer at boot would hold back the next interrupt: it is read
     * now. No command goes to the controller. */
    i8042_init(&cons);
    i8042_drenar(0);
#elif defined(GEN_IRQ_PIN_CONSOLE)
    /* Keyboard by the IRQ 4 (D-64, D-266), in the images whose servers.toml
     * gives console the interrupt. */
    serie_rx_activar();
#endif
    objref_init(&tabla, refs, MAX_REFS, vigente, GEN_MAX_TASKS);
    reads_init(&lecturas, ops_lectura, GEN_DEFERRED_SLOTS_CONSOLE, &fn_lecturas, &marcas);
    srv_defer_init(GEN_DEFERRED_SLOTS_CONSOLE);
    gen_task_ready();
    srv_loop(servicios, sizeof servicios / sizeof servicios[0]);
}
