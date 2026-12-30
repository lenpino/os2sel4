/*
 * files server (Spec S12, R2; Spec H7, R1; D-140, D-254 to D-256, D-280 to
 * D-283, D-289): neutral, without the headers of the OS/2 personality (A1).
 * Two volumes: ram (files in RAM) and bootfs (the CPIO that the root task maps
 * read-only here too, D-280, 1). A single thread. Since Spec SR (R2; D-358) each
 * volume has a turn: a request runs only with the turn of its volume, on the stack of
 * that turn, and waits there for the blocks of the disk while the requests of the other
 * volumes go on (lib/requests, lib/turns). A chunk of a write or a read is done whole
 * before the next request of its volume. The decisions on volumes, paths,
 * sharing, holds, space and positions are in lib/files/ (pure, tested in the
 * host); this file only adapts the generated demultiplexers to it.
 *
 * Every handler that may reach a PFS begins with one of the functions of «Turns»
 * below. On arrival it finds the volume and the handler returns, and with the turn the
 * handler runs. A request without a volume, by an invalid path or handle, runs on
 * arrival: the LFS refuses it before it calls any PFS.
 *
 * Open (D-256): objects calls objref.open with a handle it has reserved; the
 * open parameters are interpreted here. There is no objref.add for files.
 * The window of a caller comes from the badge (D-222); its slot is the TID of
 * the badge, the key of the reservation of D-255 (3).
 *
 * With OS2_FILES_VOLCADO (test image h6bk only; Spec H6b, R7), when a handle
 * opened for writing on a file of ram whose name starts with «VIOKBD» is closed,
 * the whole file goes to COM2 between «files: volcado inicio nombre=<n>
 * bytes=<tam>» and «files: volcado fin nombre=<n> bytes=<emitted>». It
 * replaces the native process of the spec: only the os2 server creates
 * processes in that image, and an OS/2 process does not write on COM2. Pure
 * instrumentation: replies, states and order do not change.
 *
 * With OS2_FILES_H9A (test image h9a only; Spec H9, «H9a», R3), files runs
 * the integrated test of test/h9a/h9a.c over the ATA PIO backend before it
 * mounts its volumes. The volumes, the replies and the protocols do not
 * change.
 *
 * With OS2_FILES_DISCO (images h9b and h9bn; Spec H9, «H9b», R3), files also
 * mounts the FAT16 volume of the disk as «disk» (disco.c), after ram and
 * bootfs; a refusal leaves it without disk, with its reason on COM2. After
 * every request of disk, a failure of the device goes to COM2
 * with its record (D-332, 3). With OS2_FILES_MEDIDA (h9bn and h9cm only; D-324;
 * Spec SC, section 6), the cycles of objref.open, io.read, io.write and
 * files.list of /disk are recorded and written when the process ends.
 */

#include <sel4/sel4.h>

#include "bootfs.h"
#include "files.h"
#include "gen_cspace.h"
#include "gen_files_demux.h"
#include "gen_io_demux.h"
#include "gen_objref_demux.h"
#include "gen_proclife_demux.h"
#include "gen_task_client.h"
#include "gen_xfer_demux.h"
#include "kal42_boot.h"
#include "ram.h"
#include "requests.h"
#include "srvloop.h"

#ifdef OS2_FILES_H9A
#include "h9a.h"
#endif
#ifdef OS2_FILES_DISCO
#include "disco.h"
#endif
#ifdef OS2_FILES_MEDIDA
#include "clock.h"
#endif
#ifdef OS2_FILES_SELLOS
#include "sellos.h"
#endif

/*
 * OS2_FILES_SOLO_BOOTFS (Spec H10, H10a; D-343, 4): the images whose files
 * server is only the source of the modules of the loader mount the volume
 * bootfs alone, without ram (and without its data).
 */
#ifndef OS2_FILES_SOLO_BOOTFS
static uint8_t datos[FILES_BLOQUES(GEN_FILES_SPACE) * (uint64_t)FILES_BLOQUE];
static uint32_t sig[FILES_BLOQUES(GEN_FILES_SPACE)];
#endif
static uint32_t vigente[GEN_MAX_TASKS];
static struct files_reserva reserva[GEN_MAX_TASKS * GEN_MAX_THREADS];
static struct files_fs fs;
#ifndef OS2_FILES_SOLO_BOOTFS
static struct files_ram ram;
#endif
static struct files_bootfs bootfs;
static uint32_t vol_ram;

