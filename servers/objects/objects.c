/*
 * objects server (Spec S8, R6; D-111, D-113, D-119, D-122 to D-124). Owner of
 * one handle table per process (tabla.c). install, proc_exit and stats belong
 * to the personality; query, close and open (Spec S12, D-256), to the
 * calling process (badge). Every
 * reference is registered in the owner server with objref synchronously: an
 * entry is published only after the owner accepts the add and freed only
 * after it accepts the drop; otherwise it stays, so the close or the
 * proclife.exit can be repeated (D-198, BUG-002). A single thread and one request at a time; no
 * objref implementer calls objects while serving it, so the call cannot
 * deadlock in a cycle (D-119).
 * Unexpected errors are logged on COM2 with «objetos: ».
 *
 * Spec H7, R3: dup and inherit (D-287) install with the same objref.add; every
 * entry keeps the word of the personality (D-294), which this server copies
 * through the masks of the caller and never interprets.
 *
 * With OS2_OBJECTS_MEDIDA (image h9bn only; Spec H9, «H9b», «Measurements»;
 * D-324), the cycles of the TSC that objects.open waits in objref.open of a
 * path of /disk are recorded and written on COM2 («objects: medida») when the
 * process that made them ends.
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_objects_demux.h"
#include "gen_proclife_demux.h"
#include "gen_objref_client.h"
#include "gen_task_client.h"
#include "kal42_boot.h"
#include "srvloop.h"
#include "tabla.h"
#ifdef OS2_OBJECTS_MEDIDA
#include "clock.h"

#define MEDIDAS_MAX 64u

static uint64_t medidas[MEDIDAS_MAX];
static uint32_t n_medidas, perdidas;

/* 1 if the name of objref.open is a path of the volume disk. */
static int de_disco(const uint8_t *name, uint32_t len)
{
    static const char prefijo[] = "/disk/";
    uint32_t i;

    if (len < sizeof prefijo - 1u)
        return 0;
    for (i = 0; i < sizeof prefijo - 1u; i++) {
        if (name[i] != (uint8_t)prefijo[i])
            return 0;
    }
    return 1;
}

static void medidas_escribir(void)
{
    uint32_t i;

    if (n_medidas == 0 && perdidas == 0)
        return;
    for (i = 0; i < n_medidas; i++) {
        kal42_puts("objects: medida op=open espera_ciclos=");
        kal42_put_dec(medidas[i]);
        kal42_puts("\n");
    }
    kal42_puts("objects: medida fin muestras=");
    kal42_put_dec(n_medidas);
    kal42_puts(" perdidas=");
    kal42_put_dec(perdidas);
    kal42_puts("\n");
    n_medidas = 0;
    perdidas = 0;
}
#endif

#define DERECHOS 0xFu   /* READ, WRITE, SEEK and QUERY; the rest, reserved */

static struct tabla_proc procs[GEN_MAX_TASKS];
static struct tabla_ent ents[GEN_MAX_TASKS * GEN_MAX_HANDLES];
static struct tabla tabla;

static void registrar(const char *que, uint32_t a, uint32_t b)
{
    kal42_puts("objetos: ");
    kal42_puts(que);
    kal42_puts(" ");
    kal42_put_dec(a);
    kal42_puts(" ");
    kal42_put_dec(b);
    kal42_puts("\n");
}

/* --- Permissions ----------------------------------------------------------------------- */

static int es_personalidad(const struct gen_caller *c)
{
    return c->kind == GEN_KIND_SERVER && c->tid == 0 && GEN_SERVER_PERSONALITY != 0 &&
           c->pid == GEN_SERVER_PERSONALITY;
}

/* PID index of an OS/2 thread or a native process; a server has no table. */
static int es_proceso(const struct gen_caller *c)
{
    return c->kind == GEN_KIND_OS2 || c->kind == GEN_KIND_NATIVE;
}

/* The owner implements objref (servers.toml, implements; D-125). */
static int dueno_valido(uint32_t owner)
{
    return owner < 32 && (GEN_IMPLEMENTS_OBJREF & (1u << owner)) != 0;
}

/* --- Operations ------------------------------------------------------------------------ */

static void deshacer_apertura(os_procid_t proc, os_handle_t h, uint32_t owner);

