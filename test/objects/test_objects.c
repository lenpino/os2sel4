/*
 * Host tests of servers/objects/objects.c (Spec S12, R2; D-256): objects.open
 * with a fake objref, and that install, close and proclife.exit (drop_all)
 * keep their behavior. objects.c is compiled as it is, with an empty
 * <sel4/sel4.h> (stub/), its main renamed and the objref clients replaced by
 * the fakes of this file.
 */

#include <setjmp.h>
#include <string.h>

#include "gen_cspace.h"
#include "gen_objects_demux.h"
#include "gen_proclife_demux.h"
#include "prueba.h"
#include "srvloop.h"

int prueba_fallas;
int prueba_checks;

int objects_main(void);

#define DUENO_ARCHIVOS 9u   /* files in idl/servers.toml */
#define DUENO_CONSOLA 3u

/* --- Fakes of the environment of the server --------------------------------------- */

static jmp_buf salida_bucle;

void srv_loop(const struct srv_service *services, unsigned n)
{
    (void)services;
    (void)n;
    longjmp(salida_bucle, 1);
}

enum os_status gen_task_ready(void) { return OS_OK; }
uint32_t gen_max_bytes(void) { return GEN_MAX_BYTES; }
void kal42_puts(const char *s) { (void)s; }
void kal42_put_dec(uint64_t n) { (void)n; }
void kal42_put_hex(uint64_t n) { (void)n; }

/* --- Fake objref of the owners ------------------------------------------------------ */

static struct {
    unsigned n_add, n_drop, n_drop_all, n_open;
    uint32_t server, flags, mode;
    os_procid_t proc;
    os_handle_t h;
    uint64_t cbfile;
    uint8_t name[300];
    uint32_t name_len;
    uint32_t drop_all_servers[8];
} ult;

static enum os_status open_st = OS_OK, add_st = OS_OK, drop_st = OS_OK, drop_all_st = OS_OK;
static uint32_t open_rights = 0xFu, open_action = 2;
static uint64_t open_obj = 5;

enum os_status gen_objref_add(uint32_t server, os_procid_t proc, os_handle_t h, os_objid_t obj, uint32_t rights)
{
    (void)obj;
    (void)rights;
    ult.n_add++;
    ult.server = server;
    ult.proc = proc;
    ult.h = h;
    return add_st;
}

enum os_status gen_objref_drop(uint32_t server, os_procid_t proc, os_handle_t h)
{
    ult.n_drop++;
    ult.server = server;
    ult.proc = proc;
    ult.h = h;
    return drop_st;
}

enum os_status gen_objref_drop_all(uint32_t server, os_procid_t proc)
{
    if (ult.n_drop_all < 8)
        ult.drop_all_servers[ult.n_drop_all] = server;
    ult.n_drop_all++;
    ult.proc = proc;
    return server == DUENO_ARCHIVOS ? drop_all_st : OS_OK;
}

enum os_status gen_objref_open(uint32_t server, os_procid_t proc, os_handle_t h, uint32_t flags, uint32_t mode,
                               os_size_t cbfile, const void *name, uint32_t name_len, os_objid_t *obj,
                               uint32_t *rights, uint32_t *action)
{
    ult.n_open++;
    ult.server = server;
    ult.proc = proc;
    ult.h = h;
    ult.flags = flags;
    ult.mode = mode;
    ult.cbfile = os_size_v(cbfile);
    ult.name_len = name_len < sizeof ult.name ? name_len : sizeof ult.name;
    memcpy(ult.name, name, ult.name_len);
    *obj = os_objid(open_obj);
    *rights = open_rights;
    *action = open_action;
    return open_st;
}

/* --- Helpers ------------------------------------------------------------------------ */

static const struct gen_caller personalidad = { GEN_KIND_SERVER, GEN_SERVER_PERSONALITY, 0 };
static const struct gen_caller proceso = { GEN_KIND_OS2, 3, 1 };      /* PID index 3, thread 1 */
static const struct gen_caller nativo = { GEN_KIND_NATIVE, 3, 2 };
static const struct gen_caller otro = { GEN_KIND_OS2, 4, 1 };         /* PID index 4, no table */
static const struct gen_caller servidor = { GEN_KIND_SERVER, GEN_SERVER_CONSOLE, 0 };
static const struct gen_caller de_proc = { GEN_KIND_SERVER, GEN_SERVER_PROC, 0 };

static os_procid_t P;   /* PID index 3, generation 7: the one of the table */

