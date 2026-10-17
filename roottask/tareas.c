/*
 * Tareas e hilos de la root task (Spec S3, R4 a R7). Ver tareas.h.
 *
 * Todo objeto de una tarea sale de su Untyped propio (D-54): CNode, VSpace,
 * tablas, TCB, vCPU, notificaciones, frames y raíz de la EPT. Las caps que la
 * root task debe invocar más tarde (CNode, VSpace, EPT y TCB) quedan en
 * ranuras suyas; el resto (frames y tablas ya mapeados, vCPU) se mueve a un
 * CNode auxiliar de la tarea que solo tiene la root task. Destruir la tarea es
 * revocar su Untyped.
 */

#include <sel4/sel4.h>
#include <sel4/arch/mapping.h>
#include <sel4runtime/auxv.h>

#include "alloc.h"
#include "cpio.h"
#include "elf.h"
#include "os2sel4_boot.h"
#include "tareas.h"

#define SCRATCH_BITS 11
#define SCRATCH_SLOTS (1u << SCRATCH_BITS)

/* Ventana de la root task para escribir en frames de otras tareas. */
#define VENTANA 0x0000008000000000ull

/* Niveles de una búsqueda fallida al mapear (bits que faltaban resolver). */
#define NIVEL_PML4 39
#define NIVEL_PDPT 30
#define NIVEL_PD 21

#define RIGHTS_CLIENTE seL4_CapRights_new(1, 0, 0, 1)   /* escribir y responder: seL4_Call */
#define RIGHTS_RO seL4_CapRights_new(0, 0, 1, 0)
#define RIGHTS_RW seL4_CapRights_new(0, 0, 1, 1)

struct servidor servidores[GEN_BOOT_NSERVERS];
seL4_CPtr root_ep;
const uint8_t *cpio_base;
uint64_t cpio_len;

static struct tarea procesos[GEN_MAX_TASKS];
static uint32_t generaciones[GEN_MAX_TASKS];   /* por índice de PID (D-132) */
static uint32_t ultimo_pid;
static seL4_CPtr tmp;   /* ranura temporal de la root task */

/*
 * Estado neutro de un error de seL4 (D-128): sin memoria, o INTERNAL para
 * cualquier otro, que no depende de los argumentos de quien llama (D-92;
 * decisión 28 de S8).
 */
static enum os_status error_de(seL4_Error e)
{
    return e == seL4_NotEnoughMemory ? OS_NO_MEMORY : OS_INTERNAL;
}

/* --- Ranuras y objetos ------------------------------------------------------- */

static void soltar(seL4_CPtr s)
{
    if (s != 0) {
        seL4_CNode_Delete(seL4_CapInitThreadCNode, s, ROOT_DEPTH);
        slot_free(s);
    }
}

/* Crea un objeto en el Untyped de la tarea, en una ranura nueva de la root task. */
static seL4_Error obj(struct tarea *t, seL4_Word type, seL4_Word size_bits, seL4_CPtr *dest)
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

/* Mueve la cap de la ranura s al CNode auxiliar de la tarea. */
static seL4_Error guardar(struct tarea *t, seL4_CPtr s)
{
    seL4_Error err;

    if (t->scratch_next >= SCRATCH_SLOTS) {
        soltar(s);
        return seL4_NotEnoughMemory;
    }
    err = seL4_CNode_Move(t->scratch, t->scratch_next, SCRATCH_BITS, seL4_CapInitThreadCNode, s, ROOT_DEPTH);
    if (err != seL4_NoError) {
        soltar(s);
        return err;
    }
    t->scratch_next++;
    slot_free(s);
    return seL4_NoError;
}

/* --- Mapeo ---------------------------------------------------------------------- */

/*
 * Mapea frame en vspace. Crea las tablas que falten: de la tarea t, o del
 * Untyped de la root task si t es NULL (ventana propia).
 */
