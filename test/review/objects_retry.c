/* Exercise the real objects handlers with a transient owner failure. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "objref.h"
#define main objects_server_main
#include "../../servers/objects/objects.c"
#undef main

static unsigned drops;
static int fail_owner = 1;
static struct objref_tabla owner_table;
static struct objref_ent owner_entries[4];
static uint32_t current_generation[GEN_MAX_TASKS];
enum os_status gen_objref_drop(uint32_t server, os_procid_t proc, os_handle_t h)
{
    (void)server; (void)proc; (void)h;
    drops++;
    if (fail_owner)
        return OS_INTERNAL;
    objref_baja(&owner_table, proc, h);
    return OS_OK;
}
enum os_status gen_objref_drop_all(uint32_t server, os_procid_t proc)
{
    (void)server; (void)proc;
    drops++;
    if (fail_owner)
        return OS_INTERNAL;
    objref_baja_total(&owner_table, proc);
    return OS_OK;
}
void kal42_puts(const char *s) { (void)s; }
void kal42_put_dec(uint64_t v) { (void)v; }
int gen_objects_demux(const struct gen_caller *c, const struct gen_msg *req, struct gen_msg *rep)
{
    (void)c; (void)req; (void)rep;
    abort();
}
int gen_proclife_demux(const struct gen_caller *c, const struct gen_msg *req, struct gen_msg *rep)
{
    (void)c; (void)req; (void)rep;
    abort();
}

int main(int argc, char **argv)
{
    os_procid_t proc = os_procid_make(1, 0);
    os_handle_t h;
    struct gen_caller caller = { .kind = GEN_KIND_OS2, .pid = 1, .tid = 1 };
    enum os_status first, second;
    assert(argc == 2);
    tabla_init(&tabla, procs, ents, GEN_MAX_TASKS, GEN_MAX_HANDLES);
    objref_init(&owner_table, owner_entries, 4, current_generation, GEN_MAX_TASKS);
    assert(tabla_reservar(&tabla, proc, 0, &h) == OS_OK);
    tabla_publicar(&tabla, proc, h, 1, os_objid(1), 2);
    assert(objref_alta(&owner_table, proc, h, os_objid(1), 2) == OS_OK);
    int close_case = strcmp(argv[1], "close") == 0;
    first = close_case ? kal42_ipc_objects_close(&caller, h) : kal42_ipc_proclife_exit(&caller, proc);
    assert(first == OS_INTERNAL);
    fail_owner = 0;
    second = close_case ? kal42_ipc_objects_close(&caller, h) : kal42_ipc_proclife_exit(&caller, proc);
    os_objid_t object;
    enum os_status stale = objref_validar(&owner_table, 1, h, OBJREF_WRITE, &object);
    printf("case=%s first=%s retry=%s owner_calls=%u handles=%u owner_refs=%u stale_handle=%s\n",
           argv[1], os_status_name(first), os_status_name(second), drops, tabla.usados, owner_table.n,
           os_status_name(stale));
    fflush(stdout);
    assert(drops == 2);
    assert(second == OS_OK);
    assert(owner_table.n == 0);
    return 0;
}
