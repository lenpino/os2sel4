/*
 * The server of sut.h: servidor.c, included, with the functions of disco.c over the
 * disks of the test.
 */

#include <stdlib.h>

#include "fat16.h"
#include "particion.h"

#include "sut.h"

/* What the server does to the LFS goes to did[]; the functions keep their names in servidor.c. */
#include "files.h"
static void log_drained(struct files_fs *fs, uint32_t pid, uint32_t slot);
static void log_close(struct files_fs *fs, os_procid_t proc, uint32_t vol);
static void log_exit(struct files_fs *fs, os_procid_t proc, uint32_t vol);
static void log_ended(struct files_fs *fs, os_procid_t proc);
struct srv_service;
static int log_dispatch(const struct srv_service *s, unsigned n, const struct gen_caller *caller,
                        const struct gen_msg *req, struct gen_msg *rep);

#include "srvloop.h"

#define OS2_FILES_DISCO 1
#define main server_main
#define files_drenar log_drained
#define files_close_process_in log_close
#define files_end_process_in log_exit
#define files_free_ended log_ended
#define srv_dispatch log_dispatch
#include "servidor.c"
#undef files_drenar
#undef files_close_process_in
#undef files_end_process_in
#undef files_free_ended
#undef srv_dispatch
#undef main
#define real_dispatch srv_dispatch

#include "device.h"

static struct files_fat16 fat[DISKS];
static struct blq_wait_view views[DISKS];
static struct blq_async asyncs[DISKS];
static struct blq_particion parts[DISKS];
static uint32_t disk_vol[DISKS];

#include "archive.h"
#include "state.h"

struct did did[4096];
unsigned n_did;

/* ---- the log */

static struct did *log_new(enum did_kind kind)
{
    struct did *x = &did[n_did < 4095u ? n_did++ : 4095u];

    memset(x, 0, sizeof *x);
    x->kind = kind;
    return x;
}

static void log_drained(struct files_fs *f, uint32_t pid, uint32_t slot)
{
    struct did *x = log_new(DID_DRAINED);

    x->proc = os_procid_make(pid, 0);
    x->slot = slot;
    files_drenar(f, pid, slot);
}

static void log_close(struct files_fs *f, os_procid_t proc, uint32_t vol)
{
    struct did *x = log_new(DID_CLOSE);

    x->proc = proc;
    x->vol = vol;
    files_close_process_in(f, proc, vol);
}

static void log_exit(struct files_fs *f, os_procid_t proc, uint32_t vol)
{
    struct did *x = log_new(DID_EXIT);

    x->proc = proc;
    x->vol = vol;
    files_end_process_in(f, proc, vol);
}

static void log_ended(struct files_fs *f, os_procid_t proc)
{
    log_new(DID_ENDED)->proc = proc;
    files_free_ended(f, proc);
}

static enum who who_of(const struct gen_caller *c)
{
    if (c->kind == GEN_KIND_SERVER)
        return c->pid == GEN_SERVER_OBJECTS ? OBJECTS : c->pid == GEN_SERVER_PROC ? PROC : OS2;
    return c->pid == 1 ? (c->tid == 1 ? P1A : P1B) : c->pid == 2 ? P2A : N3A;
}

static void log_request(enum did_kind kind, enum who w)
{
    struct did *x = log_new(kind);

    x->who = w;
    x->serial = kernel_serial[w];
}

/* A request is where it begins with its turn, or where it was answered on arrival. */
static int log_dispatch(const struct srv_service *s, unsigned n, const struct gen_caller *caller,
                        const struct gen_msg *req, struct gen_msg *rep)
{
    int r;

    if (!requests_arriving(&rq)) {
        log_request(requests_stage(&rq) != 0 ? DID_TARGET : DID_REQUEST, who_of(caller));
        return real_dispatch(s, n, caller, req, rep);
    }
    r = real_dispatch(s, n, caller, req, rep);
    if (rq.route == REQUESTS_NOW)
        log_request(DID_REQUEST, who_of(caller));
    return r;
}

/* ---- the device */

