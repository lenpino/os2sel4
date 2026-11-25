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

enum os_status kal42_ipc_objects_install(const struct gen_caller *caller, os_procid_t proc, uint32_t index,
                                         uint32_t owner, os_objid_t obj, uint32_t rights, os_handle_t *h)
{
    enum os_status st;

    if (!es_personalidad(caller))
        return OS_ACCESS_DENIED;
    if (!dueno_valido(owner) || (rights & ~DERECHOS) != 0)
        return OS_INVALID_ARGUMENT;
    if ((st = tabla_reservar(&tabla, proc, index, h)) != OS_OK)
        return st;
    st = gen_objref_add(owner, proc, *h, obj, rights);
    switch (st) {
    case OS_OK:
        tabla_publicar(&tabla, proc, *h, owner, obj, rights);
        return OS_OK;
    case OS_NOT_FOUND:
    case OS_ACCESS_DENIED:
    case OS_QUOTA_EXCEEDED:
        tabla_cancelar(&tabla, proc, *h);
        return st;   /* the owner rejected the add */
    default:
        tabla_cancelar(&tabla, proc, *h);
        registrar("objref.add sin respuesta válida del dueño", owner, st);
        return OS_INTERNAL;
    }
}

enum os_status kal42_ipc_objects_query(const struct gen_caller *caller, uint32_t index, os_handle_t *h, uint32_t *owner,
                                       uint32_t *rights)
{
    const struct tabla_ent *e;
    enum os_status st;

    if (!es_proceso(caller))
        return OS_NOT_FOUND;
    if ((st = tabla_consultar(&tabla, caller->pid, index, &e, h)) != OS_OK)
        return st;
    *owner = e->owner;
    *rights = e->rights;
    return OS_OK;
}

enum os_status kal42_ipc_objects_close(const struct gen_caller *caller, os_handle_t h)
{
    const struct tabla_ent *e;
    enum os_status st;
    uint32_t owner;

    if (!es_proceso(caller))
        return OS_NOT_FOUND;
    if ((st = tabla_validar(&tabla, caller->pid, h, &e)) != OS_OK)
        return st;
    owner = e->owner;
    st = gen_objref_drop(owner, tabla.p[caller->pid].proc, h);
    if (st != OS_OK) {
        registrar("objref.drop sin respuesta válida del dueño", owner, st);
        return OS_INTERNAL;   /* the entry stays: the close can be repeated */
    }
    tabla_liberar(&tabla, caller->pid, h);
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
                                      os_size_t cbfile, const uint8_t *name, uint32_t name_len, os_handle_t *h,
                                      uint32_t *action)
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
    st = gen_objref_open(owner, proc, *h, disposition, mode, cbfile, name, name_len, &obj, &rights, action);
    switch (st) {
    case OS_OK:
        if ((rights & ~DERECHOS) != 0) {
            registrar("objref.open con derechos reservados", owner, rights);
            deshacer_apertura(proc, *h, owner);
            return OS_INTERNAL;
        }
        tabla_publicar(&tabla, proc, *h, owner, obj, rights);
        return OS_OK;
    case OS_INVALID_ARGUMENT:
    case OS_ACCESS_DENIED:
    case OS_NOT_FOUND:
    case OS_ALREADY_EXISTS:
    case OS_BUSY:
    case OS_NO_MEMORY:
    case OS_QUOTA_EXCEEDED:
    case OS_NOT_SUPPORTED:
        tabla_cancelar(&tabla, proc, *h);
        return st;   /* the owner rejected the open */
    default:
        registrar("objref.open sin respuesta válida del dueño", owner, st);
        deshacer_apertura(proc, *h, owner);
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