/* A fresh objects with the table of P and the handles 0 to 2 of the console (D-126). */
static void preparar(void)
{
    os_handle_t h;
    uint32_t i;

    open_st = add_st = drop_st = drop_all_st = OS_OK;
    if (setjmp(salida_bucle) == 0)
        objects_main();
    P = os_procid_make(3, 7);
    for (i = 0; i < 3; i++)
        CHECK_EQ(kal42_ipc_objects_install(&personalidad, P, i, DUENO_CONSOLA, os_objid(1), 0xAu, &h), OS_OK);
    memset(&ult, 0, sizeof ult);
    open_rights = 0xFu;
    open_action = 2;
    open_obj = 5;
}

static enum os_status abrir(const struct gen_caller *c, uint32_t owner, os_handle_t *h, uint32_t *accion)
{
    static const char nombre[] = "C:\\HITO5.DAT";

    return kal42_ipc_objects_open(c, owner, 0x12u, 0x42u, os_size(100), (const uint8_t *)nombre,
                                  (uint32_t)sizeof nombre - 1, h, accion);
}

/* --- objects.open (D-256) ------------------------------------------------------------- */

static void abre_y_publica(void)
{
    os_handle_t h = os_handle(0), hq;
    uint32_t accion = 0, owner, rights;

    preparar();
    CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_OK);
    /* Identity from the authenticated context: the procid of the table of the badge. */
    CHECK_EQ(ult.n_open, 1);
    CHECK_EQ(ult.server, DUENO_ARCHIVOS);
    CHECK_EQ(os_procid_v(ult.proc), os_procid_v(P));
    /* The lowest free index, reserved before the call: the handle the owner saw. */
    CHECK_EQ(os_handle_index(h), 3);
    CHECK_EQ(os_handle_v(ult.h), os_handle_v(h));
    /* Opaque parameters, unchanged. */
    CHECK_EQ(ult.flags, 0x12u);
    CHECK_EQ(ult.mode, 0x42u);
    CHECK_EQ(ult.cbfile, 100);
    CHECK_EQ(ult.name_len, 12);
    CHECK(memcmp(ult.name, "C:\\HITO5.DAT", 12) == 0);
    CHECK_EQ(accion, 2);
    /* Published with the object and rights of the owner. */
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 3, &hq, &owner, &rights), OS_OK);
    CHECK_EQ(os_handle_v(hq), os_handle_v(h));
    CHECK_EQ(owner, DUENO_ARCHIVOS);
    CHECK_EQ(rights, 0xFu);
    /* No objref.add for an open. */
    CHECK_EQ(ult.n_add, 0);
    /* A native process opens the same way. */
    CHECK_EQ(abrir(&nativo, DUENO_ARCHIVOS, &h, &accion), OS_OK);
    CHECK_EQ(os_handle_index(h), 4);
    CHECK_EQ(os_procid_v(ult.proc), os_procid_v(P));
}

static void rechazo_no_publica(void)
{
    static const enum os_status rechazos[] = { OS_INVALID_ARGUMENT, OS_ACCESS_DENIED, OS_NOT_FOUND, OS_ALREADY_EXISTS,
                                               OS_BUSY, OS_NO_MEMORY, OS_QUOTA_EXCEEDED, OS_NOT_SUPPORTED };
    os_handle_t h, hq;
    uint32_t accion, owner, rights, i;

    for (i = 0; i < sizeof rechazos / sizeof rechazos[0]; i++) {
        preparar();
        open_st = rechazos[i];
        CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), rechazos[i]);
        CHECK_EQ(kal42_ipc_objects_query(&proceso, 3, &hq, &owner, &rights), OS_INVALID_HANDLE);
        CHECK_EQ(ult.n_drop, 0);
        /* The index is free again: the next open takes it. */
        open_st = OS_OK;
        CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_OK);
        CHECK_EQ(os_handle_index(h), 3);
    }
}

static void respuesta_invalida(void)
{
    os_handle_t h, hq;
    uint32_t accion, owner, rights;

    /* An unexpected status: INTERNAL, nothing published, and the owner is told to drop (BUG-002). */
    preparar();
    open_st = OS_IO_ERROR;
    CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_INTERNAL);
    CHECK_EQ(ult.n_drop, 1);
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 3, &hq, &owner, &rights), OS_INVALID_HANDLE);
    /* OK with reserved rights: INTERNAL, and the owner is told to drop the reference. */
    preparar();
    open_rights = 0x10u;
    CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_INTERNAL);
    CHECK_EQ(ult.n_drop, 1);
    CHECK_EQ(ult.server, DUENO_ARCHIVOS);
    CHECK_EQ(os_handle_index(ult.h), 3);
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 3, &hq, &owner, &rights), OS_INVALID_HANDLE);
}

