/*
 * Root task de os2sel4 (D-09, D-12). Imprime la línea de humo de S1 (y, en B,
 * corre la sonda VT-x). En la imagen S3 (OS2SEL4_IMAGE_S3) arranca los
 * servidores y los procesos de arranque del CPIO y atiende task y fallos
 * (Spec S3, R5).
 */

#include <sel4/sel4.h>
#include <sel4runtime.h>

#include "debug.h"
#include "vtx_probe.h"

#ifdef OS2SEL4_IMAGE_S3
#include "alloc.h"
#include "gen_boot_table.h"
#include "os2sel4_boot.h"
#include "servicio.h"
#include "tareas.h"

extern const uint8_t _cpio_archive[];
extern const uint8_t _cpio_archive_end[];
extern const char __executable_start[];

static void detener(const char *motivo) __attribute__((noreturn));
static void detener(const char *motivo)
{
    os2sel4_puts("S3 arranque detenido: ");
    os2sel4_puts(motivo);
    os2sel4_puts("\n");
    for (;;)
        seL4_TCB_Suspend(seL4_CapInitThreadTCB);
}

static uint32_t largo(const char *s)
{
    uint32_t n = 0;

    while (s[n] != '\0')
        n++;
    return n;
}

static uint32_t porcentaje_pool(void)
{
    unsigned i;

    for (i = 0; i < GEN_BOOT_NSERVERS; i++) {
        if (gen_boot_servers[i].pool_percent != 0)
            return gen_boot_servers[i].pool_percent;
    }
    return 0;
}

/* Mapea el CPIO en solo lectura en el servidor con bootfs (D-53). */
static void mapear_bootfs(seL4_BootInfo *bi, struct tarea *t)
{
    uint64_t off;

    for (off = 0; off < cpio_len; off += 4096) {
        uint64_t pag = (uint64_t)(cpio_base + off) - (uint64_t)__executable_start;

        if (tarea_mapear_copia(t, bi->userImageFrames.start + pag / 4096, OS2SEL4_BOOTFS_BASE + off) != 0)
            detener("no se pudo mapear el bootfs");
    }
}

/* Crea, configura y arranca el servidor i; vuelve cuando llama a task.ready. */
static void arrancar_servidor(seL4_BootInfo *bi, unsigned i)
{
    const struct gen_boot_server *srv = &gen_boot_servers[i];
    struct tarea *t = &servidores[i].t;
    unsigned k;

    t->kind = GEN_KIND_SERVER;
    t->srv = srv;
    if (srv->pool_percent != 0) {
        t->pool_first_slot = GEN_SLOT_POOL(0);
        t->pool_count = alloc_pool_count();
        t->pool_bytes = alloc_pool_bytes();
    }
    if (srv->bootfs)
        t->bootfs_size = cpio_len;
    if (tarea_crear(t, srv->elf, largo(srv->elf)) != 0) {
        os2sel4_puts(srv->elf);
        detener(": no se pudo crear el servidor");
    }
    if (seL4_CNode_Copy(t->cnode, GEN_SLOT_ENDPOINT, t->cnode_bits, seL4_CapInitThreadCNode, servidores[i].ep,
                        ROOT_DEPTH, seL4_AllRights) != seL4_NoError)
        detener("endpoint del servidor");
    if (srv->has_ioports &&
        seL4_X86_IOPortControl_Issue(seL4_CapIOPortControl, srv->ioport_first, srv->ioport_last, t->cnode,
                                     GEN_SLOT_IOPORT, t->cnode_bits) != seL4_NoError)
        detener("puertos E/S");
    if (srv->pool_percent != 0) {
        for (k = 0; k < alloc_pool_count(); k++) {
            if (seL4_CNode_Move(t->cnode, GEN_SLOT_POOL(k), t->cnode_bits, seL4_CapInitThreadCNode,
                                alloc_pool_cap(k), ROOT_DEPTH) != seL4_NoError)
                detener("pool de Untyped");
        }
    }
    if (srv->bootfs)
        mapear_bootfs(bi, t);
    /* Ranura 6 de memoria: VSpace de la personalidad (enmienda S5, D-82). */
    if ((srv->pool_percent != 0 || srv->personality) && copiar_vspace_personalidad() != seL4_NoError)
        detener("VSpace de la personalidad en memoria");
    if (hilo_crear(t, 0, srv->priority) != 0 || hilo_arrancar(t, 0) != 0)
        detener("hilo del servidor");
    servir(srv->id);
    os2sel4_puts("S3 servidor ");
    os2sel4_puts(srv->name);
    os2sel4_puts(" listo\n");
}