static seL4_Error mapear(struct tarea *t, seL4_CPtr vspace, seL4_CPtr frame, uint64_t vaddr, seL4_CapRights_t r)
{
    int intentos;

    for (intentos = 0; intentos < 4; intentos++) {
        seL4_Error err = seL4_X86_Page_Map(frame, vspace, vaddr, r, seL4_X86_Default_VMAttributes);
        seL4_Word nivel, tipo;
        seL4_CPtr tabla = 0;

        if (err != seL4_FailedLookup)
            return err;
        nivel = seL4_MappingFailedLookupLevel();
        tipo = nivel == NIVEL_PML4 ? seL4_X86_PDPTObject
             : nivel == NIVEL_PDPT ? seL4_X86_PageDirectoryObject
                                   : seL4_X86_PageTableObject;
        if (t != NULL) {
            err = obj(t, tipo, 0, &tabla);
        } else {
            tabla = slot_alloc();
            err = tabla == 0 ? seL4_NotEnoughMemory : ut_retype(tipo, 0, seL4_PageBits, tabla);
        }
        if (err != seL4_NoError)
            return err;
        if (tipo == seL4_X86_PDPTObject)
            err = seL4_X86_PDPT_Map(tabla, vspace, vaddr, seL4_X86_Default_VMAttributes);
        else if (tipo == seL4_X86_PageDirectoryObject)
            err = seL4_X86_PageDirectory_Map(tabla, vspace, vaddr, seL4_X86_Default_VMAttributes);
        else
            err = seL4_X86_PageTable_Map(tabla, vspace, vaddr, seL4_X86_Default_VMAttributes);
        if (err != seL4_NoError) {
            soltar(tabla);
            return err;
        }
        if (t != NULL && (err = guardar(t, tabla)) != seL4_NoError)
            return err;
    }
    return seL4_FailedLookup;
}

/* Mapea frame en la ventana de la root task. Devuelve el puntero o NULL. */
static uint8_t *ventana_abrir(seL4_CPtr frame)
{
    return mapear(NULL, seL4_CapInitThreadVSpace, frame, VENTANA, RIGHTS_RW) == seL4_NoError ? (uint8_t *)VENTANA
                                                                                              : NULL;
}

static void ventana_cerrar(seL4_CPtr frame)
{
    seL4_X86_Page_Unmap(frame);
}

/* Frame nuevo (en cero) de la tarea. */
static seL4_Error frame_nuevo(struct tarea *t, seL4_CPtr *f)
{
    return obj(t, seL4_X86_4K, 0, f);
}

int tareas_init(void)
{
    tmp = slot_alloc();
    return tmp != 0 ? 0 : -1;
}

/* --- Tabla de tareas ------------------------------------------------------------ */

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

/* Id que va en el badge de la tarea: el PID, o el id del servidor (D-55). */
static uint32_t id_badge(const struct tarea *t)
{
    return t->srv != NULL ? t->srv->id : t->pid;
}

/* --- Creación ------------------------------------------------------------------- */

/* Libera lo que la tarea tenga creado y devuelve su Untyped (también en errores). */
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
    slot_free(t->ept);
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

