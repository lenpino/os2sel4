/*
 * os2sel4 root task (D-09, D-12). Prints the S1 smoke line (and runs the
 * probe of arch/; in B, VT-x). In the S3 image (OS2SEL4_IMAGE_S3) it starts the servers
 * and the boot processes of the CPIO and serves task and faults (Spec S3,
 * R5).
 */

#include <sel4/sel4.h>
#include <sel4runtime.h>

#include "arch.h"
#include "debug.h"

#ifdef OS2SEL4_IMAGE_S3
#include "alloc.h"
#include "gen_boot_table.h"
#include "kal42_boot.h"
#include "sel4arch.h"
#include "servicio.h"
#include "tareas.h"

extern const uint8_t _cpio_archive[];
extern const uint8_t _cpio_archive_end[];
extern const char __executable_start[];

static void detener(const char *motivo) __attribute__((noreturn));
static void detener(const char *motivo)
{
    kal42_puts("S3 arranque detenido: ");
    kal42_puts(motivo);
    kal42_puts("\n");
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

/* Maps the CPIO read-only in the server with bootfs (D-53). */
static void mapear_bootfs(seL4_BootInfo *bi, struct tarea *t)
{
    uint64_t off;

    for (off = 0; off < cpio_len; off += 4096) {
        uint64_t pag = (uint64_t)(cpio_base + off) - (uint64_t)__executable_start;

        if (tarea_mapear_copia(t, bi->userImageFrames.start + pag / 4096, KAL42_BOOTFS_BASE + off) != 0)
            detener("no se pudo mapear el bootfs");
    }
}

/*
 * Notification of every other server in the CNode of proc, with bit
 * KAL42_NOTIFY_PROC (Spec S9, D-197): proc tells an owner that one of its
 * processes ended without the owner asking.
 */
static void avisos_de_proc(struct tarea *t)
{
    unsigned k;

    for (k = 0; k < GEN_BOOT_NSERVERS; k++) {
        uint32_t id = gen_boot_servers[k].id;

        if (id == GEN_SERVER_PROC)
            continue;
        if (seL4_CNode_Mint(t->cnode, GEN_SLOT_NOTIFY_OWNER(id), t->cnode_bits, seL4_CapInitThreadCNode,
                            servidores[k].ntfn, ROOT_DEPTH, seL4_CapRights_new(0, 0, 0, 1),
                            KAL42_NOTIFY_PROC) != seL4_NoError)
            detener("avisos de proc");
    }
}

/*
 * Notification of every server that may call time.alarm in the CNode of
 * time, with bit KAL42_NOTIFY_ALARM (Spec SM, R1; D-218): time signals it
 * when the alarm of that server expires. The servers come from the callers of
 * the operation (alarm_client of the boot table).
 */
static void avisos_de_alarma(struct tarea *t)
{
    unsigned k;

    for (k = 0; k < GEN_BOOT_NSERVERS; k++) {
        if (!gen_boot_servers[k].alarm_client)
            continue;
        if (seL4_CNode_Mint(t->cnode, GEN_SLOT_NOTIFY_ALARM(gen_boot_servers[k].id), t->cnode_bits,
                            seL4_CapInitThreadCNode, servidores[k].ntfn, ROOT_DEPTH,
                            seL4_CapRights_new(0, 0, 0, 1), KAL42_NOTIFY_ALARM) != seL4_NoError)
            detener("avisos de alarma de time");
    }
}

/*
 * Notification of every server that may call text.break_subscribe in the
 * CNode of console, with bit KAL42_NOTIFY_BREAK (Spec H10, H10d; D-348, rule
 * 1 of section 2): console signals the subscribed one when it sees the break
 * key. The servers come from the callers of the operation (break_client of
 * the boot table).
 */
static void avisos_de_ruptura(struct tarea *t)
{
    unsigned k;

    for (k = 0; k < GEN_BOOT_NSERVERS; k++) {
        if (!gen_boot_servers[k].break_client)
            continue;
        if (seL4_CNode_Mint(t->cnode, GEN_SLOT_NOTIFY_BREAK(gen_boot_servers[k].id), t->cnode_bits,
                            seL4_CapInitThreadCNode, servidores[k].ntfn, ROOT_DEPTH,
                            seL4_CapRights_new(0, 0, 0, 1), KAL42_NOTIFY_BREAK) != seL4_NoError)
            detener("avisos de ruptura de console");
    }
}

/*
 * Handler of the interrupt of servers.toml in GEN_SLOT_IRQ of server i (Spec
 * ST): it signals the notification of the server with KAL42_NOTIFY_IRQ.
 */
static void dar_irq(const struct gen_boot_server *srv, unsigned i, struct tarea *t)
{
    seL4_CPtr irq = slot_alloc(), aviso = slot_alloc();

    if (irq == 0 || aviso == 0 || arch_irq_grant(srv->irq_ioapic, srv->irq_pin, irq) != seL4_NoError)
        detener("IRQ del servidor");
    if (seL4_CNode_Mint(seL4_CapInitThreadCNode, aviso, ROOT_DEPTH, seL4_CapInitThreadCNode, servidores[i].ntfn,
                        ROOT_DEPTH, seL4_CapRights_new(0, 0, 0, 1), KAL42_NOTIFY_IRQ) != seL4_NoError ||
        seL4_IRQHandler_SetNotification(irq, aviso) != seL4_NoError ||
        seL4_CNode_Move(t->cnode, GEN_SLOT_IRQ, t->cnode_bits, seL4_CapInitThreadCNode, irq, ROOT_DEPTH) !=
            seL4_NoError)
        detener("IRQ del servidor");
}

/*
 * Device memory of servers.toml (Spec H8, R3): the root task retypes the
 * frames of the range from the device Untyped that covers it and maps them,
 * uncached and read-write, at KAL42_DEVMEM_BASE of the server, in order. The
 * server never retypes (D-314 is only for the probe of R1).
 *
 * The frames of a device Untyped come out in address order from its
 * watermark (seL4 manual, Untyped_Retype). To reach the start of the range,
 * the root task retypes Untyped children of the largest power of two that is
 * aligned and fits, and keeps them: there are at most a few per range (for
 * 0xB8000 from 0x0: 512 KB, 128 KB, 64 KB and 32 KB). A range below the
 * watermark (taken by an earlier server) stops the boot.
 */
static seL4_Word devmem_marca[CONFIG_MAX_NUM_BOOTINFO_UNTYPED_CAPS];

static void dar_memoria_dispositivo(seL4_BootInfo *bi, const struct gen_boot_server *srv, struct tarea *t)
{
    uint64_t first = srv->devmem_first, last = srv->devmem_last, pos;
    seL4_Word i, n = bi->untyped.end - bi->untyped.start;

    for (i = 0; i < n; i++) {
        const seL4_UntypedDesc *d = &bi->untypedList[i];
        uint64_t fin = d->paddr + ((uint64_t)1 << d->sizeBits);

        if (d->isDevice && first >= d->paddr && last < fin)
            break;
    }
    if (i == n)
        detener("memoria de dispositivo: ningún Untyped de dispositivo cubre el rango");
    pos = bi->untypedList[i].paddr + devmem_marca[i];
    if (first < pos)
        detener("memoria de dispositivo: el rango ya está retipado");
    while (pos < first) {
        unsigned bits = seL4_PageBits;
        seL4_CPtr s = slot_alloc();

        /* The largest block aligned at pos that does not pass first. */
        while (bits < 63 && (pos & (((uint64_t)1 << (bits + 1)) - 1)) == 0 && pos + ((uint64_t)1 << (bits + 1)) <= first)
            bits++;
        if (s == 0 || seL4_Untyped_Retype(bi->untyped.start + i, seL4_UntypedObject, bits, seL4_CapInitThreadCNode,
                                          0, 0, s, 1) != seL4_NoError)
            detener("memoria de dispositivo: avance hasta el rango");
        pos += (uint64_t)1 << bits;
    }
    for (; pos <= last; pos += (uint64_t)1 << seL4_PageBits) {
        seL4_CPtr f = slot_alloc();

        if (f == 0 || seL4_Untyped_Retype(bi->untyped.start + i, sel4arch_frame_type(), 0, seL4_CapInitThreadCNode,
                                          0, 0, f, 1) != seL4_NoError)
            detener("memoria de dispositivo: frame");
        if (tarea_mapear_dispositivo(t, f, KAL42_DEVMEM_BASE + (pos - first)) != OS_OK)
            detener("memoria de dispositivo: mapeo");
    }
    devmem_marca[i] = pos - bi->untypedList[i].paddr;
    kal42_puts("S3 memoria de dispositivo ");
    kal42_puts(srv->name);
    kal42_puts(" ");
    kal42_put_hex(first);
    kal42_puts(" bytes=");
    kal42_put_dec(last + 1 - first);
    kal42_puts("\n");
}

/* Creates, configures and starts server i; returns when it calls task.ready. */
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
        kal42_puts(srv->elf);
        detener(": no se pudo crear el servidor");
    }
    if (seL4_CNode_Copy(t->cnode, GEN_SLOT_ENDPOINT, t->cnode_bits, seL4_CapInitThreadCNode, servidores[i].ep,
                        ROOT_DEPTH, seL4_AllRights) != seL4_NoError)
        detener("endpoint del servidor");
    for (k = 0; k < srv->n_ioports; k++) {
        if (arch_ioports_grant(srv->ioports[k].first, srv->ioports[k].last, t->cnode, GEN_SLOT_IOPORT_RANGE(k),
                               t->cnode_bits) != seL4_NoError)
            detener("puertos E/S");
    }
    if (srv->has_irq)
        dar_irq(srv, i, t);
    if (srv->has_devmem)
        dar_memoria_dispositivo(bi, srv, t);
    if (srv->pool_percent != 0) {
        for (k = 0; k < alloc_pool_count(); k++) {
            if (seL4_CNode_Move(t->cnode, GEN_SLOT_POOL(k), t->cnode_bits, seL4_CapInitThreadCNode,
                                alloc_pool_cap(k), ROOT_DEPTH) != seL4_NoError)
                detener("pool de Untyped");
        }
    }
    if (srv->bootfs)
        mapear_bootfs(bi, t);
    if (srv->id == GEN_SERVER_PROC)
        avisos_de_proc(t);
    if (srv->id == GEN_SERVER_TIME)
        avisos_de_alarma(t);
    if (srv->id == GEN_SERVER_CONSOLE)
        avisos_de_ruptura(t);
    /* Memory slot 6: VSpace of the personality (amendment S5, D-82). */
    if ((srv->pool_percent != 0 || srv->personality) && copiar_vspace_personalidad() != seL4_NoError)
        detener("VSpace de la personalidad en memoria");
    /* Spec S11 (D-222): memory maps the transfer windows in this server. */
    if (srv->window && copiar_vspace_ventana(&servidores[i]) != seL4_NoError)
        detener("VSpace del servidor con ventana en memoria");
    if (tarea_pilas_de_peticion(t) != seL4_NoError) {
        kal42_puts(srv->elf);
        detener(": no hay memoria para sus pilas de peticiones");
    }
    if (hilo_crear(t, 0, srv->priority) != 0 || hilo_arrancar(t, 0) != 0)
        detener("hilo del servidor");
    servir(srv->id);
    kal42_puts("S3 servidor ");
    kal42_puts(srv->name);
    kal42_puts(" listo\n");
}

