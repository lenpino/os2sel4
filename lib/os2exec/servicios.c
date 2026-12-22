/*
 * Core services of lib/os2exec over seL4 (Spec S6b, R7). See servicios.h.
 */

#include "gen_cspace.h"
#include "gen_doscalls_const.h"
#include "gen_files_client.h"
#include "gen_objects_client.h"
#include "gen_proc_client.h"
#include "gen_task_client.h"
#include "gen_time_client.h"
#include "gen_vmctl_client.h"
#include "gen_xfer_client.h"
#include "kal42_boot.h"
#include "servicios.h"

#define OBJ_CONSOLA 1u      /* console object (Spec S8, «Consola») */
#define DER_READ 0x1u
#define DER_WRITE 0x2u
#define DER_QUERY 0x8u

/* Spec S9 (D-197): the personality creates its processes through proc, without parent. */
static enum os_status proc_create(void *ctx, uint32_t kind, const char *image, size_t len, os_procid_t *proc)
{
    (void)ctx;
    return gen_proc_create(kind, image, (uint32_t)len, os_procid(0), proc);
}

static enum os_status proc_terminate(void *ctx, os_procid_t proc, uint32_t reason, uint32_t code)
{
    (void)ctx;
    return gen_proc_terminate(proc, reason, code);
}

static enum os_status proc_query(void *ctx, os_procid_t proc, uint32_t *state)
{
    os_procid_t parent = os_procid(0);
    uint32_t reason = 0, code = 0;

    (void)ctx;
    return gen_proc_query(proc, state, &parent, &reason, &code);
}

static enum os_status task_create_thread(void *ctx, os_procid_t proc, uint32_t tid, uint32_t prio)
{
    (void)ctx;
    return gen_task_create_thread(proc, tid, prio);
}

static enum os_status task_start_thread(void *ctx, os_procid_t proc, uint32_t tid)
{
    (void)ctx;
    return gen_task_start_thread(proc, tid);
}

/* Spec S10, R9 (D-208). */
static enum os_status task_stop_thread(void *ctx, os_procid_t proc, uint32_t tid)
{
    (void)ctx;
    return gen_task_stop_thread(proc, tid);
}

static enum os_status epoch_clear(void *ctx, os_procid_t proc, uint32_t k)
{
    (void)ctx;
    return gen_vmctl_epoch_clear(proc, k);
}

/* D-252 (Spec S13, R3): the wait of a thread stopped for good, without an answer. */
static enum os_status time_drop(void *ctx, os_procid_t proc, uint32_t tid)
{
    (void)ctx;
    return gen_time_drop(proc, tid);
}

/* Spec S11 (D-221, D-223). */
static enum os_status window_create(void *ctx, os_procid_t proc, uint32_t k, uint32_t *creada)
{
    (void)ctx;
    return gen_vmctl_window_create(proc, k, creada);
}

static enum os_status window_destroy(void *ctx, os_procid_t proc, uint32_t k)
{
    (void)ctx;
    return gen_vmctl_window_destroy(proc, k);
}

/* xfer.drain in every server with window; the next step starts when all answered. */
static enum os_status xfer_drain(void *ctx, os_procid_t proc, uint32_t k)
{
    static const uint32_t servidores[GEN_WINDOW_N + 1] = GEN_WINDOW_SERVERS;
    static const uint32_t n = GEN_WINDOW_N;   /* a variable: -Wtype-limits with GEN_WINDOW_N = 0 */
    uint32_t i;
    enum os_status st;

    (void)ctx;
    for (i = 0; i < n; i++) {
        /* Not the personality itself (D-292, 1): no call to itself; its window is copied at once (D-292, 3). */
        if (servidores[i] == GEN_SERVER_PERSONALITY)
            continue;
        if ((st = gen_xfer_drain(servidores[i], proc, k)) != OS_OK)
            return st;
    }
    return OS_OK;
}

static enum os_status space_create(void *ctx, os_procid_t proc, uint32_t kind)
{
    (void)ctx;
    return gen_vmctl_space_create(proc, kind);
}

static enum os_status reserve(void *ctx, os_procid_t proc, uint64_t addr, uint64_t size, uint64_t align,
                              uint32_t prot, uint32_t flags)
{
    os_vaddr_t base = os_vaddr(0);

    (void)ctx;
    return gen_vmctl_reserve(proc, os_vaddr(addr), os_size(size), os_size(align), prot, flags, &base);
}

static enum os_status commit(void *ctx, os_procid_t proc, uint64_t addr, uint64_t size, uint32_t prot,
                             uint32_t flags)
{
    (void)ctx;
    return gen_vmctl_commit(proc, os_vaddr(addr), os_size(size), prot, flags);
}

static enum os_status release(void *ctx, os_procid_t proc, uint64_t addr, uint32_t flags)
{
    (void)ctx;
    return gen_vmctl_release(proc, os_vaddr(addr), flags);
}

static enum os_status load_map(void *ctx, os_procid_t proc, uint64_t addr, uint64_t size, uint8_t **win)
{
    os_size_t off = os_size(0);
    enum os_status st;

    (void)ctx;
    st = gen_vmctl_load_map(proc, os_vaddr(addr), os_size(size), &off);
    if (st == OS_OK)
        *win = (uint8_t *)(KAL42_LOAD_WINDOW + os_size_v(off));
    return st;
}