struct held {
    struct blq_wait_view *view;
    struct blq_request r;
    unsigned n;
    uint32_t sum;           /* of the buffer when it was submitted */
    uint64_t last;          /* identifier of the request before */
};
static struct held held[DISKS];

static uint32_t sum(const uint8_t *p, uint64_t n)
{
    uint32_t h = 1;

    while (n--)
        h = h * 31u + *p++;
    return h;
}

static void info(void *ctx, struct blq_info *i)
{
    (void)ctx;
    i->sectores = DISK_SECTORS;
    i->bytes = BLQ_SECTOR;
}

/* The buffer is of the device until it completes: nobody writes in it, nor reads what is not there yet. */
static void check_buffer(const struct held *h)
{
    const uint8_t *p = h->r.op == BLQ_OP_LEER ? h->r.into : h->r.from;

    if (sum(p, (uint64_t)h->r.n * BLQ_SECTOR) != h->sum) {
        printf("the buffer of a request in the device changed\n");
        abort();
    }
}

static void submit(void *ctx, struct blq_wait_view *v, const struct blq_request *r)
{
    struct disk *k = ctx;
    struct held *h = &held[k - disks];
    struct blq_diagnostico d;
    unsigned n = ++k->count;

    if (k->pending)
        abort();
    if (k->mode == DISK_NOW || r->id == 0) {
        enum blq_resultado e = device_do(k, n, r->op, r->lba, r->n, r->into, r->from, &d);

        if (!blq_wait_complete(v, r->id, e, &d))
            abort();
        return;
    }
    if (r->op == BLQ_OP_LEER)
        memset(r->into, 0xC3, (size_t)r->n * BLQ_SECTOR);
    h->view = v;
    h->r = *r;
    h->n = n;
    h->sum = r->op == BLQ_OP_VACIAR ? 0 : sum(r->op == BLQ_OP_LEER ? r->into : r->from, (uint64_t)r->n * BLQ_SECTOR);
    k->pending = 1;
}

void disk_complete(unsigned d)
{
    struct held *h = &held[d];
    struct blq_diagnostico g;
    enum blq_resultado e;

    if (!disks[d].pending)
        abort();
    if (h->r.op != BLQ_OP_VACIAR)
        check_buffer(h);
    disks[d].pending = 0;
    h->last = h->r.id;
    e = device_do(&disks[d], h->n, h->r.op, h->r.lba, h->r.n, h->r.into, h->r.from, &g);
    if (!blq_wait_complete(h->view, h->r.id, e, &g))
        abort();
}

void disk_complete_stale(unsigned d)
{
    struct blq_diagnostico g;

    memset(&g, 0xEE, sizeof g);
    if (held[d].view != 0 && blq_wait_complete(held[d].view, held[d].last, BLQ_ERROR_DISPOSITIVO, &g))
        abort();
}

int files_disco_montar(struct files_fs *f, const struct blq_waiter *w)
{
    static const char *const names[DISKS] = { "disk", "other" };
    unsigned i;

    for (i = 0; i < DISKS; i++) {
        struct blq_diagnostico d;
        struct blq_mbr_entrada e;
        struct files_pfs pfs;

        asyncs[i] = (struct blq_async){ &disks[i], info, submit };
        blq_wait_view_init(&views[i], &asyncs[i], w);
        if (blq_particion_abrir(&parts[i], &views[i].device, &e, &d) != BLQ_MBR_OK ||
            files_fat16_montar(&fat[i], &parts[i].vista, &d) != FAT16_OK)
            abort();
        files_fat16_pfs(&fat[i], FAT16_MODO_ESCRITURA, &pfs);
        if (files_montar(f, names[i], (uint32_t)strlen(names[i]), &pfs, &disk_vol[i]) != OS_OK)
            abort();
    }
    return 1;
}

void files_disco_fallas(uint32_t vol)
{
    (void)vol;
}

/* ---- the loop */

