/*
 * Tasks and threads of the root task (Spec S3, R4 to R7). See tareas.h.
 *
 * Every object of a task comes from its own Untyped (D-54): CNode, VSpace,
 * tables, TCB, vCPU, notifications, frames and EPT root. The caps the root
 * task must invoke later (CNode, VSpace, EPT and TCB) stay in its own slots;
 * the rest (frames and tables already mapped, vCPU) is moved to an auxiliary
 * CNode of the task that only the root task holds. Destroying the task means
 * revoking its Untyped.
 */

#include <sel4/sel4.h>
#include <sel4runtime/auxv.h>

#include "alloc.h"
#include "arch.h"
#include "cpio.h"
#include "elf.h"
#include "kal42_boot.h"
#include "sel4arch.h"
#include "tareas.h"

#define SCRATCH_BITS 11
#define SCRATCH_SLOTS (1u << SCRATCH_BITS)

/* Root task window to write into frames of other tasks. */
#define VENTANA 0x0000008000000000ull

#define RIGHTS_CLIENTE seL4_CapRights_new(1, 0, 0, 1)   /* write and grant-reply: seL4_Call */
#define RIGHTS_RO seL4_CapRights_new(0, 0, 1, 0)
#define RIGHTS_RW seL4_CapRights_new(0, 0, 1, 1)

struct servidor servidores[GEN_BOOT_NSERVERS];
seL4_CPtr root_ep;
const uint8_t *cpio_base;
uint64_t cpio_len;

static struct tarea procesos[GEN_MAX_TASKS];
static uint32_t generaciones[GEN_MAX_TASKS];   /* per PID index (D-132) */
static uint32_t ultimo_pid;
static seL4_CPtr tmp;   /* temporary slot of the root task */
static seL4_CPtr reloj;   /* frame of the clock page (Spec ST, D-190) */
static uint32_t contador_mhz;   /* for the boot page (Spec ST) */

/*
 * Neutral status of a seL4 error (D-128): out of memory, or INTERNAL for any
 * other, which does not depend on the caller's arguments (D-92; S8 decision
 * 28).
 */
static enum os_status error_de(seL4_Error e)
{
    return e == seL4_NotEnoughMemory ? OS_NO_MEMORY : OS_INTERNAL;
}

/* --- Slots and objects ------------------------------------------------------- */

void tarea_soltar(seL4_CPtr s)
{
    if (s != 0) {
        seL4_CNode_Delete(seL4_CapInitThreadCNode, s, ROOT_DEPTH);
        slot_free(s);
    }
}

seL4_Error tarea_obj(struct tarea *t, seL4_Word type, seL4_Word size_bits, seL4_CPtr *dest)
{
    seL4_CPtr s = slot_alloc();
    seL4_Error err;

    if (s == 0)
        return seL4_NotEnoughMemory;
    err = seL4_Untyped_Retype(t->ut, type, size_bits, seL4_CapInitThreadCNode, 0, 0, s, 1);
    if (err != seL4_NoError) {
        slot_free(s);
        return err;
    }
    *dest = s;
    return seL4_NoError;
}

seL4_Error tarea_guardar(struct tarea *t, seL4_CPtr s)
{
    seL4_Error err;

    if (t->scratch_next >= SCRATCH_SLOTS) {
        tarea_soltar(s);
        return seL4_NotEnoughMemory;
    }
    err = seL4_CNode_Move(t->scratch, t->scratch_next, SCRATCH_BITS, seL4_CapInitThreadCNode, s, ROOT_DEPTH);
    if (err != seL4_NoError) {
        tarea_soltar(s);
        return err;
    }
    t->scratch_next++;
    slot_free(s);
    return seL4_NoError;
}

/* --- Mapping -------------------------------------------------------------------- */

/*
 * Maps frame in vspace. Creates the missing tables: from task t, or from the
 * root task Untyped if t is NULL (own window).
 */
static seL4_Error mapear_con(struct tarea *t, seL4_CPtr vspace, seL4_CPtr frame, uint64_t vaddr, seL4_CapRights_t r,
                             int dispositivo)
{
    int intentos;

    for (intentos = 0; intentos < 4; intentos++) {
        seL4_Error err = dispositivo ? sel4arch_page_map_device(frame, vspace, vaddr, r)
                                     : sel4arch_page_map(frame, vspace, vaddr, r);
        seL4_Word tipo;
        seL4_CPtr tabla = 0;

        if (err != seL4_FailedLookup)
            return err;
        if ((err = sel4arch_table_for_lookup(&tipo)) != seL4_NoError)
            return err;
        if (t != NULL) {
            err = tarea_obj(t, tipo, 0, &tabla);
        } else {
            tabla = slot_alloc();
            err = tabla == 0 ? seL4_NotEnoughMemory : ut_retype(tipo, 0, seL4_PageBits, tabla);
        }
        if (err != seL4_NoError)
            return err;
        err = sel4arch_table_map(tipo, tabla, vspace, vaddr);
        if (err != seL4_NoError) {
            tarea_soltar(tabla);
            return err;
        }
        if (t != NULL && (err = tarea_guardar(t, tabla)) != seL4_NoError)
            return err;
    }
    return seL4_FailedLookup;
}