static seL4_Error escribir_pagina_arranque(struct tarea *t)
{
    struct os2sel4_boot *b;
    seL4_CPtr f;
    seL4_Error err = frame_nuevo(t, &f);

    if (err != seL4_NoError)
        return err;
    b = (struct os2sel4_boot *)ventana_abrir(f);
    if (b == NULL) {
        soltar(f);
        return seL4_NotEnoughMemory;
    }
    b->version = OS2SEL4_BOOT_VERSION;
    b->kind = t->kind;
    b->pid = t->pid;
    b->server_id = t->srv != NULL ? t->srv->id : 0;
    b->max_threads = GEN_MAX_THREADS;
    b->pool_first_slot = t->pool_first_slot;
    b->pool_count = t->pool_count;
    b->pool_bytes = t->pool_bytes;
    b->bootfs_base = t->bootfs_size != 0 ? OS2SEL4_BOOTFS_BASE : 0;
    b->bootfs_size = t->bootfs_size;
    b->guest_window = t->kind == GEN_KIND_OS2 ? OS2SEL4_GUEST_WINDOW : 0;
    ventana_cerrar(f);
    /* La tarea recibe en la ranura 3 una copia sin mapear. */
    err = seL4_CNode_Copy(t->cnode, GEN_SLOT_BOOT, t->cnode_bits, seL4_CapInitThreadCNode, f, ROOT_DEPTH, RIGHTS_RO);
    if (err == seL4_NoError)
        err = mapear(t, t->vspace, f, OS2SEL4_BOOT_PAGE, RIGHTS_RO);
    if (err != seL4_NoError) {
        soltar(f);
        return err;
    }
    return guardar(t, f);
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
                    soltar(f);
                    return seL4_NotEnoughMemory;
                }
                for (b = 0; b < fill.n; b++)
                    v[fill.dst + b] = t->elf[fill.src + b];
                ventana_cerrar(f);
            }
            err = mapear(t, t->vspace, f, pag, (s->flags & ELF_PF_W) ? RIGHTS_RW : RIGHTS_RO);
            if (err != seL4_NoError) {
                soltar(f);
                return err;
            }
            if ((err = guardar(t, f)) != seL4_NoError)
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
        return OS_NOT_FOUND;            /* sin esa entrada en el CPIO */
    if (elf_plan(e.data, e.size, OS2SEL4_ELF_BASE, OS2SEL4_ELF_END, &info) != ELF_OK)
        return OS_INVALID_ARGUMENT;     /* ELF inválido */
    t->elf = e.data;
    t->elf_len = e.size;
    t->nombre = e.name;
    t->nombre_len = (uint32_t)e.name_len;
    t->entry = info.entry;
    t->phoff = info.phoff;
    t->phnum = info.phnum;
    if (!elf_symbol(e.data, e.size, "os2sel4_thread_entry", &t->thread_entry))
        t->thread_entry = 0;

    t->cnode_bits = t->srv != NULL ? t->srv->cnode_bits : GEN_CNODE_BITS;
    t->ut_bits = t->srv != NULL ? t->srv->untyped_bits : GEN_TASK_UNTYPED_BITS;
    t->ut = task_ut_get(t->ut_bits);
    if (t->ut == 0)
        return OS_NO_MEMORY;
    t->viva = 1;
    if ((err = obj(t, seL4_CapTableObject, t->cnode_bits, &t->cnode)) != seL4_NoError ||
        (err = obj(t, seL4_X64_PML4Object, 0, &t->vspace)) != seL4_NoError ||
        (err = obj(t, seL4_CapTableObject, SCRATCH_BITS, &t->scratch)) != seL4_NoError ||
        (err = seL4_X86_ASIDPool_Assign(seL4_CapInitThreadASIDPool, t->vspace)) != seL4_NoError)
        goto fallo;
#ifdef CONFIG_VTX
    if (t->kind == GEN_KIND_OS2) {
        if ((err = obj(t, seL4_X86_EPTPML4Object, 0, &t->ept)) != seL4_NoError ||
            (err = seL4_X86_ASIDPool_Assign(seL4_CapInitThreadASIDPool, t->ept)) != seL4_NoError)
            goto fallo;
    }
#endif
    /* Ranura 1: el CNode con la guarda que lo resuelve con CPtr de 64 bits. */
    err = seL4_CNode_Mint(t->cnode, GEN_SLOT_CNODE, t->cnode_bits, seL4_CapInitThreadCNode, t->cnode, ROOT_DEPTH,
                          seL4_AllRights, seL4_CNode_CapData_new(0, seL4_WordBits - t->cnode_bits).words[0]);
    if (err == seL4_NoError)
        err = seL4_CNode_Copy(t->cnode, GEN_SLOT_VSPACE, t->cnode_bits, seL4_CapInitThreadCNode, t->vspace,
                              ROOT_DEPTH, seL4_AllRights);
    if (err == seL4_NoError)
        err = escribir_pagina_arranque(t);
    if (err == seL4_NoError)
        err = cargar_segmentos(t, &info);
    if (err != seL4_NoError)
        goto fallo;
    return OS_OK;

fallo:
    os2sel4_puts("S3 crear: error de seL4 ");
    os2sel4_put_dec(err);
    os2sel4_puts("\n");
    liberar(t);
    return error_de(err);
}