static void arranque_s3(seL4_BootInfo *bi)
{
    unsigned i;

    alloc_init(bi, porcentaje_pool());
    kal42_puts("S3 pool ");
    kal42_put_dec(alloc_pool_count());
    kal42_puts(" caps ");
    kal42_put_dec(alloc_pool_bytes());
    kal42_puts(" bytes (objetivo ");
    kal42_put_dec(alloc_pool_target());
    kal42_puts(")\n");
    if (porcentaje_pool() != 0 && alloc_pool_count() == 0)
        detener("pool vacío");

    cpio_base = _cpio_archive;
    cpio_len = (uint64_t)(_cpio_archive_end - _cpio_archive);
    if (((uint64_t)cpio_base & 0xFFF) != 0)
        detener("CPIO no alineado a 4 KB");
    if (tareas_init(arch_counter_mhz(bi)) != 0)
        detener("sin ranuras o sin página de hora");

    /* Endpoint of the root task, and endpoint and notification of every server. */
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

    /* The root task creates only servers: proc launches the boot_task entries (Spec S9, D-197). */
    servicio_arranque_terminado();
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

    arch_probe(bi);

#ifdef OS2SEL4_IMAGE_S3
    arranque_s3(bi);
#endif

    seL4_TCB_Suspend(seL4_CapInitThreadTCB);
    return 0;
}