/*
 * The add of a reserved entry h of proc towards (owner, obj, rights): it is
 * published with attrs if the owner accepts and cancelled if it rejects. An
 * invalid reply leaves it unknown whether the owner registered the
 * reference, so it is treated as possibly registered and its drop is
 * requested, as for an open (BUG-013; D-287, 2): the entry is cancelled if
 * the owner accepts the drop, and stays pending with its owner for
 * proclife.exit otherwise (BUG-002). The statuses are those of install.
 */
static enum os_status agregar(os_procid_t proc, os_handle_t h, uint32_t owner, os_objid_t obj, uint32_t rights,
                              uint32_t attrs)
{
    enum os_status st = gen_objref_add(owner, proc, h, obj, rights);

    switch (st) {
    case OS_OK:
        tabla_publicar(&tabla, proc, h, owner, obj, rights, attrs);
        return OS_OK;
    case OS_NOT_FOUND:
    case OS_ACCESS_DENIED:
    case OS_QUOTA_EXCEEDED:
        tabla_cancelar(&tabla, proc, h);
        return st;
    default:
        registrar("objref.add sin respuesta válida del dueño", owner, st);
        deshacer_apertura(proc, h, owner);
        return OS_INTERNAL;
    }
}

enum os_status kal42_ipc_objects_install(const struct gen_caller *caller, os_procid_t proc, uint32_t index,
                                         uint32_t owner, os_objid_t obj, uint32_t rights, uint32_t attrs,
                                         os_handle_t *h)
{
    enum os_status st;

    if (!es_personalidad(caller))
        return OS_ACCESS_DENIED;
    if (!dueno_valido(owner) || (rights & ~DERECHOS) != 0)
        return OS_INVALID_ARGUMENT;
    if ((st = tabla_reservar(&tabla, proc, index, h)) != OS_OK)
        return st;
    return agregar(proc, *h, owner, obj, rights, attrs);
}

enum os_status kal42_ipc_objects_query(const struct gen_caller *caller, uint32_t index, os_handle_t *h, uint32_t *owner,
                                       uint32_t *rights, uint32_t *attrs)
{
    const struct tabla_ent *e;
    enum os_status st;

    if (!es_proceso(caller))
        return OS_NOT_FOUND;
    if ((st = tabla_consultar(&tabla, caller->pid, index, &e, h)) != OS_OK)
        return st;
    *owner = e->owner;
    *rights = e->rights;
    *attrs = e->attrs;
    return OS_OK;
}

/* Close of h in the table of pid: objref.drop on its owner, then the entry is freed. */
static enum os_status cerrar(uint32_t pid, os_handle_t h)
{
    const struct tabla_ent *e;
    enum os_status st;
    uint32_t owner;

    if ((st = tabla_validar(&tabla, pid, h, &e)) != OS_OK)
        return st;
    owner = e->owner;
    st = gen_objref_drop(owner, tabla.p[pid].proc, h);
    if (st != OS_OK) {
        registrar("objref.drop sin respuesta válida del dueño", owner, st);
        return OS_INTERNAL;   /* the entry stays: the close can be repeated */
    }
    tabla_liberar(&tabla, pid, h);
    return OS_OK;
}

enum os_status kal42_ipc_objects_close(const struct gen_caller *caller, os_handle_t h)
{
    if (!es_proceso(caller))
        return OS_NOT_FOUND;
    return cerrar(caller->pid, h);
}

/* Only an OS/2 process sets the word of its own entries (D-294, 2). */
enum os_status kal42_ipc_objects_set_attrs(const struct gen_caller *caller, uint32_t index, uint32_t mask,
                                           uint32_t value)
{
    if (caller->kind != GEN_KIND_OS2)
        return OS_ACCESS_DENIED;
    return tabla_fijar_attrs(&tabla, caller->pid, index, mask, value);
}

/*
 * dup (D-287, 4): the copy of an occupied entry of the calling process. An
 * occupied exact target is closed first, as close does; the copy is then
 * installed with objref.add on the owner, like install.
 */