static seL4_Error mapear(struct tarea *t, seL4_CPtr vspace, seL4_CPtr frame, uint64_t vaddr, seL4_CapRights_t r)
{
    return mapear_con(t, vspace, frame, vaddr, r, 0);
}

/* Maps frame in the root task window. Returns the pointer or NULL. */
static uint8_t *ventana_abrir(seL4_CPtr frame)
{
    return mapear(NULL, seL4_CapInitThreadVSpace, frame, VENTANA, RIGHTS_RW) == seL4_NoError ? (uint8_t *)VENTANA
                                                                                              : NULL;
}

static void ventana_cerrar(seL4_CPtr frame)
{
    sel4arch_page_unmap(frame);
}

/* New (zeroed) frame of the task. */
static seL4_Error frame_nuevo(struct tarea *t, seL4_CPtr *f)
{
    return tarea_obj(t, sel4arch_frame_type(), 0, f);
}

int tareas_init(uint32_t counter_mhz)
{
    contador_mhz = counter_mhz;
    tmp = slot_alloc();
    reloj = slot_alloc();
    /* The clock page exists before the first server (Spec ST, R1). */
    if (tmp == 0 || reloj == 0 || ut_retype(sel4arch_frame_type(), 0, seL4_PageBits, reloj) != seL4_NoError)
        return -1;
    return 0;
}

/* --- Task table ---------------------------------------------------------------- */

struct tarea *tarea_de_pid(uint32_t pid)
{
    if (pid == 0 || pid >= GEN_MAX_TASKS || !procesos[pid].viva)
        return NULL;
    return &procesos[pid];
}

uint32_t pid_alloc(void)
{
    uint32_t i;

    for (i = 0; i < GEN_MAX_TASKS - 1; i++) {
        uint32_t pid = (ultimo_pid + i) % (GEN_MAX_TASKS - 1) + 1;

        if (!procesos[pid].viva) {
            ultimo_pid = pid;
            procesos[pid].pid = pid;
            return pid;
        }
    }
    return 0;
}

uint32_t tarea_generacion(uint32_t pid)
{
    return pid < GEN_MAX_TASKS ? generaciones[pid] : 0;
}

uint32_t tareas_vivas(void)
{
    uint32_t n = 0, pid;

    for (pid = 1; pid < GEN_MAX_TASKS; pid++)
        n += procesos[pid].viva != 0;
    return n;
}

struct servidor *servidor_personalidad(void)
{
    unsigned i;

    for (i = 0; i < GEN_BOOT_NSERVERS; i++) {
        if (gen_boot_servers[i].personality)
            return &servidores[i];
    }
    return NULL;
}

struct servidor *servidor_pool(void)
{
    unsigned i;

    for (i = 0; i < GEN_BOOT_NSERVERS; i++) {
        if (gen_boot_servers[i].pool_percent != 0)
            return &servidores[i];
    }
    return NULL;
}

struct servidor *servidor_por_id(uint32_t id)
{
    unsigned i;

    for (i = 0; i < GEN_BOOT_NSERVERS; i++) {
        if (gen_boot_servers[i].id == id)
            return &servidores[i];
    }
    return NULL;
}

seL4_Error copiar_vspace_personalidad(void)
{
    struct servidor *mem = servidor_pool(), *p = servidor_personalidad();

    if (mem == NULL || p == NULL || !mem->t.viva || !p->t.viva)
        return seL4_NoError;
    return seL4_CNode_Copy(mem->t.cnode, GEN_SLOT_PERSONALITY_VSPACE, mem->t.cnode_bits, seL4_CapInitThreadCNode,
                           p->t.vspace, ROOT_DEPTH, seL4_AllRights);
}

/* Spec S11 (D-222): VSpace of server srv, with window = true, in the CNode of memory. */
seL4_Error copiar_vspace_ventana(const struct servidor *srv)
{
    struct servidor *mem = servidor_pool();

    if (mem == NULL || !mem->t.viva || !srv->t.viva)
        return seL4_NoError;
    return seL4_CNode_Copy(mem->t.cnode, GEN_SLOT_WINDOW_VSPACE(srv->t.srv->id), mem->t.cnode_bits, seL4_CapInitThreadCNode,
                           srv->t.vspace, ROOT_DEPTH, seL4_AllRights);
}

