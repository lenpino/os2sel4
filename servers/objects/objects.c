/*
 * Servidor objects (Spec S8, R6; D-111, D-113, D-119, D-122 a D-124). Dueño
 * de una tabla de handles por proceso (tabla.c). install, proc_exit y stats
 * son de la personalidad; query y close, del proceso que llama (badge). Cada
 * referencia se registra en el servidor dueño con objref de forma síncrona:
 * una entrada se publica solo después de que el dueño acepta el add y se
 * libera solo después de que responde al drop. Un solo hilo y una petición a
 * la vez; ningún implementador de objref llama a objects al atenderlo, de
 * modo que la llamada no puede bloquearse en ciclo (D-119).
 * Los errores inesperados se registran en COM2 con «objetos: ».
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_objects_demux.h"
#include "gen_objref_client.h"
#include "gen_task_client.h"
#include "os2sel4_boot.h"
#include "srvloop.h"
#include "tabla.h"

#define DERECHOS 0xFu   /* READ, WRITE, SEEK y QUERY; los demás, reservados */

static struct tabla_proc procs[GEN_MAX_TASKS];
static struct tabla_ent ents[GEN_MAX_TASKS * GEN_MAX_HANDLES];
static struct tabla tabla;

static void registrar(const char *que, uint32_t a, uint32_t b)
{
    os2sel4_puts("objetos: ");
    os2sel4_puts(que);
    os2sel4_puts(" ");
    os2sel4_put_dec(a);
    os2sel4_puts(" ");
    os2sel4_put_dec(b);
    os2sel4_puts("\n");
}

/* --- Permisos ------------------------------------------------------------------------ */

static int es_personalidad(const struct gen_caller *c)
{
    return c->kind == GEN_KIND_SERVER && c->tid == 0 && GEN_SERVER_PERSONALITY != 0 &&
           c->pid == GEN_SERVER_PERSONALITY;
}

/* Índice de PID de un hilo OS/2 o un proceso nativo; un servidor no tiene tabla. */
static int es_proceso(const struct gen_caller *c)
{
    return c->kind == GEN_KIND_OS2 || c->kind == GEN_KIND_NATIVE;
}

/* El dueño implementa objref (servers.toml, implements; D-125). */
static int dueno_valido(uint32_t owner)
{
    return owner < 32 && (GEN_IMPLEMENTS_OBJREF & (1u << owner)) != 0;
}

/* --- Operaciones --------------------------------------------------------------------- */

enum os_status objects_install(const struct gen_caller *caller, os_procid_t proc, uint32_t index, uint32_t owner,
                               os_objid_t obj, uint32_t rights, os_handle_t *h)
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
        return st;   /* el dueño rechazó el add */
    default:
        tabla_cancelar(&tabla, proc, *h);
        registrar("objref.add sin respuesta válida del dueño", owner, st);
        return OS_INTERNAL;
    }
}

enum os_status objects_query(const struct gen_caller *caller, uint32_t index, os_handle_t *h, uint32_t *owner,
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

enum os_status objects_close(const struct gen_caller *caller, os_handle_t h)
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
    tabla_liberar(&tabla, caller->pid, h);
    if (st != OS_OK) {
        registrar("objref.drop sin respuesta válida del dueño", owner, st);
        return OS_INTERNAL;
    }
    return OS_OK;
}

enum os_status objects_proc_exit(const struct gen_caller *caller, os_procid_t proc)
{
    struct tabla_proc *tp;
    uint32_t owners[32], n, i;
    enum os_status st = OS_OK;

    if (!es_personalidad(caller))
        return OS_ACCESS_DENIED;
    if ((tp = tabla_de(&tabla, proc)) == 0)
        return OS_NOT_FOUND;
    n = tabla_duenos(tp, GEN_MAX_HANDLES, owners, sizeof owners / sizeof owners[0]);
    for (i = 0; i < n; i++) {
        enum os_status r = gen_objref_drop_all(owners[i], proc);

        if (r != OS_OK) {
            registrar("objref.drop_all sin respuesta válida del dueño", owners[i], r);
            st = OS_INTERNAL;
        }
    }
    tabla_borrar(&tabla, tp);
    return st;
}

enum os_status objects_stats(const struct gen_caller *caller, uint32_t *used, uint32_t *n)
{
    if (!es_personalidad(caller))
        return OS_ACCESS_DENIED;
    *used = tabla.usados;
    *n = tabla.procs;
    return OS_OK;
}

#ifdef GEN_CHECK_STATUS
/* Un estado no declarado es un fallo de la prueba (D-128). */
void gen_status_undeclared(uint32_t label, uint32_t status)
{
    registrar("estado no declarado", label, status);
}
#endif

static const struct srv_service servicios[] = {
    { 8, gen_objects_demux },
};

int main(void)
{
    tabla_init(&tabla, procs, ents, GEN_MAX_TASKS, GEN_MAX_HANDLES);
    gen_task_ready();
    srv_loop(servicios, sizeof servicios / sizeof servicios[0]);
}