enum os_status kal42_ipc_objects_dup(const struct gen_caller *caller, uint32_t index, uint32_t target, uint32_t clear,
                                     os_handle_t *h)
{
    const struct tabla_ent *e;
    os_handle_t fuente, viejo;
    os_procid_t proc;
    uint32_t owner, rights, attrs;
    os_objid_t obj;
    enum os_status st;

    if (!es_proceso(caller))
        return OS_NOT_FOUND;
    st = tabla_consultar(&tabla, caller->pid, index, &e, &fuente);
    if (st == OS_NOT_FOUND)
        return st;
    if (st != OS_OK)
        return OS_INVALID_HANDLE;   /* a source out of range is an invalid handle too */
    if (target != TABLA_MENOR_LIBRE && target >= tabla.max_handles)
        return OS_INVALID_ARGUMENT;
    if (target == index) {
        *h = fuente;
        return OS_OK;
    }
    owner = e->owner;
    obj = e->obj;
    rights = e->rights;
    attrs = e->attrs & ~clear;
    proc = tabla.p[caller->pid].proc;
    if (target != TABLA_MENOR_LIBRE && tabla_consultar(&tabla, caller->pid, target, &e, &viejo) == OS_OK &&
        (st = cerrar(caller->pid, viejo)) != OS_OK)
        return st;
    if ((st = tabla_reservar(&tabla, proc, target, h)) != OS_OK)
        return st;
    return agregar(proc, *h, owner, obj, rights, attrs);
}

/*
 * Undoes an inherit that failed: objref.drop of the entries already installed
 * in the table of child, which is then deleted. If an owner does not accept
 * the drop, its entries and the table stay, and the proclife.exit of the child
 * repeats the drop (BUG-002). An entry left pending by agregar (BUG-013) also
 * keeps the table for proclife.exit.
 */
static enum os_status deshacer_herencia(struct tabla_proc *tp)
{
    enum os_status st = OS_OK;
    uint32_t k;

    for (k = 0; k < tabla.max_handles; k++) {
        os_handle_t hk = os_handle_make(k, tp->e[k].gen);
        uint32_t i = os_procid_index(tp->proc);
        enum os_status r;

        if (tp->e[k].estado == TABLA_PENDIENTE) {
            st = OS_INTERNAL;   /* an add without a valid reply whose drop failed (BUG-013) */
            continue;
        }
        if (tp->e[k].estado != TABLA_OCUPADA)
            continue;
        r = gen_objref_drop(tp->e[k].owner, tp->proc, hk);
        if (r != OS_OK) {
            registrar("objref.drop sin respuesta válida del dueño", tp->e[k].owner, r);
            st = OS_INTERNAL;
            continue;
        }
        tabla_liberar(&tabla, i, hk);
    }
    if (st == OS_OK)
        tabla_borrar(&tabla, tp);
    return st;
}

/*
 * inherit (D-287; D-294, 3): the table of child, created here, gets every
 * occupied entry of parent whose word has no bit of exclude, with the same
 * index and the word & ~clear. All or nothing (D-287, 2).
 */
enum os_status kal42_ipc_objects_inherit(const struct gen_caller *caller, os_procid_t parent, os_procid_t child,
                                         uint32_t exclude, uint32_t clear)
{
    struct tabla_proc *tp, *tc;
    enum os_status st;
    os_handle_t h;
    uint32_t k;

    if (!es_personalidad(caller))
        return OS_ACCESS_DENIED;
    if ((tp = tabla_de(&tabla, parent)) == 0)
        return OS_NOT_FOUND;
    if ((st = tabla_crear(&tabla, child)) != OS_OK)
        return st;
    tc = tabla_de(&tabla, child);
    for (k = 0; k < tabla.max_handles; k++) {
        const struct tabla_ent *e = &tp->e[k];

        if (e->estado != TABLA_OCUPADA || (e->attrs & exclude) != 0)
            continue;
        if ((st = tabla_reservar(&tabla, child, k, &h)) == OS_OK)
            st = agregar(child, h, e->owner, e->obj, e->rights, e->attrs & ~clear);
        if (st != OS_OK) {
            enum os_status d = deshacer_herencia(tc);

            return d != OS_OK ? d : st;
        }
    }
    return OS_OK;
}

/*
 * An open that failed after the owner may have taken the reference (OK with
 * reserved rights, or an invalid reply): the owner is told to drop it (a
 * drop of an unknown handle changes nothing). If the drop fails, the entry
 * stays pending with its owner for proclife.exit (BUG-002).
 */
static void deshacer_apertura(os_procid_t proc, os_handle_t h, uint32_t owner)
{
    enum os_status st = gen_objref_drop(owner, proc, h);

    if (st == OS_OK) {
        tabla_cancelar(&tabla, proc, h);
        return;
    }
    tabla_pendiente(&tabla, proc, h, owner);
    registrar("objref.drop sin respuesta válida del dueño", owner, st);
}