/* Id that goes in the task badge: the PID, or the server id (D-55). */
static uint32_t id_badge(const struct tarea *t)
{
    return t->srv != NULL ? t->srv->id : t->pid;
}

/* --- Creation ------------------------------------------------------------------- */

/* Frees whatever the task has created and returns its Untyped (also on errors). */
static void liberar(struct tarea *t)
{
    unsigned i;

    if (t->ut != 0) {
        seL4_CNode_Revoke(seL4_CapInitThreadCNode, t->ut, ROOT_DEPTH);
        task_ut_put(t->ut, t->ut_bits);
    }
    slot_free(t->cnode);
    slot_free(t->vspace);
    slot_free(t->scratch);
    slot_free(t->guest_space);
    for (i = 0; i < GEN_MAX_THREADS; i++) {
        if (t->hilos[i].creado)
            slot_free(t->hilos[i].tcb);
    }
    {
        uint32_t pid = t->pid;
        uint8_t *p = (uint8_t *)t;

        for (i = 0; i < sizeof *t; i++)
            p[i] = 0;
        t->pid = pid;
    }
}

_Static_assert(GEN_POOL_MAX <= KAL42_POOL_MAX, "pool_bits de la página de arranque");

static seL4_Error escribir_pagina_arranque(struct tarea *t)
{
    struct kal42_boot *b;
    uint64_t k;
    seL4_CPtr f;
    seL4_Error err = frame_nuevo(t, &f);

    if (err != seL4_NoError)
        return err;
    b = (struct kal42_boot *)ventana_abrir(f);
    if (b == NULL) {
        tarea_soltar(f);
        return seL4_NotEnoughMemory;
    }
    b->version = KAL42_BOOT_VERSION;
    b->kind = t->kind;
    b->pid = t->pid;
    b->server_id = t->srv != NULL ? t->srv->id : 0;
    b->max_threads = GEN_MAX_THREADS;
    b->counter_mhz = contador_mhz;
    b->pool_first_slot = t->pool_first_slot;
    b->pool_count = t->pool_count;
    b->pool_bytes = t->pool_bytes;
    for (k = 0; k < t->pool_count && k < KAL42_POOL_MAX; k++)
        b->pool_bits[k] = (uint8_t)alloc_pool_bits((unsigned)k);
    b->bootfs_base = t->bootfs_size != 0 ? KAL42_BOOTFS_BASE : 0;
    b->bootfs_size = t->bootfs_size;
    b->guest_window = t->kind == GEN_KIND_OS2 ? KAL42_GUEST_WINDOW : 0;
    /* A native process names itself as parent in proc.create (Spec S9, D-197). */
    b->procid = t->srv == NULL ? os_procid_v(os_procid_make(t->pid, generaciones[t->pid])) : 0;
    ventana_cerrar(f);
    /* The task receives an unmapped copy in slot 3. */
    err = seL4_CNode_Copy(t->cnode, GEN_SLOT_BOOT, t->cnode_bits, seL4_CapInitThreadCNode, f, ROOT_DEPTH, RIGHTS_RO);
    if (err == seL4_NoError)
        err = mapear(t, t->vspace, f, KAL42_BOOT_PAGE, RIGHTS_RO);
    if (err != seL4_NoError) {
        tarea_soltar(f);
        return err;
    }
    return tarea_guardar(t, f);
}

/* Maps a copy of frame with rights r at vaddr of t; the copy stays in t. */
static seL4_Error mapear_copia(struct tarea *t, seL4_CPtr frame, uint64_t vaddr, seL4_CapRights_t r)
{
    seL4_CPtr c = slot_alloc();
    seL4_Error err;

    if (c == 0)
        return seL4_NotEnoughMemory;
    err = seL4_CNode_Copy(seL4_CapInitThreadCNode, c, ROOT_DEPTH, seL4_CapInitThreadCNode, frame, ROOT_DEPTH, r);
    if (err != seL4_NoError) {
        slot_free(c);
        return err;
    }
    if ((err = mapear(t, t->vspace, c, vaddr, r)) != seL4_NoError) {
        tarea_soltar(c);
        return err;
    }
    return tarea_guardar(t, c);
}

/*
 * Clock page at KAL42_CLOCK_PAGE: writable in its writer (the time server)
 * and read-only in every other task (Spec ST, D-190).
 */
static seL4_Error mapear_reloj(struct tarea *t)
{
    int escritor = t->srv != NULL && t->srv->clock_writer;

    return mapear_copia(t, reloj, KAL42_CLOCK_PAGE, escritor ? RIGHTS_RW : RIGHTS_RO);
}