static enum os_status load_unmap(void *ctx, os_procid_t proc)
{
    (void)ctx;
    return gen_vmctl_load_unmap(proc);
}

/*
 * The server of the protocol files: the first implementer (an image has at
 * most one). Without one, files.hold and files.read answer NOT_SUPPORTED
 * (Spec H10, H10a).
 */
static int servidor_files(uint32_t *s)
{
    static const uint32_t implementan = GEN_IMPLEMENTS_FILES;   /* a variable: -Wtype-limits with 0 */

    for (*s = 0; *s < 32; (*s)++) {
        if (implementan & (1u << *s))
            return 1;
    }
    return 0;
}

/* files.hold (Spec H7, R1; D-289; Spec H10, H10a): the module ruta, held on behalf of proc. */
static enum os_status files_hold(void *ctx, os_procid_t proc, uint32_t mode, const char *ruta, uint32_t len,
                                 uint32_t *hold, uint64_t *archivo, uint64_t *tam)
{
    uint32_t s;

    (void)ctx;
    if (!servidor_files(&s))
        return OS_NOT_SUPPORTED;
    return gen_files_hold(s, proc, mode, ruta, len, hold, archivo, tam);
}

/*
 * files.read (Spec H10, H10a; D-343, 1): one chunk in the message, at most
 * window_threshold bytes, because a server has no transfer window (D-222).
 */
static enum os_status files_read(void *ctx, os_procid_t proc, uint32_t hold, uint64_t desde, uint8_t *buf,
                                 uint32_t cap, uint32_t *n)
{
    os_size_t m = os_size(0);
    uint32_t s;
    enum os_status st;

    (void)ctx;
    *n = 0;
    if (!servidor_files(&s))
        return OS_NOT_SUPPORTED;
    st = gen_files_read(s, proc, hold, desde, buf, cap < GEN_WINDOW_THRESHOLD ? cap : GEN_WINDOW_THRESHOLD, &m);
    if (st == OS_OK)
        *n = (uint32_t)os_size_v(m);
    return st;
}

/*
 * files.exists (Spec H7, R2; D-291, 3) in the first implementer of files. An
 * image without files has no volumes: nothing exists, and DosExecPgm gives 2.
 */
static enum os_status files_existe(void *ctx, const char *ruta, uint32_t len, uint32_t *dir)
{
    static const uint32_t implementan = GEN_IMPLEMENTS_FILES;   /* a variable: -Wtype-limits with 0 */
    uint32_t s;

    (void)ctx;
    *dir = 0;
    for (s = 0; s < 32; s++) {
        if (implementan & (1u << s))
            return gen_files_exists(s, ruta, len, dir);
    }
    return OS_NOT_FOUND;
}

static enum os_status objects_install(void *ctx, os_procid_t proc, uint32_t index)
{
    os_handle_t h;

    (void)ctx;
#ifdef OS2_HANDLE_SINK
    /* Image s11 (Spec S11, R0): handle 3 reaches the sink server (test/s11/README.md). */
    if (index == 2) {
        enum os_status st = gen_objects_install(proc, 3, GEN_SERVER_SINK, os_objid(1), DER_WRITE | DER_QUERY, 0, &h);

        if (st != OS_OK)
            return st;
    }
#endif
    /* The word of the console handles: GEN_DOSCALLS_CONSOLE_ATTRS, observed in ArcaOS (D-294).
     * Rights: READ, WRITE and QUERY on handles 0, 1 and 2 alike, because they
     * come from the console object and its access mode, read and write, never
     * from the number of the handle (Spec H10, H10c). */
    return gen_objects_install(proc, index, GEN_SERVER_CONSOLE, os_objid(OBJ_CONSOLA),
                               DER_READ | DER_WRITE | DER_QUERY, GEN_DOSCALLS_CONSOLE_ATTRS, &h);
}

/* Spec H7, R3 (D-287; D-294, 3): the masks of the facade, generated from the map. */
static enum os_status objects_inherit(void *ctx, os_procid_t parent, os_procid_t child)
{
    (void)ctx;
    return gen_objects_inherit(parent, child, GEN_DOSCALLS_INHERIT_EXCLUDE, GEN_DOSCALLS_INHERIT_CLEAR);
}

/* A warning of lib/os2exec on COM2 (Spec S10, R8). */
static void aviso(void *ctx, const char *texto, uint32_t valor)
{
    (void)ctx;
    kal42_puts(texto);
    kal42_put_dec(valor);
    kal42_puts("\n");
}

const struct os2exec_ops os2exec_ops_sel4 = {
    .ctx = 0,
    .proc_create = proc_create,
    .proc_terminate = proc_terminate,
    .proc_query = proc_query,
    .task_create_thread = task_create_thread,
    .task_start_thread = task_start_thread,
    .task_stop_thread = task_stop_thread,
    .time_drop = time_drop,
    .epoch_clear = epoch_clear,
    .window_create = window_create,
    .window_destroy = window_destroy,
    .xfer_drain = xfer_drain,
    .space_create = space_create,
    .reserve = reserve,
    .commit = commit,
    .release = release,
    .load_map = load_map,
    .load_unmap = load_unmap,
    .files_hold = files_hold,
    .files_read = files_read,
    .files_existe = files_existe,
    .objects_install = objects_install,
    .objects_inherit = objects_inherit,
    .aviso = aviso,
};