/* One turn for each volume, with the index of the volume. */
_Static_assert(FILES_MAX_VOLUMENES <= GEN_REQUEST_STACKS_FILES, "a stack for each volume");
static struct requests rq;
static struct requests_running running[FILES_MAX_VOLUMENES];
static struct turns_turn turns[FILES_MAX_VOLUMENES];
static struct turns_link steps[FILES_MAX_VOLUMENES * GEN_MAX_TASKS];

static int es_objects(const struct gen_caller *c)
{
    return c->kind == GEN_KIND_SERVER && c->tid == 0 && c->pid == GEN_SERVER_OBJECTS;
}

static void end_done(void *ctx, uint32_t pid, uint32_t kind);

/* An OS/2 thread or a native process; a server has no handles here. */
static int es_proceso(const struct gen_caller *c)
{
    return c->kind == GEN_KIND_OS2 || c->kind == GEN_KIND_NATIVE;
}

/* The personality, which has the holds of its processes (Spec SG, R4). */
static int es_personalidad(const struct gen_caller *c)
{
    return c->kind == GEN_KIND_SERVER && c->pid == GEN_SERVER_PERSONALITY;
}

/* The process that asks for something of its own; a path that a server asks for is of none. */
static uint32_t process_of(const struct gen_caller *c)
{
    return es_proceso(c) ? c->pid : REQUESTS_NO_PID;
}

/* --- Turns (Spec SR, 3.1 and 3.6) --------------------------------------------------------- */

/* The ends of a process, for step(). */
enum end_kind { END_CLOSE, END_EXIT };

/* On arrival, 1 if the request goes to the turn of the volume of the path: the handler returns. pid is the
 * process it is for, or REQUESTS_NO_PID. */
static int to_path(const uint8_t *name, uint32_t name_len, uint32_t pid)
{
    uint32_t vol = 0;

    if (!requests_arriving(&rq) || files_volume_of_path(&fs, (const char *)name, name_len, &vol) != OS_OK)
        return 0;
    requests_need_turn(&rq, vol, pid, 0);
    return 1;
}

/* The same with a hold of proc. */
static int to_hold(os_procid_t proc, uint32_t hold)
{
    uint32_t vol = 0;

    if (!requests_arriving(&rq) || files_volume_of_hold(&fs, proc, hold, &vol) != OS_OK)
        return 0;
    requests_need_turn(&rq, vol, os_procid_index(proc), 0);
    return 1;
}

/* The same with the reference (proc, h), whatever its rights. */
static int to_reference(os_procid_t proc, os_handle_t h)
{
    uint32_t vol = 0;

    if (!requests_arriving(&rq) || files_volume_of_index(&fs, proc, h, &vol) != OS_OK)
        return 0;
    requests_need_turn(&rq, vol, os_procid_index(proc), 0);
    return 1;
}

/*
 * The same with a handle of the caller. The reference, the operation and the right are
 * checked on arrival and, with the turn, again: 1 and OS_INVALID_HANDLE in *st if the
 * handle is now of another process with the same index, so the request never acts on a
 * file that is not the one it named.
 */
static int to_handle(const struct gen_caller *caller, os_handle_t h, uint32_t right, enum os_status *st)
{
    os_procid_t proc = os_procid(0);
    uint32_t vol = 0;

    *st = OS_OK;
    if (!requests_arriving(&rq) && !requests_was_in_line(&rq))
        return 0;   /* nobody ran since the check on arrival */
    if (files_volume_of_handle(&fs, caller->pid, h, right, &vol, &proc) != OS_OK)
        return 0;   /* the LFS gives the same status */
    if (requests_arriving(&rq)) {
        requests_need_turn(&rq, vol, caller->pid, os_procid_v(proc));
        return 1;
    }
    if (vol == requests_turn(&rq) && os_procid_v(proc) == requests_kept(&rq))
        return 0;
    *st = OS_INVALID_HANDLE;
    return 1;
}

#ifdef OS2_FILES_VOLCADO
/* --- The dump of the probe output (Spec H6b, R7) --------------------------------------- */