static seL4_Error cargar_segmentos(struct tarea *t, const struct elf_info *info)
{
    unsigned i;

    for (i = 0; i < info->nseg; i++) {
        const struct elf_seg *s = &info->seg[i];
        uint64_t pag = elf_seg_first_page(s), n = elf_seg_pages(s), k;

        for (k = 0; k < n; k++, pag += ELF_PAGE) {
            struct elf_fill fill;
            seL4_CPtr f;
            uint8_t *v;
            seL4_Error err;
            uint32_t b;

            if ((err = frame_nuevo(t, &f)) != seL4_NoError)
                return err;
            elf_page_fill(s, pag, &fill);
            if (fill.n != 0) {
                if ((v = ventana_abrir(f)) == NULL) {
                    tarea_soltar(f);
                    return seL4_NotEnoughMemory;
                }
                for (b = 0; b < fill.n; b++)
                    v[fill.dst + b] = t->elf[fill.src + b];
                ventana_cerrar(f);
            }
            err = mapear(t, t->vspace, f, pag, (s->flags & ELF_PF_W) ? RIGHTS_RW : RIGHTS_RO);
            if (err != seL4_NoError) {
                tarea_soltar(f);
                return err;
            }
            if ((err = tarea_guardar(t, f)) != seL4_NoError)
                return err;
        }
    }
    return seL4_NoError;
}

enum os_status tarea_crear(struct tarea *t, const char *image, uint32_t image_len)
{
    struct cpio_entry e;
    struct elf_info info;
    seL4_Error err;

    if (cpio_find(cpio_base, cpio_len, image, image_len, &e) != 1)
        return OS_NOT_FOUND;            /* no such entry in the CPIO */
    if (elf_plan(e.data, e.size, sel4arch_elf_machine(), KAL42_ELF_BASE, KAL42_ELF_END, &info) != ELF_OK)
        return OS_INVALID_ARGUMENT;     /* invalid ELF */
    t->elf = e.data;
    t->elf_len = e.size;
    t->nombre = e.name;
    t->nombre_len = (uint32_t)e.name_len;
    t->entry = info.entry;
    t->phoff = info.phoff;
    t->phnum = info.phnum;
    if (!elf_symbol(e.data, e.size, "kal42_thread_entry", &t->thread_entry))
        t->thread_entry = 0;

    t->cnode_bits = t->srv != NULL ? t->srv->cnode_bits : GEN_CNODE_BITS;
    t->ut_bits = t->srv != NULL ? t->srv->untyped_bits : GEN_TASK_UNTYPED_BITS;
    t->ut = task_ut_get(t->ut_bits);
    if (t->ut == 0)
        return OS_NO_MEMORY;
    t->viva = 1;
    if ((err = tarea_obj(t, seL4_CapTableObject, t->cnode_bits, &t->cnode)) != seL4_NoError ||
        (err = tarea_obj(t, sel4arch_vspace_type(), 0, &t->vspace)) != seL4_NoError ||
        (err = tarea_obj(t, seL4_CapTableObject, SCRATCH_BITS, &t->scratch)) != seL4_NoError ||
        (err = sel4arch_vspace_assign(t->vspace)) != seL4_NoError)
        goto fallo;
    if (t->kind == GEN_KIND_OS2 && arch_guest_supported() && (err = arch_guest_space_create(t)) != seL4_NoError)
        goto fallo;
    /* Slot 1: the CNode with the guard that resolves it with 64-bit CPtrs. */
    err = seL4_CNode_Mint(t->cnode, GEN_SLOT_CNODE, t->cnode_bits, seL4_CapInitThreadCNode, t->cnode, ROOT_DEPTH,
                          seL4_AllRights, seL4_CNode_CapData_new(0, seL4_WordBits - t->cnode_bits).words[0]);
    if (err == seL4_NoError)
        err = seL4_CNode_Copy(t->cnode, GEN_SLOT_VSPACE, t->cnode_bits, seL4_CapInitThreadCNode, t->vspace,
                              ROOT_DEPTH, seL4_AllRights);
    if (err == seL4_NoError)
        err = escribir_pagina_arranque(t);
    if (err == seL4_NoError)
        err = mapear_reloj(t);
    if (err == seL4_NoError)
        err = cargar_segmentos(t, &info);
    if (err != seL4_NoError)
        goto fallo;
    return OS_OK;

fallo:
    kal42_puts("S3 crear: error de seL4 ");
    kal42_put_dec(err);
    kal42_puts("\n");
    liberar(t);
    return error_de(err);
}

enum os_status proceso_crear(uint32_t kind, uint32_t owner, const char *image, uint32_t image_len, uint32_t *pid)
{
    struct servidor *mem = servidor_pool();
    uint32_t nuevo = pid_alloc();
    enum os_status st;
    struct tarea *t;
    seL4_Error err = seL4_NoError;