enum os_status proceso_crear(uint32_t kind, int duena_root, const char *image, uint32_t image_len, uint32_t *pid)
{
    struct servidor *mem = servidor_pool();
    uint32_t nuevo = pid_alloc();
    enum os_status st;
    struct tarea *t;
    seL4_Error err = seL4_NoError;

    if (nuevo == 0)
        return OS_QUOTA_EXCEEDED;       /* sin PID libre */
    t = &procesos[nuevo];
    t->kind = kind;
    t->duena_root = duena_root;
    st = tarea_crear(t, image, image_len);
    if (st != 0)
        return st;
    if (mem != NULL) {
        err = seL4_CNode_Copy(mem->t.cnode, GEN_SLOT_PROC_VSPACE(nuevo), mem->t.cnode_bits, seL4_CapInitThreadCNode,
                              t->vspace, ROOT_DEPTH, seL4_AllRights);
        if (err == seL4_NoError && t->ept != 0)
            err = seL4_CNode_Copy(mem->t.cnode, GEN_SLOT_EPT(nuevo), mem->t.cnode_bits, seL4_CapInitThreadCNode,
                                  t->ept, ROOT_DEPTH, seL4_AllRights);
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
    seL4_CPtr c = slot_alloc();
    seL4_Error err;

    if (c == 0)
        return OS_NO_MEMORY;
    err = seL4_CNode_Copy(seL4_CapInitThreadCNode, c, ROOT_DEPTH, seL4_CapInitThreadCNode, frame, ROOT_DEPTH,
                          RIGHTS_RO);
    if (err != seL4_NoError) {
        slot_free(c);
        return error_de(err);
    }
    if ((err = mapear(t, t->vspace, c, vaddr, RIGHTS_RO)) != seL4_NoError) {
        soltar(c);
        return error_de(err);
    }
    return guardar(t, c) == seL4_NoError ? OS_OK : OS_NO_MEMORY;
}

/* --- Hilos ------------------------------------------------------------------------ */

/*
 * Pila inicial de sel4runtime (hilos 0 y 1) en la página superior de la pila:
 * argc, argv, envp y auxv, con el nombre y una copia de la tabla de programa.
 * Devuelve el RSP.
 */
static uint64_t pila_inicial(const struct tarea *t, uint32_t tid, uint8_t *pag)
{
    uint64_t base = OS2SEL4_STACK_TOP(tid) - ELF_PAGE, off = ELF_PAGE, argv0, phdr;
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
    v[n++] = 0;           /* envp vacío */
    v[n++] = AT_PHDR;
    v[n++] = phdr;
    v[n++] = AT_PHENT;
    v[n++] = 56;
    v[n++] = AT_PHNUM;
    v[n++] = t->phnum;
    v[n++] = AT_PAGESZ;
    v[n++] = ELF_PAGE;
    v[n++] = AT_SEL4_IPC_BUFFER_PTR;
    v[n++] = OS2SEL4_IPC_BUFFER(tid);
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

    *rsp = OS2SEL4_STACK_TOP(tid);
    for (pag = OS2SEL4_STACK(tid); pag < OS2SEL4_STACK_TOP(tid); pag += ELF_PAGE) {
        seL4_CPtr f;

        if ((err = frame_nuevo(t, &f)) != seL4_NoError)
            return err;
        if (tid <= 1 && pag + ELF_PAGE == OS2SEL4_STACK_TOP(tid)) {
            uint8_t *v = ventana_abrir(f);

            if (v == NULL) {
                soltar(f);
                return seL4_NotEnoughMemory;
            }
            *rsp = pila_inicial(t, tid, v);
            ventana_cerrar(f);
        }
        if ((err = mapear(t, t->vspace, f, pag, RIGHTS_RW)) != seL4_NoError) {
            soltar(f);
            return err;
        }
        if ((err = guardar(t, f)) != seL4_NoError)
            return err;
    }
    return seL4_NoError;
}

/* Endpoints del hilo: fallos y servidores cuyo clients incluye el tipo de la tarea. */
static seL4_Error acunar_endpoints(struct tarea *t, uint32_t tid)
{
    uint32_t id = id_badge(t);
    seL4_Error err;
    unsigned i;

    err = seL4_CNode_Mint(t->cnode, GEN_SLOT_FAULT(tid), t->cnode_bits, seL4_CapInitThreadCNode, root_ep, ROOT_DEPTH,
                          RIGHTS_CLIENTE, OS2SEL4_BADGE(GEN_KIND_FAULT, id, tid));
    if (err != seL4_NoError)
        return err;
    if (GEN_ROOT_CLIENTS & GEN_CLIENT(t->kind)) {
        err = seL4_CNode_Mint(t->cnode, GEN_SLOT_SERVER(tid, GEN_ROOT_ID), t->cnode_bits, seL4_CapInitThreadCNode,
                              root_ep, ROOT_DEPTH, RIGHTS_CLIENTE, OS2SEL4_BADGE(t->kind, id, tid));
        if (err != seL4_NoError)
            return err;
    }
    for (i = 0; i < GEN_BOOT_NSERVERS; i++) {
        if (!(gen_boot_servers[i].clients & GEN_CLIENT(t->kind)))
            continue;
        err = seL4_CNode_Mint(t->cnode, GEN_SLOT_SERVER(tid, gen_boot_servers[i].id), t->cnode_bits,
                              seL4_CapInitThreadCNode, servidores[i].ep, ROOT_DEPTH, RIGHTS_CLIENTE,
                              OS2SEL4_BADGE(t->kind, id, tid));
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
        /* Servidor: la notificación original es de la root task (avisos de fallo). */
        n = servidor_por_id(t->srv->id)->ntfn;
        err = seL4_TCB_BindNotification(tcb, n);
        if (err == seL4_NoError)
            err = seL4_CNode_Copy(t->cnode, GEN_SLOT_NOTIFY(tid), t->cnode_bits, seL4_CapInitThreadCNode, n,
                                  ROOT_DEPTH, seL4_AllRights);
        return err;
    }
    if ((err = obj(t, seL4_NotificationObject, 0, &n)) != seL4_NoError)
        return err;
    err = seL4_TCB_BindNotification(tcb, n);
    if (err == seL4_NoError)
        err = seL4_CNode_Move(t->cnode, GEN_SLOT_NOTIFY(tid), t->cnode_bits, seL4_CapInitThreadCNode, n, ROOT_DEPTH);
    if (err == seL4_NoError)
        slot_free(n);
    else
        soltar(n);
    return err;
}

enum os_status hilo_crear(struct tarea *t, uint32_t tid, uint32_t prio)
{
    seL4_UserContext regs;
    seL4_CPtr tcb, ipc;
    uint64_t rsp;
    seL4_Error err;
    unsigned i;