/*
 * Spec S12, R2 (D-256): open for the calling process (badge), as close. The
 * procid is the one of the live table of the PID index of the badge; the
 * open parameters go to the owner without being read here. The entry is
 * published only after the owner accepts, and cancelled if it rejects; with
 * OK but rights out of range, or an invalid reply, the open is undone.
 */
enum os_status kal42_ipc_objects_open(const struct gen_caller *caller, uint32_t owner, uint32_t disposition, uint32_t mode,
                                      os_size_t cbfile, uint32_t refuse_attrs, uint32_t attrs,
                                      const uint8_t *name, uint32_t name_len, os_handle_t *h, uint32_t *action)
{
    os_procid_t proc;
    os_objid_t obj = os_objid(0);
    uint32_t rights = 0;
    enum os_status st;

    if (!es_proceso(caller) || caller->pid >= tabla.max_procs || !tabla.p[caller->pid].viva)
        return OS_NOT_FOUND;
    if (!dueno_valido(owner))
        return OS_INVALID_ARGUMENT;
    proc = tabla.p[caller->pid].proc;
    if ((st = tabla_reservar(&tabla, proc, TABLA_MENOR_LIBRE, h)) != OS_OK)
        return st;
#ifdef OS2_OBJECTS_MEDIDA
    {
        uint64_t t = clock_arch_counter();

        st = gen_objref_open(owner, proc, *h, disposition, mode, cbfile, refuse_attrs, name, name_len, &obj,
                             &rights, action);
        t = clock_arch_counter() - t;
        if (de_disco(name, name_len)) {
            if (n_medidas < MEDIDAS_MAX)
                medidas[n_medidas++] = t;
            else
                perdidas++;
        }
    }
#else
    st = gen_objref_open(owner, proc, *h, disposition, mode, cbfile, refuse_attrs, name, name_len, &obj, &rights,
                         action);
#endif
    switch (st) {
    case OS_OK:
        if ((rights & ~DERECHOS) != 0) {
            registrar("objref.open con derechos reservados", owner, rights);
            deshacer_apertura(proc, *h, owner);
            return OS_INTERNAL;
        }
        /* A native process gets the word in 0 (D-294, 1). */
        tabla_publicar(&tabla, proc, *h, owner, obj, rights, caller->kind == GEN_KIND_OS2 ? attrs : 0);
        return OS_OK;
    case OS_INVALID_ARGUMENT:
    case OS_ACCESS_DENIED:
    case OS_NOT_FOUND:
    case OS_ALREADY_EXISTS:
    case OS_BUSY:
    case OS_NO_MEMORY:
    case OS_QUOTA_EXCEEDED:
    case OS_NOT_SUPPORTED:
    case OS_NAME_RANGE:   /* Spec H9, H9b R3: the error path of the PFS (D-332, 3) */
    case OS_NO_VOLUME:
    case OS_CORRUPT:
    case OS_IO_ERROR:
    case OS_INVALID_NAME:   /* Spec H9, H9c R2 (D-334, 1, 2 and 9), passed on since H9c R3 */
    case OS_DIRECTORY_FULL:
    case OS_PATH_NOT_FOUND:   /* Spec H10, H10b: a directory of the path is missing (D-344, 3) */
        tabla_cancelar(&tabla, proc, *h);
        return st;   /* the owner rejected the open */
    default:
        registrar("objref.open sin respuesta válida del dueño", owner, st);
        deshacer_apertura(proc, *h, owner);
        return OS_INTERNAL;
    }
}

/*
 * Spec H7, R4 (D-295, 1): an object with two ends for the calling process
 * (badge), as open. The two lowest free indices are reserved (h_r, then h_w)
 * and the owner creates the object with both references. All or nothing: a
 * reservation or a rejection of the owner cancels both reservations (the
 * owner keeps nothing, objref.create_pair); OK with rights out of range, or
 * an invalid reply, drops both references (deshacer_apertura, as open).
 */
