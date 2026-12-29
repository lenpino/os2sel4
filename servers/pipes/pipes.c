/*
 * pipes server (Spec H7, R4; D-285, D-295, D-296): anonymous pipes, neutral,
 * without the headers of the OS/2 personality (A1). objects creates a pipe
 * with objref.create_pair and installs copies with objref.add; io.read and
 * io.write come from the monitor routed by handle (D-125). The decisions
 * (buffers, ends, queues, deferred operations) are in lib/pipes/ (pure,
 * tested in the host); this file adapts the generated demultiplexers to it.
 *
 * Deferred replies (D-296, 2; servers.toml, defers): a read on an empty pipe
 * and a write that does not fit keep the token of gen_io_*_defer. D-223 in
 * full (no exception of D-292): xfer.drain drops without answering every
 * operation of the slot before it answers, and proclife.exit (exit order 1,
 * before objects and memory) drops those of the process and its references.
 * The window of a caller is GEN_WINDOW_SERVER(pid, tid) (D-222); while an
 * operation waits, the core keeps that address, valid until the drain.
 *
 * Interruption (Spec H10, H10d, section 3; D-348, 4): interrupt.raise and
 * interrupt.clear, only from the personality; the marks and the decisions
 * are in lib/pipes/ with lib/marks/.
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_interrupt_demux.h"
#include "gen_io_demux.h"
#include "gen_objref_demux.h"
#include "gen_proclife_demux.h"
#include "gen_task_client.h"
#include "gen_xfer_demux.h"
#include "kal42_boot.h"
#include "marks.h"
#include "pipes.h"
#include "srvloop.h"

/* References: every handle of every process may hold an end; this bound is
 * an initial value, not architecture (QUOTA_EXCEEDED beyond it). */
#define PIPES_REFS 4096u
#define PIPES_BLOQUES (GEN_PIPES_SPACE / PIPES_BLOQUE)

static struct pipes_pipe tabla_pipes[GEN_PIPES_MAX];
static struct pipes_ref refs[PIPES_REFS];
static struct pipes_op ops[GEN_DEFERRED_SLOTS_PIPES];
static uint8_t espacio[PIPES_BLOQUES * PIPES_BLOQUE];
static uint8_t bloque_usado[PIPES_BLOQUES];
static struct pipes pipes;
static uint8_t marcas_mem[GEN_MAX_TASKS * GEN_MAX_THREADS];
static struct marks marcas;   /* Spec H10, H10d */

/* The request in progress, for diferir. */
static const struct gen_caller *actual;
static int actual_escribe;

static uint64_t diferir(void *ctx)
{
    (void)ctx;
    return actual_escribe ? gen_io_write_defer(actual) : gen_io_read_defer(actual);
}

static void responder_escritura(void *ctx, uint64_t ficha, enum os_status st, uint32_t escritos)
{
    (void)ctx;
    gen_io_write_reply(ficha, st, os_size(escritos));
}

/* datos = 0: the bytes are already in the window of the caller. */
static void responder_lectura(void *ctx, uint64_t ficha, const uint8_t *datos, uint32_t n)
{
    (void)ctx;
    gen_io_read_reply(ficha, OS_OK, datos, datos != 0 ? n : 0, os_size(n));
}

static void descartar(void *ctx, uint64_t ficha)
{
    (void)ctx;
    gen_defer_drop(ficha);
}

/* Spec H10, H10d: a waiting operation interrupted by interrupt.raise. */
static void interrumpida(void *ctx, uint64_t ficha, uint32_t lado, uint32_t escritos)
{
    (void)ctx;
    if (lado == PIPES_ESCRITURA)
        gen_io_write_reply(ficha, OS_INTERRUPTED, os_size(escritos));
    else
        gen_io_read_reply(ficha, OS_INTERRUPTED, 0, 0, os_size(0));
}

static const struct pipes_fn fn = { 0, diferir, responder_escritura, responder_lectura, descartar, interrumpida };

static int es_objects(const struct gen_caller *c)
{
    return c->kind == GEN_KIND_SERVER && c->tid == 0 && c->pid == GEN_SERVER_OBJECTS;
}

/* An OS/2 thread or a native process; a server has no handles here. */
static int es_proceso(const struct gen_caller *c)
{
    return c->kind == GEN_KIND_OS2 || c->kind == GEN_KIND_NATIVE;
}

static int por_ventana(const struct gen_caller *c, const uint8_t *buf)
{
    return buf == (const uint8_t *)GEN_WINDOW_SERVER(c->pid, c->tid);
}

static void aviso_banco(enum os_status st)
{
    /* stubgen sizes the bank for every possible thread: this should never happen. */
    if (st == OS_IO_ERROR)
        kal42_puts("pipes: aviso: banco de operaciones lleno\n");
}

