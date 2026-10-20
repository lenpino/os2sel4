/*
 * Core services of lib/os2exec over seL4 (Spec S6b, R7). See servicios.h.
 */

#include "cpio.h"
#include "gen_cspace.h"
#include "gen_objects_client.h"
#include "gen_task_client.h"
#include "gen_vmctl_client.h"
#include "os2sel4_boot.h"
#include "servicios.h"

#define OBJ_CONSOLA 1u      /* console object (Spec S8, «Consola») */
#define DER_WRITE 0x2u
#define DER_QUERY 0x8u

static enum os_status task_create(void *ctx, uint32_t kind, const char *image, size_t len, os_procid_t *proc)
{
    (void)ctx;
    /* Transition of Spec S9 until R6: the calling server is the owner. */
    return gen_task_create(kind, image, (uint32_t)len, os2sel4_boot()->server_id, proc);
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

static enum os_status task_quiesce(void *ctx, os_procid_t proc)
{
    (void)ctx;
    return gen_task_quiesce(proc);
}

static enum os_status task_destroy(void *ctx, os_procid_t proc)
{
    (void)ctx;
    return gen_task_destroy(proc);
}

static enum os_status space_create(void *ctx, os_procid_t proc, uint32_t kind)
{
    (void)ctx;
    return gen_vmctl_space_create(proc, kind);
}

static enum os_status space_destroy(void *ctx, os_procid_t proc)
{
    (void)ctx;
    return gen_vmctl_space_destroy(proc);
}

static enum os_status reserve(void *ctx, os_procid_t proc, uint64_t addr, uint64_t size, uint64_t align,
                              uint32_t prot, uint32_t flags)
{
    os_vaddr_t base = os_vaddr(0);

    (void)ctx;
    return gen_vmctl_reserve(proc, os_vaddr(addr), os_size(size), os_size(align), prot, flags, &base);
}

static enum os_status commit(void *ctx, os_procid_t proc, uint64_t addr, uint64_t size, uint32_t prot)
{
    (void)ctx;
    return gen_vmctl_commit(proc, os_vaddr(addr), os_size(size), prot);
}

static enum os_status release(void *ctx, os_procid_t proc, uint64_t addr)
{
    (void)ctx;
    return gen_vmctl_release(proc, os_vaddr(addr));
}

static enum os_status load_map(void *ctx, os_procid_t proc, uint64_t addr, uint64_t size, uint8_t **win)
{
    os_size_t off = os_size(0);
    enum os_status st;

    (void)ctx;
    st = gen_vmctl_load_map(proc, os_vaddr(addr), os_size(size), &off);
    if (st == OS_OK)
        *win = (uint8_t *)(OS2SEL4_LOAD_WINDOW + os_size_v(off));
    return st;
}

static enum os_status load_unmap(void *ctx, os_procid_t proc)
{
    (void)ctx;
    return gen_vmctl_load_unmap(proc);
}

/* Root of the bootfs: the CPIO that the root task maps read-only (D-53). */
static int bootfs_next(void *ctx, size_t *pos, struct os2exec_archivo *f)
{
    const struct os2sel4_boot *b = os2sel4_boot();
    struct cpio_entry e;
    int r;

    (void)ctx;
    if (b->bootfs_size == 0)
        return 0;
    r = cpio_next((const uint8_t *)b->bootfs_base, b->bootfs_size, pos, &e);
    if (r == 1) {
        f->nombre = e.name;
        f->nombre_len = e.name_len;
        f->datos = e.data;
        f->tam = e.size;
    }
    return r;
}

static enum os_status objects_install(void *ctx, os_procid_t proc, uint32_t index)
{
    os_handle_t h;

    (void)ctx;
    return gen_objects_install(proc, index, GEN_SERVER_CONSOLE, os_objid(OBJ_CONSOLA), DER_WRITE | DER_QUERY, &h);
}

static enum os_status objects_proc_exit(void *ctx, os_procid_t proc)
{
    (void)ctx;
    return gen_objects_proc_exit(proc);
}

const struct os2exec_ops os2exec_ops_sel4 = {
    .ctx = 0,
    .task_create = task_create,
    .task_create_thread = task_create_thread,
    .task_start_thread = task_start_thread,
    .task_quiesce = task_quiesce,
    .task_destroy = task_destroy,
    .space_create = space_create,
    .space_destroy = space_destroy,
    .reserve = reserve,
    .commit = commit,
    .release = release,
    .load_map = load_map,
    .load_unmap = load_unmap,
    .bootfs_next = bootfs_next,
    .objects_install = objects_install,
    .objects_proc_exit = objects_proc_exit,
};