    if (tid >= GEN_MAX_THREADS || (tid > 1 && t->thread_entry == 0))
        return OS_INVALID_ARGUMENT;
    if (t->hilos[tid].creado)
        return OS_ALREADY_EXISTS;
    if ((err = obj(t, seL4_TCBObject, 0, &tcb)) != seL4_NoError)
        return error_de(err);
    if ((err = frame_nuevo(t, &ipc)) != seL4_NoError) {
        soltar(tcb);
        return error_de(err);
    }
    err = mapear(t, t->vspace, ipc, OS2SEL4_IPC_BUFFER(tid), RIGHTS_RW);
    if (err == seL4_NoError)
        err = crear_pila(t, tid, &rsp);
    if (err == seL4_NoError)
        err = notificacion(t, tid, tcb);
    if (err == seL4_NoError)
        err = acunar_endpoints(t, tid);
    if (err == seL4_NoError)
        err = seL4_TCB_Configure(tcb, GEN_SLOT_FAULT(tid), t->cnode,
                                 seL4_CNode_CapData_new(0, seL4_WordBits - t->cnode_bits).words[0], t->vspace, 0,
                                 OS2SEL4_IPC_BUFFER(tid), ipc);
    if (err == seL4_NoError)
        err = seL4_TCB_SetPriority(tcb, seL4_CapInitThreadTCB, prio);
#ifdef CONFIG_VTX
    if (err == seL4_NoError && t->kind == GEN_KIND_OS2) {
        seL4_CPtr vcpu;

        err = obj(t, seL4_X86_VCPUObject, 0, &vcpu);
        if (err == seL4_NoError) {
            err = seL4_X86_VCPU_SetTCB(vcpu, tcb);
            if (err == seL4_NoError)
                err = seL4_TCB_SetEPTRoot(tcb, t->ept);
            /* Copia para el monitor (D-95); la original queda en el CNode auxiliar. */
            if (err == seL4_NoError)
                err = seL4_CNode_Copy(t->cnode, GEN_SLOT_VCPU(tid), t->cnode_bits, seL4_CapInitThreadCNode, vcpu,
                                      ROOT_DEPTH, seL4_AllRights);
            if (err == seL4_NoError)
                err = guardar(t, vcpu);
            else
                soltar(vcpu);
        }
    }
#endif
    if (err == seL4_NoError) {
        uint8_t *p = (uint8_t *)&regs;

        for (i = 0; i < sizeof regs; i++)
            p[i] = 0;
        regs.rip = tid <= 1 ? t->entry : t->thread_entry;
        regs.rsp = rsp;
        regs.rdi = tid;
        err = seL4_TCB_WriteRegisters(tcb, 0, 0, sizeof regs / sizeof(seL4_Word), &regs);
    }
    if (err == seL4_NoError)
        err = guardar(t, ipc);
    else
        soltar(ipc);
    if (err != seL4_NoError) {
        os2sel4_puts("S3 crear hilo: error de seL4 ");
        os2sel4_put_dec(err);
        os2sel4_puts("\n");
        soltar(tcb);
        return error_de(err);
    }
    t->hilos[tid].creado = 1;
    t->hilos[tid].tcb = tcb;
    return OS_OK;
}

enum os_status hilo_arrancar(struct tarea *t, uint32_t tid)
{
    if (tid >= GEN_MAX_THREADS || !t->hilos[tid].creado)
        return OS_INVALID_ARGUMENT;
    return seL4_TCB_Resume(t->hilos[tid].tcb) == seL4_NoError ? OS_OK : OS_INVALID_ARGUMENT;
}

/* --- Terminación ------------------------------------------------------------------- */

void tarea_suspender(struct tarea *t)
{
    unsigned i;

    for (i = 0; i < GEN_MAX_THREADS; i++) {
        if (t->hilos[i].creado)
            seL4_TCB_Suspend(t->hilos[i].tcb);
    }
}

/* Cancela los envíos pendientes en ep con badge (CancelBadgedSends exige todos los derechos). */
static void cancelar(seL4_CPtr ep, seL4_Word badge)
{
    if (seL4_CNode_Mint(seL4_CapInitThreadCNode, tmp, ROOT_DEPTH, seL4_CapInitThreadCNode, ep, ROOT_DEPTH,
                        seL4_AllRights, badge) != seL4_NoError)
        return;
    seL4_CNode_CancelBadgedSends(seL4_CapInitThreadCNode, tmp, ROOT_DEPTH);
    seL4_CNode_Delete(seL4_CapInitThreadCNode, tmp, ROOT_DEPTH);
}

void tarea_quiesce(struct tarea *t)
{
    uint32_t id = id_badge(t), tid;
    unsigned i;

    tarea_suspender(t);
    for (tid = 0; tid < GEN_MAX_THREADS; tid++) {
        if (!t->hilos[tid].creado)
            continue;
        cancelar(root_ep, OS2SEL4_BADGE(GEN_KIND_FAULT, id, tid));
        if (GEN_ROOT_CLIENTS & GEN_CLIENT(t->kind))
            cancelar(root_ep, OS2SEL4_BADGE(t->kind, id, tid));
        for (i = 0; i < GEN_BOOT_NSERVERS; i++) {
            if (gen_boot_servers[i].clients & GEN_CLIENT(t->kind))
                cancelar(servidores[i].ep, OS2SEL4_BADGE(t->kind, id, tid));
        }
    }
    t->quieta = 1;
}

void tarea_destruir(struct tarea *t)
{
    /* Un procid de esta tarea deja de valer: la generación crece (D-132). */
    if (t->srv == NULL && t->pid != 0 && t->pid < GEN_MAX_TASKS)
        generaciones[t->pid]++;
    liberar(t);
}