    if (nuevo == 0)
        return OS_QUOTA_EXCEEDED;       /* no free PID */
    t = &procesos[nuevo];
    t->kind = kind;
    t->owner = owner;
    st = tarea_crear(t, image, image_len);
    if (st != 0)
        return st;
    if (mem != NULL) {
        err = seL4_CNode_Copy(mem->t.cnode, GEN_SLOT_PROC_VSPACE(nuevo), mem->t.cnode_bits, seL4_CapInitThreadCNode,
                              t->vspace, ROOT_DEPTH, seL4_AllRights);
        if (err == seL4_NoError && t->guest_space != 0)
            err = seL4_CNode_Copy(mem->t.cnode, GEN_SLOT_GUEST_SPACE(nuevo), mem->t.cnode_bits, seL4_CapInitThreadCNode,
                                  t->guest_space, ROOT_DEPTH, seL4_AllRights);
    }
    if (err != seL4_NoError) {
        liberar(t);
        return error_de(err);
    }
    *pid = nuevo;
    return OS_OK;
}

enum os_status tarea_mapear_copia(struct tarea *t, seL4_CPtr frame, uint64_t vaddr)
{
    seL4_Error err = mapear_copia(t, frame, vaddr, RIGHTS_RO);

    return err == seL4_NoError ? OS_OK : error_de(err);
}

/* Spec H8, R3: a frame of device memory, read-write and uncached, at vaddr of
 * t; the task keeps the frame cap (it is not copied). */
enum os_status tarea_mapear_dispositivo(struct tarea *t, seL4_CPtr frame, uint64_t vaddr)
{
    seL4_Error err = mapear_con(t, t->vspace, frame, vaddr, RIGHTS_RW, 1);

    if (err == seL4_NoError)
        err = tarea_guardar(t, frame);
    return err == seL4_NoError ? OS_OK : error_de(err);
}

/* --- Threads ---------------------------------------------------------------------- */

/*
 * Initial sel4runtime stack (threads 0 and 1) in the top page of the stack:
 * argc, argv, envp and auxv, with the name and a copy of the program table.
 * Returns the RSP.
 */
static uint64_t pila_inicial(const struct tarea *t, uint32_t tid, uint8_t *pag)
{
    uint64_t base = KAL42_STACK_TOP(tid) - ELF_PAGE, off = ELF_PAGE, argv0, phdr;
    uint64_t v[16];
    unsigned n = 0, i;

    off -= t->nombre_len + 1;
    for (i = 0; i < t->nombre_len; i++)
        pag[off + i] = (uint8_t)t->nombre[i];
    pag[off + t->nombre_len] = 0;
    argv0 = base + off;
    off = (off - (uint64_t)t->phnum * 56) & ~7ull;
    for (i = 0; i < t->phnum * 56; i++)
        pag[off + i] = t->elf[t->phoff + i];
    phdr = base + off;

    v[n++] = 1;           /* argc */
    v[n++] = argv0;
    v[n++] = 0;
    v[n++] = 0;           /* empty envp */
    v[n++] = AT_PHDR;
    v[n++] = phdr;
    v[n++] = AT_PHENT;
    v[n++] = 56;
    v[n++] = AT_PHNUM;
    v[n++] = t->phnum;
    v[n++] = AT_PAGESZ;
    v[n++] = ELF_PAGE;
    v[n++] = AT_SEL4_IPC_BUFFER_PTR;
    v[n++] = KAL42_IPC_BUFFER(tid);
    v[n++] = AT_NULL;
    v[n++] = 0;
    off = (off - sizeof v) & ~15ull;
    for (i = 0; i < sizeof v; i++)
        pag[off + i] = ((const uint8_t *)v)[i];
    return base + off;
}

static seL4_Error crear_pila(struct tarea *t, uint32_t tid, uint64_t *rsp)
{
    uint64_t pag;
    seL4_Error err;

    *rsp = KAL42_STACK_TOP(tid);
    for (pag = KAL42_STACK(tid); pag < KAL42_STACK_TOP(tid); pag += ELF_PAGE) {
        seL4_CPtr f;

        if ((err = frame_nuevo(t, &f)) != seL4_NoError)
            return err;
        if (tid <= 1 && pag + ELF_PAGE == KAL42_STACK_TOP(tid)) {
            uint8_t *v = ventana_abrir(f);

            if (v == NULL) {
                tarea_soltar(f);
                return seL4_NotEnoughMemory;
            }
            *rsp = pila_inicial(t, tid, v);
            ventana_cerrar(f);
        }
        if ((err = mapear(t, t->vspace, f, pag, RIGHTS_RW)) != seL4_NoError) {
            tarea_soltar(f);
            return err;
        }
        if ((err = tarea_guardar(t, f)) != seL4_NoError)
            return err;
    }
    return seL4_NoError;
}