/* The names of ram have no «\\» (Spec H7, R1); the line keeps it, as h6bk_comprobar.py expects. */
static const char VOLCADO_PREFIJO[] = "VIOKBD";

static int volcable(const struct files_archivo *a)
{
    uint32_t i;

    for (i = 0; VOLCADO_PREFIJO[i]; i++) {
        char c = i < a->largo ? a->nombre[i] : 0;

        if ((c >= 'a' && c <= 'z' ? (char)(c - 'a' + 'A') : c) != VOLCADO_PREFIJO[i])
            return 0;
    }
    return 1;
}

static void volcar_nombre(const struct files_archivo *a)
{
    uint32_t i;

    seL4_DebugPutChar('\\');
    for (i = 0; i < a->largo; i++)
        seL4_DebugPutChar(a->nombre[i]);
}

static void volcar(const struct files_archivo *a)
{
    uint32_t b = a->primero;
    uint64_t hecho = 0;

    kal42_puts("files: volcado inicio nombre=");
    volcar_nombre(a);
    kal42_puts(" bytes=");
    kal42_put_dec(a->tam);
    kal42_puts("\n");
    while (hecho < a->tam && b != FILES_NADA) {
        const uint8_t *p = ram.datos + (uint64_t)b * FILES_BLOQUE;
        uint64_t i, n = a->tam - hecho < FILES_BLOQUE ? a->tam - hecho : FILES_BLOQUE;

        for (i = 0; i < n; i++)
            seL4_DebugPutChar((char)p[i]);
        hecho += n;
        b = ram.sig[b];
    }
    kal42_puts("\nfiles: volcado fin nombre=");
    volcar_nombre(a);
    kal42_puts(" bytes=");
    kal42_put_dec(hecho);
    kal42_puts("\n");
}

/* Before closing: the files of proc (only handle h unless todos) open for writing and volcables. */
static void volcar_al_cerrar(os_procid_t proc, int todos, os_handle_t h)
{
    uint32_t i;

    for (i = 0; i < FILES_MAX_ABIERTOS; i++) {
        const struct objref_ent *e = &fs.ent[i];
        const struct files_abierto *ab;
        const struct files_archivo *a;

        if (!e->usada || os_procid_v(e->proc) != os_procid_v(proc) || (!todos && os_handle_v(e->h) != os_handle_v(h)) ||
            os_objid_v(e->obj) >= FILES_MAX_ABIERTOS)
            continue;
        ab = &fs.ab[os_objid_v(e->obj)];
        if (!ab->usado || ab->vol != vol_ram || !(ab->acceso & GEN_OBJREF_MODE_WRITE))
            continue;
        a = files_ram_archivo(&ram, ab->id);
        if (a != 0 && volcable(a))
            volcar(a);
    }
}

#define VOLCAR(proc, todos, h) volcar_al_cerrar((proc), (todos), (h))
#else
#define VOLCAR(proc, todos, h) ((void)0)
#endif

/* --- objref (objects only) --------------------------------------------------------- */