static void llamadores_y_duenos(void)
{
    os_handle_t h;
    uint32_t accion, i;

    preparar();
    CHECK_EQ(abrir(&servidor, DUENO_ARCHIVOS, &h, &accion), OS_NOT_FOUND);   /* a server has no table */
    CHECK_EQ(abrir(&otro, DUENO_ARCHIVOS, &h, &accion), OS_NOT_FOUND);      /* a process without a table */
    CHECK_EQ(abrir(&proceso, GEN_SERVER_MEMORY, &h, &accion), OS_INVALID_ARGUMENT);   /* no objref */
    CHECK_EQ(abrir(&proceso, 40, &h, &accion), OS_INVALID_ARGUMENT);
    CHECK_EQ(ult.n_open, 0);
    /* The console implements objref: the call goes to it (and it answers NOT_SUPPORTED). */
    open_st = OS_NOT_SUPPORTED;
    CHECK_EQ(abrir(&proceso, DUENO_CONSOLA, &h, &accion), OS_NOT_SUPPORTED);
    CHECK_EQ(ult.server, DUENO_CONSOLA);
    /* A full table: QUOTA_EXCEEDED without calling the owner. */
    preparar();
    for (i = 3; i < GEN_MAX_HANDLES; i++)
        CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_OK);
    ult.n_open = 0;
    CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_QUOTA_EXCEEDED);
    CHECK_EQ(ult.n_open, 0);
}

/* --- install, close and drop_all keep their behavior ---------------------------------- */

static void install_igual(void)
{
    os_handle_t h;

    preparar();
    CHECK_EQ(kal42_ipc_objects_install(&personalidad, P, 0xFFFFFFFFu, DUENO_CONSOLA, os_objid(1), 0xAu, &h), OS_OK);
    CHECK_EQ(ult.n_add, 1);
    CHECK_EQ(ult.server, DUENO_CONSOLA);
    CHECK_EQ(os_procid_v(ult.proc), os_procid_v(P));
    CHECK_EQ(os_handle_index(h), 3);
    /* Only the personality installs. */
    CHECK_EQ(kal42_ipc_objects_install(&proceso, P, 0xFFFFFFFFu, DUENO_CONSOLA, os_objid(1), 0xAu, &h),
             OS_ACCESS_DENIED);
    CHECK_EQ(ult.n_add, 1);
    CHECK_EQ(ult.n_open, 0);
}

static void close_igual(void)
{
    os_handle_t h, hq;
    uint32_t accion, owner, rights;

    preparar();
    CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_OK);
    CHECK_EQ(kal42_ipc_objects_close(&proceso, h), OS_OK);
    CHECK_EQ(ult.n_drop, 1);
    CHECK_EQ(ult.server, DUENO_ARCHIVOS);
    CHECK_EQ(os_procid_v(ult.proc), os_procid_v(P));
    CHECK_EQ(os_handle_v(ult.h), os_handle_v(h));
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 3, &hq, &owner, &rights), OS_INVALID_HANDLE);
    CHECK_EQ(kal42_ipc_objects_close(&proceso, h), OS_INVALID_HANDLE);   /* old generation */
    /* A console handle closes as before. */
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 1, &hq, &owner, &rights), OS_OK);
    CHECK_EQ(kal42_ipc_objects_close(&proceso, hq), OS_OK);
    CHECK_EQ(ult.server, DUENO_CONSOLA);
}

static void fin_de_proceso(void)
{
    os_handle_t h;
    uint32_t accion, i, a_archivos = 0, a_consola = 0;

    preparar();
    CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_OK);
    CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_OK);
    CHECK_EQ(kal42_ipc_proclife_exit(&de_proc, P), OS_OK);
    /* One drop_all per owner: the console and files; files frees the opens of the process. */
    CHECK_EQ(ult.n_drop_all, 2);
    for (i = 0; i < 2; i++) {
        a_archivos += ult.drop_all_servers[i] == DUENO_ARCHIVOS;
        a_consola += ult.drop_all_servers[i] == DUENO_CONSOLA;
    }
    CHECK_EQ(a_archivos, 1);
    CHECK_EQ(a_consola, 1);
    CHECK_EQ(os_procid_v(ult.proc), os_procid_v(P));
    /* After the end the process has no table: open gives NOT_FOUND. */
    CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_NOT_FOUND);
    /* Idempotent. */
    CHECK_EQ(kal42_ipc_proclife_exit(&de_proc, P), OS_OK);
    CHECK_EQ(ult.n_drop_all, 2);
}