void sut_init(void)
{
    kernel_init();
    device_init();
    test_stacks = aligned_alloc(4096, (size_t)FILES_MAX_VOLUMENES * GEN_REQUEST_STACK_STRIDE);
    if (test_stacks == 0)
        abort();
    disk_reset();
    files_init(&fs, vigente, reserva, GEN_MAX_TASKS, GEN_MAX_THREADS);
    prepare(GEN_REQUEST_STACKS);
    files_ram_init(&ram, GEN_FILES_SPACE, datos, sig);
    {
        struct files_pfs pfs;
        uint32_t v;

        files_ram_pfs(&ram, &pfs);
        if (files_montar(&fs, "ram", 3, &pfs, &vol_ram) != OS_OK)
            abort();
        bootfs_build();
        files_bootfs_init(&bootfs, test_bootfs, test_bootfs_size);
        files_bootfs_pfs(&bootfs, &pfs);
        if (files_montar(&fs, "bootfs", 6, &pfs, &v) != OS_OK)
            abort();
    }
    files_disco_montar(&fs, &waiter);
}

void sut_once(void)
{
    unsigned i;

    for (i = 0; i < DISKS; i++) {
        if (disks[i].mode == DISK_SOON && disks[i].pending)
            disk_complete(i);
    }
    requests_once(&rq);
}

void sut_run(void)
{
    unsigned n = 0;

    do {
        kernel_slept = 0;
        sut_once();
        if (++n > 1000000u) {
            printf("the server never sleeps\n");
            abort();
        }
    } while (!kernel_slept || kernel_waiting() || (disks[0].mode == DISK_SOON && disks[0].pending) ||
             (disks[1].mode == DISK_SOON && disks[1].pending));
}

int sut_busy(void)
{
    uint32_t i;

    for (i = 0; i < FILES_MAX_VOLUMENES; i++) {
        if (turns_place(&rq.turns, i) != TURNS_NONE || turns_owner(&rq.turns, i) != TURNS_NONE)
            return 1;
    }
    return turns_pending(&rq.turns);
}

void sut_do(const struct did *x)
{
    if (x->kind == DID_DRAINED)
        files_drenar(&fs, os_procid_index(x->proc), x->slot);
    else if (x->kind == DID_CLOSE)
        files_close_process_in(&fs, x->proc, x->vol);
    else if (x->kind == DID_EXIT)
        files_end_process_in(&fs, x->proc, x->vol);
    else if (x->kind == DID_ENDED)
        files_free_ended(&fs, x->proc);
    else
        abort();
}

enum os_status sut_rename_source(const char *from, int *root)
{
    return files_rename_source(&fs, from, (uint32_t)strlen(from), root);
}

enum os_status sut_rename_target(const char *to, int root)
{
    return files_rename_target(&fs, to, (uint32_t)strlen(to), root);
}

void sut_forget_copies(void)
{
    uint32_t d, i;

    for (d = 0; d < DISKS; d++) {
        for (i = 0; i < FAT16_CACHE_SECTORS; i++)
            fat[d].cache[i].lba = fat[d].cache[i].used = 0;
        fat[d].last_data.lba = 0;
    }
}

void sut_first_limit(uint32_t n)
{
    rq.turns.c.first_limit = n;
}

/* A block that is asked for on the main stack and does not complete. */
static void submit_never(void *ctx, struct blq_wait_view *v, const struct blq_request *r)
{
    (void)ctx;
    (void)v;
    (void)r;
}

void sut_wait_on_main(void)
{
    static const struct blq_async never = { 0, info, submit_never };
    static uint8_t b[BLQ_SECTOR];
    struct blq_wait_view v;
    struct blq_diagnostico d;

    blq_wait_view_init(&v, &never, &waiter);
    (void)v.device.leer(v.device.ctx, 0, 1, b, &d);
}

unsigned sut_taken(void)
{
    return tables_taken();
}

unsigned sut_stale(void)
{
    return (unsigned)(views[0].stale + views[1].stale);
}

uint64_t sut_stack_used(void)
{
    uint64_t most = 0, n;
    uint32_t i;

    for (i = 0; i < FILES_MAX_VOLUMENES; i++) {
        n = strand_stack_used(&turns[i].strand);
        most = n > most ? n : most;
    }
    return most;
}
