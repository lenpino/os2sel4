/*
 * Callers of task (Spec S9, R6; D-197, D-201) with the demultiplexer generated
 * from idl/: create, quiesce and destroy only for proc (the personality gets
 * ACCESS_DENIED without reaching the operation, now that the transition of
 * R4b is over); create_thread, start_thread and fault_info for the
 * personality and proc; stats and, since Spec S10 (R9), stop_thread for the
 * personality; since Spec H10, H10d (d2, part 2 a), notify for the
 * personality too.
 */

#include <string.h>

#include "gen_cspace.h"
#include "gen_task_demux.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

static int llamadas;

/* The demultiplexer asks the transport for the size of a segment. */
uint32_t gen_max_bytes(void)
{
    return GEN_MAX_BYTES;
}

enum os_status kal42_ipc_task_ready(const struct gen_caller *c)
{
    (void)c;
    llamadas++;
    return OS_OK;
}

enum os_status kal42_ipc_task_create(const struct gen_caller *c, uint32_t kind, const uint8_t *image,
                                     uint32_t image_len, uint32_t owner, os_procid_t *proc)
{
    (void)c, (void)kind, (void)image, (void)image_len, (void)owner, (void)proc;
    llamadas++;
    return OS_OK;
}

enum os_status kal42_ipc_task_create_thread(const struct gen_caller *c, os_procid_t proc, uint32_t tid, uint32_t prio)
{
    (void)c, (void)proc, (void)tid, (void)prio;
    llamadas++;
    return OS_OK;
}

enum os_status kal42_ipc_task_start_thread(const struct gen_caller *c, os_procid_t proc, uint32_t tid)
{
    (void)c, (void)proc, (void)tid;
    llamadas++;
    return OS_OK;
}

enum os_status kal42_ipc_task_stop_thread(const struct gen_caller *c, os_procid_t proc, uint32_t tid)
{
    (void)c, (void)proc, (void)tid;
    llamadas++;
    return OS_OK;
}

enum os_status kal42_ipc_task_notify(const struct gen_caller *c, os_procid_t proc, uint32_t tid)
{
    (void)c, (void)proc, (void)tid;
    llamadas++;
    return OS_OK;
}

enum os_status kal42_ipc_task_quiesce(const struct gen_caller *c, os_procid_t proc)
{
    (void)c, (void)proc;
    llamadas++;
    return OS_OK;
}

enum os_status kal42_ipc_task_destroy(const struct gen_caller *c, os_procid_t proc)
{
    (void)c, (void)proc;
    llamadas++;
    return OS_OK;
}

enum os_status kal42_ipc_task_fault_info(const struct gen_caller *c, os_procid_t *proc, uint32_t *tid, uint32_t *type,
                                         uint64_t *ip, os_vaddr_t *addr)
{
    (void)c, (void)proc, (void)tid, (void)type, (void)ip, (void)addr;
    llamadas++;
    return OS_OK;
}

enum os_status kal42_ipc_task_stats(const struct gen_caller *c, os_size_t *free, uint32_t *tasks)
{
    (void)c, (void)free, (void)tasks;
    llamadas++;
    return OS_OK;
}

/* Status of the request with label and nwords words (zero) from caller, and whether it reached the operation. */
static uint64_t pedir(const struct gen_caller *c, uint32_t label, uint32_t nwords, int *llego)
{
    static uint8_t seg[64];
    struct gen_msg req, rep;
    int antes = llamadas;

    memset(&req, 0, sizeof req);
    memset(&rep, 0, sizeof rep);
    req.label = label;
    req.nwords = nwords;
    if (label == 0x0502) {   /* create: kind, owner and the image segment */
        req.nsegs = 1;
        req.seg[0] = seg;
        req.seg_len[0] = 4;
        rep.seg[0] = seg;
    }
    CHECK_EQ(gen_task_demux(c, &req, &rep), GEN_DEMUX_REPLY);
    *llego = llamadas != antes;
    return rep.w[0];
}

static void solo_proc(void)
{
    const struct gen_caller pers = { GEN_KIND_SERVER, GEN_SERVER_PERSONALITY, 0 };
    const struct gen_caller proc = { GEN_KIND_SERVER, GEN_SERVER_PROC, 0 };
    static const struct { uint32_t label, nwords; } ops[] = { { 0x0502, 2 }, { 0x0505, 1 }, { 0x0506, 1 } };
    int llego;
    unsigned i;

    for (i = 0; i < sizeof ops / sizeof ops[0]; i++) {
        CHECK_EQ(pedir(&pers, ops[i].label, ops[i].nwords, &llego), OS_ACCESS_DENIED);
        CHECK(!llego);
        CHECK_EQ(pedir(&proc, ops[i].label, ops[i].nwords, &llego), OS_OK);
        CHECK(llego);
    }
}

static void personalidad_y_proc(void)
{
    const struct gen_caller pers = { GEN_KIND_SERVER, GEN_SERVER_PERSONALITY, 0 };
    const struct gen_caller proc = { GEN_KIND_SERVER, GEN_SERVER_PROC, 0 };
    const struct gen_caller objects = { GEN_KIND_SERVER, GEN_SERVER_OBJECTS, 0 };
    int llego;

    /* create_thread, start_thread and fault_info: the personality and proc. */
    CHECK_EQ(pedir(&pers, 0x0503, 3, &llego), OS_OK);
    CHECK_EQ(pedir(&proc, 0x0504, 2, &llego), OS_OK);
    CHECK_EQ(pedir(&proc, 0x0507, 0, &llego), OS_OK);
    CHECK_EQ(pedir(&objects, 0x0507, 0, &llego), OS_ACCESS_DENIED);
    /* stats: the personality only. */
    CHECK_EQ(pedir(&pers, 0x0508, 0, &llego), OS_OK);
    CHECK_EQ(pedir(&proc, 0x0508, 0, &llego), OS_ACCESS_DENIED);
    CHECK(!llego);
    /* stop_thread (Spec S10, R9): the personality only. */
    CHECK_EQ(pedir(&pers, 0x0509, 2, &llego), OS_OK);
    CHECK(llego);
    CHECK_EQ(pedir(&proc, 0x0509, 2, &llego), OS_ACCESS_DENIED);
    CHECK(!llego);
    /* notify (Spec H10, H10d, d2, part 2 a): the personality only. */
    CHECK_EQ(pedir(&pers, 0x050A, 2, &llego), OS_OK);
    CHECK(llego);
    CHECK_EQ(pedir(&proc, 0x050A, 2, &llego), OS_ACCESS_DENIED);
    CHECK(!llego);
}

int main(void)
{
    PRUEBA(solo_proc);
    PRUEBA(personalidad_y_proc);
    return PRUEBA_FIN();
}