/*
 * Stacks of the requests of a server (Spec SR, R1; D-358): request_stacks of
 * servers.toml. Each one is at the end of its step, and the rest of the step stays
 * unmapped, so an overflow is a fault that names the server.
 */
seL4_Error tarea_pilas_de_peticion(struct tarea *t)
{
    uint32_t i;
    seL4_Error err;

    for (i = 0; i < t->srv->request_stacks; i++) {
        uint64_t fin = GEN_REQUEST_STACKS + (i + 1ull) * GEN_REQUEST_STACK_STRIDE;
        uint64_t pag;

        for (pag = fin - t->srv->request_stack_bytes; pag < fin; pag += ELF_PAGE) {
            seL4_CPtr f;

            if ((err = frame_nuevo(t, &f)) != seL4_NoError)
                return err;
            if ((err = mapear(t, t->vspace, f, pag, RIGHTS_RW)) != seL4_NoError) {
                tarea_soltar(f);
                return err;
            }
            if ((err = tarea_guardar(t, f)) != seL4_NoError)
                return err;
        }
    }
    return seL4_NoError;
}

/* Endpoints of the thread: faults and servers whose clients include the task kind. */
static seL4_Error acunar_endpoints(struct tarea *t, uint32_t tid)
{
    uint32_t id = id_badge(t);
    seL4_Error err;
    unsigned i;

    err = seL4_CNode_Mint(t->cnode, GEN_SLOT_FAULT(tid), t->cnode_bits, seL4_CapInitThreadCNode, root_ep, ROOT_DEPTH,
                          RIGHTS_CLIENTE, KAL42_BADGE(GEN_KIND_FAULT, id, tid));
    if (err != seL4_NoError)
        return err;
    if (GEN_ROOT_CLIENTS & GEN_CLIENT(t->kind)) {
        err = seL4_CNode_Mint(t->cnode, GEN_SLOT_SERVER(tid, GEN_ROOT_ID), t->cnode_bits, seL4_CapInitThreadCNode,
                              root_ep, ROOT_DEPTH, RIGHTS_CLIENTE, KAL42_BADGE(t->kind, id, tid));
        if (err != seL4_NoError)
            return err;
    }
    for (i = 0; i < GEN_BOOT_NSERVERS; i++) {
        if (!(gen_boot_servers[i].clients & GEN_CLIENT(t->kind)))
            continue;
        err = seL4_CNode_Mint(t->cnode, GEN_SLOT_SERVER(tid, gen_boot_servers[i].id), t->cnode_bits,
                              seL4_CapInitThreadCNode, servidores[i].ep, ROOT_DEPTH, RIGHTS_CLIENTE,
                              KAL42_BADGE(t->kind, id, tid));
        if (err != seL4_NoError)
            return err;
    }
    return seL4_NoError;
}

static seL4_Error notificacion(struct tarea *t, uint32_t tid, seL4_CPtr tcb)
{
    seL4_CPtr n;
    seL4_Error err;

    if (t->srv != NULL) {
        /* Server: the original notification belongs to the root task (fault notices). */
        n = servidor_por_id(t->srv->id)->ntfn;
        err = seL4_TCB_BindNotification(tcb, n);
        if (err == seL4_NoError)
            err = seL4_CNode_Copy(t->cnode, GEN_SLOT_NOTIFY(tid), t->cnode_bits, seL4_CapInitThreadCNode, n,
                                  ROOT_DEPTH, seL4_AllRights);
        return err;
    }
    if ((err = tarea_obj(t, seL4_NotificationObject, 0, &n)) != seL4_NoError)
        return err;
    err = seL4_TCB_BindNotification(tcb, n);
    if (err == seL4_NoError)
        err = seL4_CNode_Move(t->cnode, GEN_SLOT_NOTIFY(tid), t->cnode_bits, seL4_CapInitThreadCNode, n, ROOT_DEPTH);
    if (err == seL4_NoError)
        slot_free(n);
    else
        tarea_soltar(n);
    return err;
}

/*
 * Reuse of a stopped slot (Spec S10, R9; D-208, step 5): the same TCB,
 * vCPU, caps, stacks and IPC buffer, nothing of their identity or state.
 * The IPC buffer is zeroed through a copy of its frame cap, the registers
 * are written again and the priority is the new one. Slot 1 (Spec S13, R1;
 * D-251, 2) enters through kal42_thread_entry too, not _start, so the
 * initialization of the task does not run again; its stack starts below the
 * initial page of sel4runtime (pila_inicial), which is not reused.
 */
