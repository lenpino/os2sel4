/*
 * files server (Spec S12, R2; D-140, D-254 to D-256): files in RAM, neutral,
 * without the headers of the OS/2 personality (A1). A single thread, every
 * request answered synchronously and none deferred (D-255, 4): a chunk of a
 * write or a read is done whole before the next message. The decisions on
 * sharing, space and positions are in lib/files/ (pure, tested in the host);
 * this file only adapts the generated demultiplexers to it.
 *
 * Open (D-256): objects calls objref.open with a handle it has reserved; the
 * open parameters are interpreted here. There is no objref.add for files.
 * The window of a caller comes from the badge (D-222); its slot is the TID of
 * the badge, the key of the reservation of D-255 (3).
 */

#include <sel4/sel4.h>

#include "files.h"
#include "gen_cspace.h"
#include "gen_io_demux.h"
#include "gen_objref_demux.h"
#include "gen_proclife_demux.h"
#include "gen_task_client.h"
#include "gen_xfer_demux.h"
#include "kal42_boot.h"
#include "srvloop.h"

static uint8_t datos[FILES_BLOQUES(GEN_FILES_SPACE) * (uint64_t)FILES_BLOQUE];
static uint32_t sig[FILES_BLOQUES(GEN_FILES_SPACE)];
static uint32_t vigente[GEN_MAX_TASKS];
static uint64_t reserva[GEN_MAX_TASKS * GEN_MAX_THREADS];
static struct files_fs fs;

static int es_objects(const struct gen_caller *c)
{
    return c->kind == GEN_KIND_SERVER && c->tid == 0 && c->pid == GEN_SERVER_OBJECTS;
}

/* An OS/2 thread or a native process; a server has no handles here. */
static int es_proceso(const struct gen_caller *c)
{
    return c->kind == GEN_KIND_OS2 || c->kind == GEN_KIND_NATIVE;
}

/* --- objref (objects only) --------------------------------------------------------- */

enum os_status kal42_ipc_objref_open(const struct gen_caller *caller, os_procid_t proc, os_handle_t h, uint32_t flags,
                                     uint32_t mode, os_size_t cbfile, const uint8_t *name, uint32_t name_len,
                                     os_objid_t *obj, uint32_t *rights, uint32_t *action)
{
    if (!es_objects(caller))
        return OS_ACCESS_DENIED;
    return files_abrir(&fs, proc, h, (const char *)name, name_len, flags, mode, os_size_v(cbfile), obj, rights,
                       action);
}

/* There is no object to register without an open (D-256). */
enum os_status kal42_ipc_objref_add(const struct gen_caller *caller, os_procid_t proc, os_handle_t h, os_objid_t obj,
                                    uint32_t rights)
{
    (void)proc;
    (void)h;
    (void)obj;
    (void)rights;
    return es_objects(caller) ? OS_NOT_FOUND : OS_ACCESS_DENIED;
}

enum os_status kal42_ipc_objref_drop(const struct gen_caller *caller, os_procid_t proc, os_handle_t h)
{
    if (es_objects(caller))
        files_cerrar(&fs, proc, h);
    return OS_OK;
}

enum os_status kal42_ipc_objref_drop_all(const struct gen_caller *caller, os_procid_t proc)
{
    if (es_objects(caller))
        files_cerrar_proceso(&fs, proc);
    return OS_OK;
}

/* --- io ------------------------------------------------------------------------------ */

enum os_status kal42_ipc_io_write(const struct gen_caller *caller, os_handle_t h, const uint8_t *buf, uint32_t buf_len,
                                  os_size_t total, os_size_t chunk_off, os_size_t *written)
{
    uint64_t n = 0;
    enum os_status st;

    if (!es_proceso(caller))
        return OS_INVALID_HANDLE;
    st = files_escribir(&fs, caller->pid, caller->tid, h, buf, buf_len, os_size_v(total), os_size_v(chunk_off), &n);
    *written = os_size(n);
    return st;
}

enum os_status kal42_ipc_io_read(const struct gen_caller *caller, os_handle_t h, uint8_t *buf, uint32_t buf_cap,
                                 os_size_t *n)
{
    uint64_t m = 0;
    enum os_status st;

    if (!es_proceso(caller))
        return OS_INVALID_HANDLE;
    st = files_leer(&fs, caller->pid, h, buf, buf_cap, &m);
    *n = os_size(m);
    return st;
}

enum os_status kal42_ipc_io_flush(const struct gen_caller *caller, os_handle_t h)
{
    return es_proceso(caller) ? files_vaciar(&fs, caller->pid, h) : OS_INVALID_HANDLE;
}

enum os_status kal42_ipc_io_seek(const struct gen_caller *caller, os_handle_t h, os_offset_t off, uint32_t whence,
                                 os_offset_t *pos)
{
    int64_t p = 0;
    enum os_status st;

    if (!es_proceso(caller))
        return OS_INVALID_HANDLE;
    st = files_mover(&fs, caller->pid, h, os_offset_v(off), whence, &p);
    *pos = os_offset(p);
    return st;
}

enum os_status kal42_ipc_io_query(const struct gen_caller *caller, os_handle_t h, uint32_t *class, uint32_t *flags)
{
    return es_proceso(caller) ? files_consultar(&fs, caller->pid, h, class, flags) : OS_INVALID_HANDLE;
}

/* --- xfer and proclife (D-223, D-255, 3) ----------------------------------------------- */

/* A single-loop server: receiving the message is the drain; the reservation
 * of the slot goes back. */
enum os_status kal42_ipc_xfer_drain(const struct gen_caller *caller, os_procid_t proc, uint32_t slot)
{
    (void)caller;
    files_drenar(&fs, os_procid_index(proc), slot);
    return OS_OK;
}

/* Closes what is left of the process and frees its reservations; idempotent. */
enum os_status kal42_ipc_proclife_exit(const struct gen_caller *caller, os_procid_t proc)
{
    (void)caller;
    files_cerrar_proceso(&fs, proc);
    return OS_OK;
}

#ifdef GEN_CHECK_STATUS
/* An undeclared status is a test failure (D-128): «files: » on COM2. */
void gen_status_undeclared(uint32_t label, uint32_t status)
{
    kal42_puts("files: estado no declarado etiqueta=");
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
};

int main(void)
{
    files_init(&fs, GEN_FILES_SPACE, datos, sig, vigente, reserva, GEN_MAX_TASKS, GEN_MAX_THREADS);
    gen_task_ready();
    srv_loop(servicios, sizeof servicios / sizeof servicios[0]);
}