/* --- objref (only objects; D-122, D-295, 1) ---------------------------------------------- */

enum os_status kal42_ipc_objref_add(const struct gen_caller *caller, os_procid_t proc, os_handle_t h, os_objid_t obj,
                                    uint32_t rights)
{
    if (!es_objects(caller))
        return OS_ACCESS_DENIED;
    return pipes_agregar(&pipes, proc, h, obj, rights);
}

enum os_status kal42_ipc_objref_drop(const struct gen_caller *caller, os_procid_t proc, os_handle_t h)
{
    if (es_objects(caller))
        pipes_soltar(&pipes, proc, h);
    return OS_OK;
}

enum os_status kal42_ipc_objref_drop_all(const struct gen_caller *caller, os_procid_t proc)
{
    if (es_objects(caller))
        pipes_soltar_todo(&pipes, proc);
    return OS_OK;
}

enum os_status kal42_ipc_objref_open(const struct gen_caller *caller, os_procid_t proc, os_handle_t h,
                                     uint32_t disposition, uint32_t mode, os_size_t cbfile, uint32_t refuse_attrs,
                                     const uint8_t *name, uint32_t name_len, os_objid_t *obj, uint32_t *rights,
                                     uint32_t *action)
{
    (void)caller;
    (void)proc;
    (void)h;
    (void)disposition;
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

enum os_status kal42_ipc_objref_create_pair(const struct gen_caller *caller, os_procid_t proc, os_handle_t h_r,
                                            os_handle_t h_w, os_size_t size, os_objid_t *obj, uint32_t *rights_r,
                                            uint32_t *rights_w)
{
    uint64_t s = os_size_v(size);

    if (!es_objects(caller))
        return OS_NOT_SUPPORTED;
    if (s > GEN_PIPES_SPACE)
        return OS_NO_MEMORY;
    return pipes_crear(&pipes, proc, h_r, h_w, (uint32_t)s, obj, rights_r, rights_w);
}

/* --- io: by handle, validated with the references (D-122) ------------------------------ */

enum os_status kal42_ipc_io_write(const struct gen_caller *caller, os_handle_t h, const uint8_t *buf, uint32_t buf_len,
                                  os_size_t total, os_size_t chunk_off, os_size_t *written)
{
    uint32_t n = 0;
    int diferida = 0;
    enum os_status st;

    (void)total;       /* every chunk waits until it is written whole */
    (void)chunk_off;
    if (!es_proceso(caller))
        return OS_INVALID_HANDLE;
    actual = caller;
    actual_escribe = 1;
    st = pipes_escribir(&pipes, caller->pid, caller->tid, h, buf, buf_len, por_ventana(caller, buf), &n, &diferida);
    aviso_banco(st);
    *written = os_size(n);
    return st;   /* ignored if it was deferred: the demultiplexer sees the deferral */
}

enum os_status kal42_ipc_io_read(const struct gen_caller *caller, os_handle_t h, os_size_t total, os_size_t chunk_off,
                                 uint8_t *buf, uint32_t buf_cap, os_size_t *n)
{
    uint32_t m = 0;
    int diferida = 0;
    enum os_status st;

    (void)total;
    if (!es_proceso(caller))
        return OS_INVALID_HANDLE;
    actual = caller;
    actual_escribe = 0;
    /* D-296 (2): only the chunk of offset 0 may wait. */
    st = pipes_leer(&pipes, caller->pid, caller->tid, h, buf, buf_cap, por_ventana(caller, buf),
                    os_size_v(chunk_off) != 0, &m, &diferida);
    aviso_banco(st);
    *n = os_size(m);
    return st;
}

enum os_status kal42_ipc_io_flush(const struct gen_caller *caller, os_handle_t h)
{
    uint32_t rights, lado;
    enum os_status st;

    if (!es_proceso(caller))
        return OS_INVALID_HANDLE;
    if ((st = pipes_ref_de(&pipes, caller->pid, h, &rights, &lado)) != OS_OK)
        return st;
    return (rights & PIPES_DERECHO_ESCRIBIR) != 0 ? OS_OK : OS_ACCESS_DENIED;
}

/* A pipe has no position (validation order of idl/core/io.toml: reference, then operation). */
enum os_status kal42_ipc_io_seek(const struct gen_caller *caller, os_handle_t h, os_offset_t off, uint32_t whence,
                                 os_offset_t *pos)
{
    uint32_t rights, lado;
    enum os_status st;

    (void)off;
    (void)whence;
    *pos = os_offset(0);
    if (!es_proceso(caller))
        return OS_INVALID_HANDLE;
    if ((st = pipes_ref_de(&pipes, caller->pid, h, &rights, &lado)) != OS_OK)
        return st;
    return OS_NOT_SUPPORTED;
}

enum os_status kal42_ipc_io_query(const struct gen_caller *caller, os_handle_t h, uint32_t *class, uint32_t *flags)
{
    uint32_t rights, lado;
    enum os_status st;

    if (!es_proceso(caller))
        return OS_INVALID_HANDLE;
    if ((st = pipes_ref_de(&pipes, caller->pid, h, &rights, &lado)) != OS_OK)
        return st;
    if ((rights & PIPES_DERECHO_CONSULTAR) == 0)
        return OS_ACCESS_DENIED;
    *class = PIPES_CLASE;
    *flags = lado == PIPES_LECTURA ? PIPES_FLAG_ENTRADA : PIPES_FLAG_SALIDA;
    return OS_OK;
}

/* Spec SG, R2 (D-352): a pipe has no metadata of a file. */
enum os_status kal42_ipc_io_stat(const struct gen_caller *caller, os_handle_t h, uint32_t *attr, uint32_t *valid,
                                 uint64_t *size, uint64_t *allocated, uint64_t *created, uint64_t *accessed,
                                 uint64_t *written)
{
    uint32_t rights, lado;

    *attr = *valid = 0;
    *size = *allocated = *created = *accessed = *written = 0;
    if (!es_proceso(caller) || pipes_ref_de(&pipes, caller->pid, h, &rights, &lado) != OS_OK)
        return OS_INVALID_HANDLE;
    return OS_NOT_SUPPORTED;
}

enum os_status kal42_ipc_io_set_stat(const struct gen_caller *caller, os_handle_t h, uint32_t mask, uint32_t attr,
                                     uint64_t created, uint64_t accessed, uint64_t written)
{
    uint32_t rights, lado;

    (void)mask;
    (void)attr;
    (void)created;
    (void)accessed;
    (void)written;
    if (!es_proceso(caller) || pipes_ref_de(&pipes, caller->pid, h, &rights, &lado) != OS_OK)
        return OS_INVALID_HANDLE;
    return OS_NOT_SUPPORTED;
}

/* --- xfer and proclife (D-223 in full; D-295, 2 and 3) ---------------------------------- */

/* Drops without answering the operations of the slot, then answers: after this
 * no operation of (proc, slot) can reach its window. */
enum os_status kal42_ipc_xfer_drain(const struct gen_caller *caller, os_procid_t proc, uint32_t slot)
{
    (void)caller;
    pipes_drenar(&pipes, os_procid_index(proc), slot);
    return OS_OK;
}

/* interrupt (Spec H10, H10d): only the personality (callers, checked by the
 * demultiplexer). */
enum os_status kal42_ipc_interrupt_raise(const struct gen_caller *caller, os_procid_t proc, uint32_t tid)
{
    (void)caller;
    pipes_raise(&pipes, os_procid_index(proc), tid);
    return OS_OK;
}

enum os_status kal42_ipc_interrupt_clear(const struct gen_caller *caller, os_procid_t proc, uint32_t tid)
{
    (void)caller;
    pipes_clear(&pipes, os_procid_index(proc), tid);
    return OS_OK;
}

/* The operations of the process, then its references; idempotent. */
enum os_status kal42_ipc_proclife_exit(const struct gen_caller *caller, os_procid_t proc)
{
    (void)caller;
    pipes_salir(&pipes, proc);
#ifdef OS2_PRUEBA_SENAL
    srv_defer_report("pipes", marks_count(&marcas));   /* test image h10de (Spec H10, H10d, section 5) */
#endif
    return OS_OK;
}

#ifdef GEN_CHECK_STATUS
/* An undeclared status is a test failure (D-128): «pipes: » on COM2. */
void gen_status_undeclared(uint32_t label, uint32_t status)
{
    kal42_puts("pipes: estado no declarado etiqueta=");
    kal42_put_hex(label);
    kal42_puts(" estado=");
    kal42_put_dec(status);
    kal42_puts("\n");
}
#endif

static const struct srv_service servicios[] = {
    { 9, gen_io_demux },
    { 10, gen_objref_demux },
    { 16, gen_xfer_demux },
    { 13, gen_proclife_demux },
    { 20, gen_interrupt_demux },
};

int main(void)
{
    marks_init(&marcas, marcas_mem, GEN_MAX_TASKS, GEN_MAX_THREADS);
    pipes_init(&pipes, tabla_pipes, GEN_PIPES_MAX, refs, PIPES_REFS, ops, GEN_DEFERRED_SLOTS_PIPES, espacio,
               bloque_usado, PIPES_BLOQUES, &fn, &marcas);
    srv_defer_init(GEN_DEFERRED_SLOTS_PIPES);
    gen_task_ready();
    srv_loop(servicios, sizeof servicios / sizeof servicios[0]);
}