static enum os_status hilo_reutilizar(struct tarea *t, uint32_t tid, uint32_t prio)
{
    struct sel4arch_context regs;
    struct hilo *h = &t->hilos[tid];
    seL4_Error err;
    uint8_t *v;
    unsigned i;

    err = seL4_CNode_Copy(seL4_CapInitThreadCNode, tmp, ROOT_DEPTH, t->scratch, h->ipc, SCRATCH_BITS,
                          seL4_AllRights);
    if (err != seL4_NoError)
        return error_de(err);
    if ((v = ventana_abrir(tmp)) == NULL) {
        seL4_CNode_Delete(seL4_CapInitThreadCNode, tmp, ROOT_DEPTH);
        return OS_NO_MEMORY;
    }
    for (i = 0; i < ELF_PAGE; i++)
        v[i] = 0;
    ventana_cerrar(tmp);
    seL4_CNode_Delete(seL4_CapInitThreadCNode, tmp, ROOT_DEPTH);
    err = sel4arch_thread_regs(&regs, t->thread_entry,
                               tid == 1 ? KAL42_STACK_TOP(tid) - ELF_PAGE : KAL42_STACK_TOP(tid), tid);
    if (err == seL4_NoError)
        err = sel4arch_thread_write(h->tcb, &regs);
    if (err == seL4_NoError)
        err = seL4_TCB_SetPriority(h->tcb, seL4_CapInitThreadTCB, prio);
    if (err != seL4_NoError)
        return error_de(err);
    h->detenido = 0;
    return OS_OK;
}

enum os_status hilo_crear(struct tarea *t, uint32_t tid, uint32_t prio)
{
    struct sel4arch_context regs;
    seL4_CPtr tcb, ipc;
    seL4_Word ipc_idx;
    uint64_t rsp;
    seL4_Error err;

    if (tid >= GEN_MAX_THREADS || (tid > 1 && t->thread_entry == 0))
        return OS_INVALID_ARGUMENT;
    if (t->hilos[tid].creado && t->hilos[tid].detenido) {
        if (t->thread_entry == 0)
            return OS_INVALID_ARGUMENT;   /* slot 1 of a task without kal42_thread_entry */
        return hilo_reutilizar(t, tid, prio);
    }
    if (t->hilos[tid].creado)
        return OS_ALREADY_EXISTS;
    if ((err = tarea_obj(t, seL4_TCBObject, 0, &tcb)) != seL4_NoError)
        return error_de(err);
    if ((err = frame_nuevo(t, &ipc)) != seL4_NoError) {
        tarea_soltar(tcb);
        return error_de(err);
    }
    err = mapear(t, t->vspace, ipc, KAL42_IPC_BUFFER(tid), RIGHTS_RW);
    if (err == seL4_NoError)
        err = crear_pila(t, tid, &rsp);
    if (err == seL4_NoError)
        err = notificacion(t, tid, tcb);
    if (err == seL4_NoError)
        err = acunar_endpoints(t, tid);
    if (err == seL4_NoError)
        err = seL4_TCB_Configure(tcb, GEN_SLOT_FAULT(tid), t->cnode,
                                 seL4_CNode_CapData_new(0, seL4_WordBits - t->cnode_bits).words[0], t->vspace, 0,
                                 KAL42_IPC_BUFFER(tid), ipc);
    if (err == seL4_NoError)
        err = seL4_TCB_SetPriority(tcb, seL4_CapInitThreadTCB, prio);
    if (err == seL4_NoError && t->kind == GEN_KIND_OS2 && arch_guest_supported())
        err = arch_guest_thread_bind(t, tid, tcb);
    if (err == seL4_NoError)
        err = sel4arch_thread_regs(&regs, tid <= 1 ? t->entry : t->thread_entry, rsp, tid);
    if (err == seL4_NoError)
        err = sel4arch_thread_write(tcb, &regs);
    ipc_idx = t->scratch_next;
    if (err == seL4_NoError)
        err = tarea_guardar(t, ipc);
    else
        tarea_soltar(ipc);
    if (err != seL4_NoError) {
        kal42_puts("S3 crear hilo: error de seL4 ");
        kal42_put_dec(err);
        kal42_puts("\n");
        tarea_soltar(tcb);
        return error_de(err);
    }
    t->hilos[tid].creado = 1;
    t->hilos[tid].detenido = 0;
    t->hilos[tid].tcb = tcb;
    t->hilos[tid].ipc = ipc_idx;
    return OS_OK;
}

enum os_status hilo_arrancar(struct tarea *t, uint32_t tid)
{
    if (tid >= GEN_MAX_THREADS || !t->hilos[tid].creado)
        return OS_INVALID_ARGUMENT;
    return seL4_TCB_Resume(t->hilos[tid].tcb) == seL4_NoError ? OS_OK : OS_INVALID_ARGUMENT;
}