enum os_status kal42_ipc_objref_open(const struct gen_caller *caller, os_procid_t proc, os_handle_t h,
                                     uint32_t disposition, uint32_t mode, os_size_t cbfile, uint32_t refuse_attrs,
                                     const uint8_t *name, uint32_t name_len, os_objid_t *obj, uint32_t *rights,
                                     uint32_t *action)
{
    enum os_status st;
#ifdef OS2_FILES_MEDIDA
    uint64_t t = clock_arch_counter();
#endif

    if (!es_objects(caller))
        return OS_ACCESS_DENIED;
    if (to_path(name, name_len, os_procid_index(proc)))
        return OS_OK;
    st = files_abrir(&fs, proc, h, (const char *)name, name_len, disposition, mode, os_size_v(cbfile),
                     refuse_attrs, obj, rights, action);
#ifdef OS2_FILES_MEDIDA
    if (files_disco_ruta(name, name_len))
        files_disco_medir(MEDIDA_OPEN, clock_arch_counter() - t);
#endif
    return st;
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

/* --- files (the protocol of idl/core/files.toml; hold, release, exists and read for the personality only) - */

/* files.hold (D-289): the EXE and the DLLs of a process; since Spec SG, R4, also a directory. */
enum os_status kal42_ipc_files_hold(const struct gen_caller *caller, os_procid_t proc, uint32_t mode,
                                    const uint8_t *name, uint32_t name_len, uint32_t *hold, uint64_t *file,
                                    uint64_t *size)
{
    enum os_status st;

    (void)caller;
    if (to_path(name, name_len, os_procid_index(proc)))
        return OS_OK;
    st = files_retener(&fs, proc, (const char *)name, name_len, mode, hold, file, size);
    return st;
}

/* files.release (Spec SG, R4): before the end of the process. */
enum os_status kal42_ipc_files_release(const struct gen_caller *caller, os_procid_t proc, uint32_t hold)
{
    (void)caller;
    if (to_hold(proc, hold))
        return OS_OK;
    return files_release(&fs, proc, hold);
}

/*
 * files.read (Spec H10, H10a; D-343, 1 and 2): one chunk of the file of a
 * hold of proc, from offset. The caller is the personality (callers in the
 * IDL), which reads in the message.
 */
enum os_status kal42_ipc_files_read(const struct gen_caller *caller, os_procid_t proc, uint32_t hold,
                                    uint64_t offset, uint8_t *buf, uint32_t buf_cap, os_size_t *n)
{
    uint64_t m = 0;
    enum os_status st;

    (void)caller;
    if (to_hold(proc, hold))
        return OS_OK;
    st = files_leer_retenido(&fs, proc, hold, offset, buf, buf_cap, &m);
    *n = os_size(m);
    return st;
}

/* files.exists (Spec H7, R2; D-291, 3): only the personality (callers in the IDL, D-201). */
enum os_status kal42_ipc_files_exists(const struct gen_caller *caller, const uint8_t *name, uint32_t name_len,
                                      uint32_t *dir)
{
    enum os_status st;

    if (to_path(name, name_len, process_of(caller)))
        return OS_OK;
    st = files_existe(&fs, (const char *)name, name_len, dir);
    return st;
}

/*
 * files.list (Spec H10, H10b; D-344, 4): one entry of a directory from the
 * cursor of the caller. The identities the call took are released before the
 * reply (D-344, 8). Callers: the personality and native clients
 * (idl/core/files.toml). Since Spec SG (R4), the directory of the search hold of
 * proc if hold is not 0, for the personality only: a native client that names
 * the hold of another process gets nothing.
 */
enum os_status kal42_ipc_files_list(const struct gen_caller *caller, os_procid_t proc, uint32_t hold, uint32_t cursor,
                                    const uint8_t *name, uint32_t name_len, uint32_t *next, uint32_t *end,
                                    uint32_t *attr, uint64_t *size, uint64_t *allocated, uint32_t *valid,
                                    uint64_t *written, uint8_t *entry, uint32_t entry_cap, uint32_t *entry_len)
{
    struct files_entry e;
    enum os_status st;
    uint32_t i;
#ifdef OS2_FILES_MEDIDA
    uint64_t t;
#endif

    *next = cursor;
    *end = 1;
    *attr = 0;
    *size = 0;
    *allocated = 0;
    *valid = 0;
    *written = 0;
    *entry_len = 0;
    if (hold != 0 && !es_personalidad(caller))
        return OS_ACCESS_DENIED;
    if (hold != 0 ? to_hold(proc, hold) : to_path(name, name_len, process_of(caller)))
        return OS_OK;
#ifdef OS2_FILES_MEDIDA
    t = clock_arch_counter();
#endif
    st = hold != 0 ? files_list_hold(&fs, proc, hold, next, &e, end)
                   : files_list(&fs, (const char *)name, name_len, next, &e, end);
#ifdef OS2_FILES_MEDIDA
    if (hold != 0 ? files_disco_hold(&fs, hold) : files_disco_ruta(name, name_len))
        files_disco_medir(MEDIDA_LIST, clock_arch_counter() - t);
#endif
    if (st != OS_OK || *end)
        return st;
    if (e.name_len > entry_cap)
        return OS_INTERNAL;   /* not reached: the IDL gives FILES_ENTRY_NAME_MAX bytes */
    *attr = e.attr;
    *size = e.size;
    *allocated = e.allocated;
    *valid = e.valid;
    *written = e.written;
    for (i = 0; i < e.name_len; i++)
        entry[i] = (uint8_t)e.name[i];
    *entry_len = e.name_len;
    return OS_OK;
}

/* Spec SG, R2 (D-352): the removal and the metadata by path. Callers: the personality and native clients. */
enum os_status kal42_ipc_files_remove(const struct gen_caller *caller, const uint8_t *name, uint32_t name_len)
{
    enum os_status st;

    if (to_path(name, name_len, process_of(caller)))
        return OS_OK;
    st = files_remove(&fs, (const char *)name, name_len);
    return st;
}

/* Spec SG, R4: the directories. */
enum os_status kal42_ipc_files_make_dir(const struct gen_caller *caller, const uint8_t *name, uint32_t name_len)
{
    enum os_status st;

    if (to_path(name, name_len, process_of(caller)))
        return OS_OK;
    st = files_make_dir(&fs, (const char *)name, name_len);
    return st;
}

enum os_status kal42_ipc_files_remove_dir(const struct gen_caller *caller, const uint8_t *name, uint32_t name_len)
{
    enum os_status st;

    if (to_path(name, name_len, process_of(caller)))
        return OS_OK;
    st = files_remove_dir(&fs, (const char *)name, name_len);
    return st;
}

/* Spec SG, R3 and R4: the rename inside a directory. */
enum os_status kal42_ipc_files_rename(const struct gen_caller *caller, const uint8_t *from, uint32_t from_len,
                                      const uint8_t *to, uint32_t to_len)
{
    enum os_status st;
    uint32_t vol = 0;
    int root = 0;

    if (to_path(from, from_len, process_of(caller)))
        return OS_OK;
    if (requests_arriving(&rq) || files_volume_of_path(&fs, (const char *)to, to_len, &vol) != OS_OK)
        return files_rename(&fs, (const char *)from, from_len, (const char *)to, to_len);
    if (requests_stage(&rq) != 0)
        return files_rename_target(&fs, (const char *)to, to_len, (int)requests_kept(&rq));
    if (vol == requests_turn(&rq))
        return files_rename(&fs, (const char *)from, from_len, (const char *)to, to_len);
    /* Two volumes (Spec SR, 3.1): each path in the turn of its own, the source first. */
    st = files_rename_source(&fs, (const char *)from, from_len, &root);
    if (st == OS_OK)
        requests_next_turn(&rq, vol, 1, (uint64_t)root);
    return st;
}

/* The outputs of files.stat and io.stat; with a failure they are 0. */
static enum os_status stat_out(enum os_status st, const struct files_stat *s, uint32_t *attr, uint32_t *valid,
                               uint64_t *size, uint64_t *allocated, uint64_t *created, uint64_t *accessed,
                               uint64_t *written)
{
    int ok = st == OS_OK;

    *attr = ok ? s->attr : 0;
    *valid = ok ? s->valid : 0;
    *size = ok ? s->size : 0;
    *allocated = ok ? s->allocated : 0;
    *created = ok ? s->created : 0;
    *accessed = ok ? s->accessed : 0;
    *written = ok ? s->written : 0;
    return st;
}

enum os_status kal42_ipc_files_stat(const struct gen_caller *caller, const uint8_t *name, uint32_t name_len,
                                    uint32_t *attr, uint32_t *valid, uint64_t *size, uint64_t *allocated,
                                    uint64_t *created, uint64_t *accessed, uint64_t *written)
{
    struct files_stat s;
    enum os_status st;

    if (to_path(name, name_len, process_of(caller)))
        return OS_OK;
    st = files_stat(&fs, (const char *)name, name_len, &s);
    return stat_out(st, &s, attr, valid, size, allocated, created, accessed, written);
}

/* The change that files.set_stat and io.set_stat ask for (Spec SG, R3). */
static struct files_stat change(uint32_t attr, uint64_t created, uint64_t accessed, uint64_t written)
{
    struct files_stat s = { .attr = attr, .created = created, .accessed = accessed, .written = written };

    return s;
}

enum os_status kal42_ipc_files_set_stat(const struct gen_caller *caller, uint32_t mode, uint32_t mask, uint32_t attr,
                                        uint64_t created, uint64_t accessed, uint64_t written, const uint8_t *name,
                                        uint32_t name_len)
{
    const struct files_stat s = change(attr, created, accessed, written);
    enum os_status st;

    if (to_path(name, name_len, process_of(caller)))
        return OS_OK;
    st = files_set_stat(&fs, (const char *)name, name_len, mode, mask, &s);
    return st;
}

/* Spec H7, R3 (D-287): one more reference to an open object, for dup and inherit. */
enum os_status kal42_ipc_objref_add(const struct gen_caller *caller, os_procid_t proc, os_handle_t h, os_objid_t obj,
                                    uint32_t rights)
{
    if (!es_objects(caller))
        return OS_ACCESS_DENIED;
    /* It only counts, and needs no turn, unless it replaces a reference: that one closes. */
    if (to_reference(proc, h))
        return OS_OK;
    return files_agregar(&fs, proc, h, obj, rights);
}

enum os_status kal42_ipc_objref_drop(const struct gen_caller *caller, os_procid_t proc, os_handle_t h)
{
    if (es_objects(caller) && !to_reference(proc, h)) {
        VOLCAR(proc, 0, h);
        files_cerrar(&fs, proc, h);
    }
    return OS_OK;
}

/*
 * The end of proc, or of its handles (Spec SR, section 5): one step in each volume
 * where it has something or runs a request. Its requests in line never run.
 */
static uint64_t ending[GEN_MAX_TASKS];   /* the process that ends in each index */

static enum os_status end_process(os_procid_t proc, enum end_kind kind)
{
    uint32_t pid = os_procid_index(proc), n;

    if (pid >= GEN_MAX_TASKS)
        return OS_OK;   /* no process has it */
    n = requests_end(&rq, pid, files_volumes_of_process(&fs, proc, kind == END_EXIT), kind);
    if (n == TURNS_OWNER_BUSY)
        strand_fatal("two ends of a process at the same time");   /* proc asks for one after the other */
    ending[pid] = os_procid_v(proc);
    if (n == 0 && kind == END_EXIT)
        end_done(0, pid, kind);
    return OS_OK;
}

enum os_status kal42_ipc_objref_drop_all(const struct gen_caller *caller, os_procid_t proc)
{
    if (es_objects(caller))
        return end_process(proc, END_CLOSE);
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
    if (to_handle(caller, h, OBJREF_WRITE, &st))
        return st;
#ifdef OS2_FILES_MEDIDA
    {
        int de_disco = files_disco_handle(&fs, caller->pid, h);
        uint64_t t = clock_arch_counter();

        st = files_escribir(&fs, caller->pid, caller->tid, h, buf, buf_len, os_size_v(total), os_size_v(chunk_off), &n);
        if (de_disco)
            files_disco_medir(MEDIDA_WRITE, clock_arch_counter() - t);
    }
#else
    st = files_escribir(&fs, caller->pid, caller->tid, h, buf, buf_len, os_size_v(total), os_size_v(chunk_off), &n);
#endif
    *written = os_size(n);
    return st;
}

enum os_status kal42_ipc_io_read(const struct gen_caller *caller, os_handle_t h, os_size_t total, os_size_t chunk_off,
                                 uint8_t *buf, uint32_t buf_cap, os_size_t *n)
{
    uint64_t m = 0;
    enum os_status st;

    (void)total;       /* Spec H7, R4 (D-296, 2): every chunk is answered on its own */
    (void)chunk_off;
    if (!es_proceso(caller))
        return OS_INVALID_HANDLE;
    if (to_handle(caller, h, OBJREF_READ, &st))
        return st;
#ifdef OS2_FILES_MEDIDA
    {
        int de_disco = files_disco_handle(&fs, caller->pid, h);
        uint64_t t = clock_arch_counter();

        st = files_leer(&fs, caller->pid, h, buf, buf_cap, &m);
        if (de_disco)
            files_disco_medir(MEDIDA_READ, clock_arch_counter() - t);
    }
#else
    st = files_leer(&fs, caller->pid, h, buf, buf_cap, &m);
#endif
    *n = os_size(m);
    return st;
}

enum os_status kal42_ipc_io_flush(const struct gen_caller *caller, os_handle_t h)
{
    enum os_status st;

    if (!es_proceso(caller))
        return OS_INVALID_HANDLE;
    /* It reaches no PFS, and takes its turn to answer after the writes that arrived before. */
    return to_handle(caller, h, OBJREF_WRITE, &st) ? st : files_vaciar(&fs, caller->pid, h);
}

enum os_status kal42_ipc_io_seek(const struct gen_caller *caller, os_handle_t h, os_offset_t off, uint32_t whence,
                                 os_offset_t *pos)
{
    int64_t p = 0;
    enum os_status st;

    if (!es_proceso(caller))
        return OS_INVALID_HANDLE;
    if (to_handle(caller, h, OBJREF_SEEK, &st))
        return st;
    st = files_mover(&fs, caller->pid, h, os_offset_v(off), whence, &p);
    *pos = os_offset(p);
    return st;
}

enum os_status kal42_ipc_io_query(const struct gen_caller *caller, os_handle_t h, uint32_t *class, uint32_t *flags)
{
    return es_proceso(caller) ? files_consultar(&fs, caller->pid, h, class, flags) : OS_INVALID_HANDLE;
}

enum os_status kal42_ipc_io_stat(const struct gen_caller *caller, os_handle_t h, uint32_t *attr, uint32_t *valid,
                                 uint64_t *size, uint64_t *allocated, uint64_t *created, uint64_t *accessed,
                                 uint64_t *written)
{
    struct files_stat s;
    enum os_status st = OS_INVALID_HANDLE;

    if (es_proceso(caller) && !to_handle(caller, h, OBJREF_QUERY, &st))
        st = files_stat_handle(&fs, caller->pid, h, &s);
    else if (st == OS_OK)
        return st;   /* on arrival */
    return stat_out(st, &s, attr, valid, size, allocated, created, accessed, written);
}

enum os_status kal42_ipc_io_set_stat(const struct gen_caller *caller, os_handle_t h, uint32_t mask, uint32_t attr,
                                     uint64_t created, uint64_t accessed, uint64_t written)
{
    const struct files_stat s = change(attr, created, accessed, written);
    enum os_status st;

    if (!es_proceso(caller))
        return OS_INVALID_HANDLE;
    return to_handle(caller, h, OBJREF_WRITE, &st) ? st : files_set_stat_handle(&fs, caller->pid, h, mask, &s);
}

/* --- xfer and proclife (D-223, D-255, 3) ----------------------------------------------- */

/* The request of the slot in line never runs, and the one that runs goes on to its end:
 * the answer to the drain waits for it (Spec SR, section 5). Then the reservation of the
 * slot goes back; not before, because a write that runs is using it. */
enum os_status kal42_ipc_xfer_drain(const struct gen_caller *caller, os_procid_t proc, uint32_t slot)
{
    (void)caller;
    if (!requests_drain(&rq, os_procid_index(proc), slot))
        files_drenar(&fs, os_procid_index(proc), slot);
    return OS_OK;
}

/* Closes what is left of the process and frees its reservations and its holds (D-289, 3); idempotent. */
enum os_status kal42_ipc_proclife_exit(const struct gen_caller *caller, os_procid_t proc)
{
    (void)caller;
    return end_process(proc, END_EXIT);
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
    { 19, gen_files_demux },
};

/* --- What lib/requests asks of this server ---------------------------------------------- */

static int dispatch(void *ctx, const struct gen_caller *caller, const struct gen_msg *req, struct gen_msg *rep)
{
    (void)ctx;
    return srv_dispatch(servicios, sizeof servicios / sizeof servicios[0], caller, req, rep);
}

static void step(void *ctx, uint32_t turn, uint32_t pid, uint32_t kind)
{
    os_procid_t proc = os_procid(ending[pid]);

    (void)ctx;
    if (turn == vol_ram)
        VOLCAR(proc, 1, os_handle(0));
    if (kind == END_EXIT)
        files_end_process_in(&fs, proc, turn);
    else
        files_close_process_in(&fs, proc, turn);
}

static void end_done(void *ctx, uint32_t pid, uint32_t kind)
{
    (void)ctx;
    if (kind != END_EXIT)
        return;
    files_free_ended(&fs, os_procid(ending[pid]));
#ifdef OS2_FILES_MEDIDA
    files_disco_medidas();
#endif
}

static void drained(void *ctx, uint32_t pid, uint32_t tid)
{
    (void)ctx;
    files_drenar(&fs, pid, tid);
}

static void notice(void *ctx, uint64_t bits)
{
    (void)ctx;
    srv_deliver_notice(bits);
}

#ifdef OS2_FILES_SELLOS
int files_arriving(void)
{
    return requests_arriving(&rq);
}

int files_goes_to_turn(void)
{
    return requests_arriving(&rq) && rq.route == REQUESTS_TURN;
}
#endif

void strand_fatal(const char *reason)
{
    kal42_puts("files: ");
    kal42_puts(reason);
    kal42_puts("\n");
    kal42_halt();
}

#ifdef OS2_FILES_DISCO
/* A failure of the device reaches COM2 with the request that met it (D-332, 3). */
static void after(void *ctx, uint32_t turn)
{
    (void)ctx;
    files_disco_fallas(turn);
}

/* The waits for a block of disk (lib/bloques/submit.h): on the stack of the turn; the mount, on the main one,
 * waits for nothing. */
static uint64_t block_expect(void *ctx)
{
    (void)ctx;
    return strand_current() == 0 ? 0 : turns_expect(&rq.turns);
}

static void block_ready(void *ctx, uint64_t id)
{
    (void)ctx;
    (void)turns_complete(&rq.turns, id);
}

static void block_wait(void *ctx, uint64_t id)
{
    (void)ctx;
    if (id == 0)
        strand_fatal("wait for a block on the main stack");
    requests_wait(&rq, id);
}

static const struct blq_waiter waiter = { .expect = block_expect, .ready = block_ready, .wait = block_wait };
#endif

/*
 * After how many steps in a row of ends of processes an ordinary request goes (Spec SR,
 * 3.1). The end of a process has two steps in a volume, drop_all and exit, so 4 is two
 * whole ends. The figures are in the report of R2.
 */
#define FIRST_LIMIT 4u

static void prepare(uint8_t *stacks)
{
    static const struct requests_ops ops = {
        .dispatch = dispatch,
#ifdef OS2_FILES_DISCO
        .after = after,
#endif
        .step = step, .end_done = end_done, .drained = drained, .notice = notice,
        .receive = srv_receive, .answer = srv_answer,
    };
    const struct requests_config c = {
        .ops = &ops, .n_turns = FILES_MAX_VOLUMENES, .first_limit = FIRST_LIMIT, .turns = turns, .running = running,
        .steps = steps, .stacks = stacks, .stack_size = GEN_REQUEST_STACK_BYTES_FILES,
        .stack_stride = GEN_REQUEST_STACK_STRIDE,
    };

    srv_defer_init(GEN_DEFERRED_SLOTS_FILES);
    requests_init(&rq, &c);
}

/* The volumes of D-288: ram (C: in the facade) and bootfs (D:), read-only. */
static void montar(void)
{
    const struct kal42_boot *b = kal42_boot();
    struct files_pfs pfs;
    uint32_t v;

#ifdef OS2_FILES_SOLO_BOOTFS
    vol_ram = 0xFFFFFFFFu;   /* no volume is ram */
#else
    files_ram_init(&ram, GEN_FILES_SPACE, datos, sig);
    files_ram_pfs(&ram, &pfs);
    if (files_montar(&fs, "ram", 3, &pfs, &vol_ram) != OS_OK)
        kal42_puts("files: no se pudo montar ram\n");
#endif
    files_bootfs_init(&bootfs, (const uint8_t *)b->bootfs_base, b->bootfs_size);
    files_bootfs_pfs(&bootfs, &pfs);
    if (files_montar(&fs, "bootfs", 6, &pfs, &v) != OS_OK)
        kal42_puts("files: no se pudo montar bootfs\n");
}

int main(void)
{
    files_init(&fs, vigente, reserva, GEN_MAX_TASKS, GEN_MAX_THREADS);
    prepare((uint8_t *)GEN_REQUEST_STACKS);
#ifdef OS2_FILES_H9A
    h9a_disco();
#endif
    montar();
#ifdef OS2_FILES_DISCO
    files_disco_montar(&fs, &waiter);
#endif
    gen_task_ready();
    for (;;)
        requests_once(&rq);
}