/* --- Invalid or rejecting answers of the owners, and stats (S12, R6) ----------------- */

static void install_rechazado(void)
{
    static const enum os_status rechazos[] = { OS_NOT_FOUND, OS_ACCESS_DENIED, OS_QUOTA_EXCEEDED };
    os_handle_t h, hq;
    uint32_t owner, rights, i;

    for (i = 0; i < sizeof rechazos / sizeof rechazos[0]; i++) {
        preparar();
        add_st = rechazos[i];
        CHECK_EQ(kal42_ipc_objects_install(&personalidad, P, 0xFFFFFFFFu, DUENO_CONSOLA, os_objid(1), 0xAu, &h),
                 rechazos[i]);
        CHECK_EQ(kal42_ipc_objects_query(&proceso, 3, &hq, &owner, &rights), OS_INVALID_HANDLE);
    }
    /* An undeclared answer: INTERNAL, and the reserved index is free again. */
    preparar();
    add_st = OS_IO_ERROR;
    CHECK_EQ(kal42_ipc_objects_install(&personalidad, P, 0xFFFFFFFFu, DUENO_CONSOLA, os_objid(1), 0xAu, &h),
             OS_INTERNAL);
    add_st = OS_OK;
    CHECK_EQ(kal42_ipc_objects_install(&personalidad, P, 0xFFFFFFFFu, DUENO_CONSOLA, os_objid(1), 0xAu, &h), OS_OK);
    CHECK_EQ(os_handle_index(h), 3);
}

static void duenos_invalidos(void)
{
    os_handle_t h, hq;
    uint32_t accion, owner, rights;

    /* close (BUG-002): the owner fails the drop; INTERNAL and the entry stays, so the close can be repeated. */
    preparar();
    CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_OK);
    drop_st = OS_IO_ERROR;
    CHECK_EQ(kal42_ipc_objects_close(&proceso, h), OS_INTERNAL);
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 3, &hq, &owner, &rights), OS_OK);
    CHECK_EQ(os_handle_v(hq), os_handle_v(h));
    drop_st = OS_OK;
    CHECK_EQ(kal42_ipc_objects_close(&proceso, h), OS_OK);
    CHECK_EQ(ult.n_drop, 2);
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 3, &hq, &owner, &rights), OS_INVALID_HANDLE);
    CHECK_EQ(kal42_ipc_objects_close(&proceso, h), OS_INVALID_HANDLE);
    CHECK_EQ(ult.n_drop, 2);
}

/* BUG-002: an open undone with a failing drop leaves a pending entry that proclife.exit drops. */
static void apertura_pendiente(void)
{
    static const enum os_status fallas[] = { OS_OK, OS_IO_ERROR };   /* reserved rights; invalid reply */
    os_handle_t h, hq;
    uint32_t accion, owner, rights, usados = 0, n = 0, i;

    for (i = 0; i < sizeof fallas / sizeof fallas[0]; i++) {
        preparar();
        open_st = fallas[i];
        open_rights = fallas[i] == OS_OK ? 0x10u : 0xFu;
        drop_st = OS_IO_ERROR;
        CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_INTERNAL);
        CHECK_EQ(ult.n_drop, 1);
        CHECK_EQ(ult.server, DUENO_ARCHIVOS);
        CHECK_EQ(kal42_ipc_objects_query(&proceso, 3, &hq, &owner, &rights), OS_INVALID_HANDLE);
        CHECK_EQ(kal42_ipc_objects_stats(&personalidad, &usados, &n), OS_OK);
        CHECK_EQ(usados, 3);
        /* The index stays taken: the next open gets 4. */
        open_st = OS_OK;
        open_rights = 0xFu;
        drop_st = OS_OK;
        CHECK_EQ(abrir(&proceso, DUENO_CONSOLA, &h, &accion), OS_OK);
        CHECK_EQ(os_handle_index(h), 4);
        /* proclife.exit reaches files although its only entry is the pending one. */
        CHECK_EQ(kal42_ipc_objects_close(&proceso, h), OS_OK);
        CHECK_EQ(kal42_ipc_proclife_exit(&de_proc, P), OS_OK);
        CHECK_EQ(ult.n_drop_all, 2);
        CHECK_EQ(kal42_ipc_objects_stats(&personalidad, &usados, &n), OS_OK);
        CHECK_EQ(usados, 0);
        CHECK_EQ(n, 0);
    }
    /* With a drop that works, nothing stays: the index is free again. */
    preparar();
    open_st = OS_IO_ERROR;
    CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_INTERNAL);
    CHECK_EQ(ult.n_drop, 1);
    open_st = OS_OK;
    CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_OK);
    CHECK_EQ(os_handle_index(h), 3);
}