/* --- Termination ------------------------------------------------------------------- */

void tarea_suspender(struct tarea *t)
{
    unsigned i;

    for (i = 0; i < GEN_MAX_THREADS; i++) {
        if (t->hilos[i].creado)
            seL4_TCB_Suspend(t->hilos[i].tcb);
    }
}

/* Cancels the pending sends in ep with badge (CancelBadgedSends requires all rights). */
static void cancelar(seL4_CPtr ep, seL4_Word badge)
{
    if (seL4_CNode_Mint(seL4_CapInitThreadCNode, tmp, ROOT_DEPTH, seL4_CapInitThreadCNode, ep, ROOT_DEPTH,
                        seL4_AllRights, badge) != seL4_NoError)
        return;
    seL4_CNode_CancelBadgedSends(seL4_CapInitThreadCNode, tmp, ROOT_DEPTH);
    seL4_CNode_Delete(seL4_CapInitThreadCNode, tmp, ROOT_DEPTH);
}

/* Cancels the pending sends of thread tid of t with each of its badges (D-58, D-123). */
static void cancelar_hilo(struct tarea *t, uint32_t tid)
{
    uint32_t id = id_badge(t);
    unsigned i;

    cancelar(root_ep, KAL42_BADGE(GEN_KIND_FAULT, id, tid));
    if (GEN_ROOT_CLIENTS & GEN_CLIENT(t->kind))
        cancelar(root_ep, KAL42_BADGE(t->kind, id, tid));
    for (i = 0; i < GEN_BOOT_NSERVERS; i++) {
        if (gen_boot_servers[i].clients & GEN_CLIENT(t->kind))
            cancelar(servidores[i].ep, KAL42_BADGE(t->kind, id, tid));
    }
}

enum os_status hilo_detener(struct tarea *t, uint32_t tid)
{
    struct hilo *h;

    /* Thread 1 too since Spec S13, R1 (D-251, 1). */
    if (tid == 0 || tid >= GEN_MAX_THREADS || !t->hilos[tid].creado || t->hilos[tid].detenido || t->quieta)
        return OS_INVALID_ARGUMENT;
    h = &t->hilos[tid];
    seL4_TCB_Suspend(h->tcb);
    cancelar_hilo(t, tid);
    /*
     * Its notification is emptied through a copy of its cap (D-25): nothing
     * reaches the next thread. A receive on a notification bound to another
     * TCB is a cap fault in seL4 17.0.0 (src/api/syscall.c, handleRecv), so it
     * is unbound for the poll and bound again.
     */
    if (seL4_CNode_Copy(seL4_CapInitThreadCNode, tmp, ROOT_DEPTH, t->cnode, GEN_SLOT_NOTIFY(tid), t->cnode_bits,
                        seL4_AllRights) == seL4_NoError) {
        if (seL4_TCB_UnbindNotification(h->tcb) == seL4_NoError) {
            seL4_Poll(tmp, NULL);
            seL4_TCB_BindNotification(h->tcb, tmp);
        }
        seL4_CNode_Delete(seL4_CapInitThreadCNode, tmp, ROOT_DEPTH);
    }
    h->detenido = 1;
    return OS_OK;
}

/*
 * Spec H10, H10d (D-348, 4): the notification of the thread lives in the
 * CNode of the task, so it is signalled through a copy of its cap, as
 * hilo_detener empties it.
 */
enum os_status hilo_avisar(struct tarea *t, uint32_t tid)
{
    if (tid == 0 || tid >= GEN_MAX_THREADS || !t->hilos[tid].creado || t->hilos[tid].detenido || t->quieta)
        return OS_INVALID_ARGUMENT;
    if (seL4_CNode_Copy(seL4_CapInitThreadCNode, tmp, ROOT_DEPTH, t->cnode, GEN_SLOT_NOTIFY(tid), t->cnode_bits,
                        seL4_AllRights) != seL4_NoError)
        return OS_INTERNAL;
    seL4_Signal(tmp);
    seL4_CNode_Delete(seL4_CapInitThreadCNode, tmp, ROOT_DEPTH);
    return OS_OK;
}

void tarea_quiesce(struct tarea *t)
{
    uint32_t tid;

    tarea_suspender(t);
    for (tid = 0; tid < GEN_MAX_THREADS; tid++) {
        if (t->hilos[tid].creado)
            cancelar_hilo(t, tid);
    }
    t->quieta = 1;
}

void tarea_destruir(struct tarea *t)
{
    /* A procid of this task stops being valid: the generation grows (D-132). */
    if (t->srv == NULL && t->pid != 0 && t->pid < GEN_MAX_TASKS)
        generaciones[t->pid]++;
    liberar(t);
}