static void arranque_s3(seL4_BootInfo *bi)
{
    unsigned i;

    alloc_init(bi, porcentaje_pool());
    os2sel4_puts("S3 pool ");
    os2sel4_put_dec(alloc_pool_count());
    os2sel4_puts(" caps ");
    os2sel4_put_dec(alloc_pool_bytes());
    os2sel4_puts(" bytes (objetivo ");
    os2sel4_put_dec(alloc_pool_target());
    os2sel4_puts(")\n");
    if (porcentaje_pool() != 0 && alloc_pool_count() == 0)
        detener("pool vacío");

    cpio_base = _cpio_archive;
    cpio_len = (uint64_t)(_cpio_archive_end - _cpio_archive);
    if (((uint64_t)cpio_base & 0xFFF) != 0)
        detener("CPIO no alineado a 4 KB");
    if (tareas_init() != 0)
        detener("sin ranuras");

    /* Endpoint de la root task, y endpoint y notificación de cada servidor. */
    root_ep = slot_alloc();
    if (root_ep == 0 || ut_retype(seL4_EndpointObject, 0, seL4_EndpointBits, root_ep) != seL4_NoError)
        detener("endpoint de la root task");
    for (i = 0; i < GEN_BOOT_NSERVERS; i++) {
        servidores[i].ep = slot_alloc();
        servidores[i].ntfn = slot_alloc();
        if (servidores[i].ep == 0 || servidores[i].ntfn == 0 ||
            ut_retype(seL4_EndpointObject, 0, seL4_EndpointBits, servidores[i].ep) != seL4_NoError ||
            ut_retype(seL4_NotificationObject, 0, seL4_NotificationBits, servidores[i].ntfn) != seL4_NoError)
            detener("endpoints de los servidores");
    }
    if (servicio_init() != 0)
        detener("aviso de fallos");

    for (i = 0; i < GEN_BOOT_NSERVERS; i++)
        arrancar_servidor(bi, i);

    for (i = 0; gen_boot_tasks[i].name != 0; i++) {
        const struct gen_boot_task *bt = &gen_boot_tasks[i];
        uint32_t pid;

        if (proceso_crear(GEN_KIND_NATIVE, 1, bt->elf, largo(bt->elf), &pid) != 0 ||
            hilo_crear(tarea_de_pid(pid), 1, bt->priority) != 0 || hilo_arrancar(tarea_de_pid(pid), 1) != 0) {
            os2sel4_puts(bt->name);
            detener(": no se pudo lanzar el proceso de arranque");
        }
    }
    servir(0);
}
#endif

int main(void)
{
    seL4_BootInfo *bi = sel4runtime_bootinfo();
    seL4_Word untypeds = bi->untyped.end - bi->untyped.start;

    put_str("S1 OK " OS2SEL4_CONFIG " seL4=" OS2SEL4_KERNEL_VERSION " untypeds=");
    put_dec(untypeds);
    put_str("\n");

#ifdef CONFIG_VTX
    vtx_probe(bi);
#endif

#ifdef OS2SEL4_IMAGE_S3
    arranque_s3(bi);
#endif

    seL4_TCB_Suspend(seL4_CapInitThreadTCB);
    return 0;
}