enum os_status kal42_ipc_objects_create_pair(const struct gen_caller *caller, uint32_t owner, os_size_t size,
                                             uint32_t attrs_r, uint32_t attrs_w, os_handle_t *h_r, os_handle_t *h_w)
{
    os_procid_t proc;
    os_objid_t obj = os_objid(0);
    uint32_t rights_r = 0, rights_w = 0;
    enum os_status st;

    if (!es_proceso(caller) || caller->pid >= tabla.max_procs || !tabla.p[caller->pid].viva)
        return OS_NOT_FOUND;
    if (!dueno_valido(owner))
        return OS_INVALID_ARGUMENT;
    proc = tabla.p[caller->pid].proc;
    if ((st = tabla_reservar(&tabla, proc, TABLA_MENOR_LIBRE, h_r)) != OS_OK)
        return st;
    if ((st = tabla_reservar(&tabla, proc, TABLA_MENOR_LIBRE, h_w)) != OS_OK) {
        tabla_cancelar(&tabla, proc, *h_r);
        return st;
    }
    st = gen_objref_create_pair(owner, proc, *h_r, *h_w, size, &obj, &rights_r, &rights_w);
    switch (st) {
    case OS_OK:
        if (((rights_r | rights_w) & ~DERECHOS) != 0) {
            registrar("objref.create_pair con derechos reservados", owner, rights_r | rights_w);
            deshacer_apertura(proc, *h_w, owner);
            deshacer_apertura(proc, *h_r, owner);
            return OS_INTERNAL;
        }
        /* A native process gets the words in 0 (D-294, 1). */
        tabla_publicar(&tabla, proc, *h_r, owner, obj, rights_r, caller->kind == GEN_KIND_OS2 ? attrs_r : 0);
        tabla_publicar(&tabla, proc, *h_w, owner, obj, rights_w, caller->kind == GEN_KIND_OS2 ? attrs_w : 0);
        return OS_OK;
    case OS_INVALID_ARGUMENT:
    case OS_NO_MEMORY:
    case OS_QUOTA_EXCEEDED:
    case OS_NOT_SUPPORTED:
        tabla_cancelar(&tabla, proc, *h_w);
        tabla_cancelar(&tabla, proc, *h_r);
        return st;   /* the owner rejected the creation and kept nothing */
    default:
        registrar("objref.create_pair sin respuesta válida del dueño", owner, st);
        deshacer_apertura(proc, *h_w, owner);
        deshacer_apertura(proc, *h_r, owner);
        return OS_INTERNAL;
    }
}

/*
 * objref.drop_all on every owner of proc. The entries of an owner are freed
 * when it accepts; the table is deleted only when every owner accepted, so a
 * retry from proc (D-198) repeats only the failed ones. NOT_FOUND: no table.
 */
static enum os_status salida(os_procid_t proc)
{
    struct tabla_proc *tp;
    uint32_t owners[32], n, i;
    enum os_status st = OS_OK;

    if ((tp = tabla_de(&tabla, proc)) == 0)
        return OS_NOT_FOUND;
    n = tabla_duenos(tp, GEN_MAX_HANDLES, owners, sizeof owners / sizeof owners[0]);
    for (i = 0; i < n; i++) {
        enum os_status r = gen_objref_drop_all(owners[i], proc);

        if (r != OS_OK) {
            registrar("objref.drop_all sin respuesta válida del dueño", owners[i], r);
            st = OS_INTERNAL;
        } else {
            tabla_soltar_dueno(&tabla, tp, owners[i]);
        }
    }
    if (st == OS_OK)
        tabla_borrar(&tabla, tp);
    return st;
}

/* proclife.exit (Spec S9; D-198): only proc (checked by the demultiplexer); idempotent. */
enum os_status kal42_ipc_proclife_exit(const struct gen_caller *caller, os_procid_t proc)
{
    enum os_status st = salida(proc);

    (void)caller;
#ifdef OS2_OBJECTS_MEDIDA
    medidas_escribir();
#endif
    return st == OS_NOT_FOUND ? OS_OK : st;
}

enum os_status kal42_ipc_objects_stats(const struct gen_caller *caller, uint32_t *used, uint32_t *n)
{
    if (!es_personalidad(caller))
        return OS_ACCESS_DENIED;
    *used = tabla.usados;
    *n = tabla.procs;
    return OS_OK;
}

#ifdef GEN_CHECK_STATUS
/* An undeclared status is a test failure (D-128). */
void gen_status_undeclared(uint32_t label, uint32_t status)
{
    registrar("estado no declarado", label, status);
}
#endif

static const struct srv_service servicios[] = {
    { 8, gen_objects_demux },
    { 13, gen_proclife_demux },
};

int main(void)
{
    tabla_init(&tabla, procs, ents, GEN_MAX_TASKS, GEN_MAX_HANDLES);
    gen_task_ready();
    srv_loop(servicios, sizeof servicios / sizeof servicios[0]);
}