/* BUG-002, D-198: a failing drop_all keeps that owner and the table; the retry repeats only it. */
static void salida_pendiente(void)
{
    os_handle_t h;
    uint32_t accion, usados = 0, n = 0;

    preparar();
    CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_OK);
    drop_all_st = OS_IO_ERROR;
    CHECK_EQ(kal42_ipc_proclife_exit(&de_proc, P), OS_INTERNAL);
    CHECK_EQ(ult.n_drop_all, 2);
    /* The console entries are gone; the one of files and the table stay. */
    CHECK_EQ(kal42_ipc_objects_stats(&personalidad, &usados, &n), OS_OK);
    CHECK_EQ(usados, 1);
    CHECK_EQ(n, 1);
    /* A retry that fails again changes nothing. */
    CHECK_EQ(kal42_ipc_proclife_exit(&de_proc, P), OS_INTERNAL);
    CHECK_EQ(ult.n_drop_all, 3);
    CHECK_EQ(ult.drop_all_servers[2], DUENO_ARCHIVOS);
    drop_all_st = OS_OK;
    CHECK_EQ(kal42_ipc_proclife_exit(&de_proc, P), OS_OK);
    CHECK_EQ(ult.n_drop_all, 4);
    CHECK_EQ(ult.drop_all_servers[3], DUENO_ARCHIVOS);
    CHECK_EQ(kal42_ipc_objects_stats(&personalidad, &usados, &n), OS_OK);
    CHECK_EQ(usados, 0);
    CHECK_EQ(n, 0);
    CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_NOT_FOUND);
    /* Idempotent once complete. */
    CHECK_EQ(kal42_ipc_proclife_exit(&de_proc, P), OS_OK);
    CHECK_EQ(ult.n_drop_all, 4);
}

/* BUG-008: a rejected open on an empty table keeps it; the next open reaches the owner. */
static void rechazo_con_tabla_vacia(void)
{
    os_handle_t h, hq;
    uint32_t accion, owner, rights, i, usados = 0, n = 0;

    preparar();
    for (i = 0; i < 3; i++) {
        CHECK_EQ(kal42_ipc_objects_query(&proceso, i, &hq, &owner, &rights), OS_OK);
        CHECK_EQ(kal42_ipc_objects_close(&proceso, hq), OS_OK);
    }
    open_st = OS_NOT_FOUND;
    CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_NOT_FOUND);
    CHECK_EQ(kal42_ipc_objects_stats(&personalidad, &usados, &n), OS_OK);
    CHECK_EQ(usados, 0);
    CHECK_EQ(n, 1);
    open_st = OS_OK;
    CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_OK);
    CHECK_EQ(ult.n_open, 2);
    CHECK_EQ(os_handle_index(h), 0);
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 0, &hq, &owner, &rights), OS_OK);
    CHECK_EQ(owner, DUENO_ARCHIVOS);
    /* proclife.exit still finds the table and its owner. */
    CHECK_EQ(kal42_ipc_proclife_exit(&de_proc, P), OS_OK);
    CHECK_EQ(ult.n_drop_all, 1);
    CHECK_EQ(kal42_ipc_objects_stats(&personalidad, &usados, &n), OS_OK);
    CHECK_EQ(n, 0);
}

static void estadisticas(void)
{
    os_handle_t h;
    uint32_t accion, usados = 0, n = 0;

    preparar();
    CHECK_EQ(kal42_ipc_objects_stats(&personalidad, &usados, &n), OS_OK);
    CHECK_EQ(usados, 3);
    CHECK_EQ(n, 1);
    CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_OK);
    CHECK_EQ(kal42_ipc_objects_stats(&personalidad, &usados, &n), OS_OK);
    CHECK_EQ(usados, 4);
    CHECK_EQ(kal42_ipc_objects_stats(&proceso, &usados, &n), OS_ACCESS_DENIED);
}

int main(void)
{
    abre_y_publica();
    rechazo_no_publica();
    respuesta_invalida();
    llamadores_y_duenos();
    install_igual();
    close_igual();
    fin_de_proceso();
    install_rechazado();
    duenos_invalidos();
    apertura_pendiente();
    salida_pendiente();
    rechazo_con_tabla_vacia();
    estadisticas();
    printf("%d comprobaciones, %d fallas\n", prueba_checks, prueba_fallas);
    return prueba_fallas != 0;
}
