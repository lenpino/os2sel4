/*
 * Host tests of servers/objects/objects.c (Spec S12, R2; D-256): objects.open
 * with a fake objref, and that install, close and proclife.exit (drop_all)
 * keep their behavior. objects.c is compiled as it is, with an empty
 * <sel4/sel4.h> (stub/), its main renamed and the objref clients replaced by
 * the fakes of this file. Spec H7, R3: the word of the personality (D-294),
 * set_attrs, dup and inherit with all or nothing (D-287).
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
    unsigned n_add, n_drop, n_drop_all, n_open, n_par;
    os_handle_t h_r, h_w, drops[4];
    uint64_t size;
    uint32_t server, flags, mode;
    os_procid_t proc;
    os_handle_t h;
    uint64_t cbfile;
    uint32_t refuse;
    uint8_t name[300];
    uint32_t name_len;
    uint32_t drop_all_servers[8];
    os_objid_t obj;
    uint32_t rights;
} ult;

/* Spec H7, R3: the add number add_falla_en (from 1) answers add_falla; 0: none fails. */
static unsigned add_falla_en;
static enum os_status add_falla;

static enum os_status open_st = OS_OK, add_st = OS_OK, drop_st = OS_OK, drop_all_st = OS_OK;
static uint32_t open_rights = 0xFu, open_action = 2;
static uint64_t open_obj = 5;

enum os_status gen_objref_add(uint32_t server, os_procid_t proc, os_handle_t h, os_objid_t obj, uint32_t rights)
{
    ult.n_add++;
    ult.server = server;
    ult.proc = proc;
    ult.h = h;
    ult.obj = obj;
    ult.rights = rights;
    if (add_falla_en != 0 && ult.n_add == add_falla_en)
        return add_falla;
    return add_st;
}

enum os_status gen_objref_drop(uint32_t server, os_procid_t proc, os_handle_t h)
{
    if (ult.n_drop < 4)
        ult.drops[ult.n_drop] = h;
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
                               os_size_t cbfile, uint32_t refuse_attrs, const void *name, uint32_t name_len,
                               os_objid_t *obj,
                               uint32_t *rights, uint32_t *action)
{
    ult.n_open++;
    ult.server = server;
    ult.proc = proc;
    ult.h = h;
    ult.flags = flags;
    ult.mode = mode;
    ult.cbfile = os_size_v(cbfile);
    ult.refuse = refuse_attrs;
    ult.name_len = name_len < sizeof ult.name ? name_len : sizeof ult.name;
    memcpy(ult.name, name, ult.name_len);
    *obj = os_objid(open_obj);
    *rights = open_rights;
    *action = open_action;
    return open_st;
}

/* Spec H7, R4 (D-295, 1): objref.create_pair of the owner. */
static enum os_status par_st = OS_OK;
static uint32_t par_rights_r = 0x9u, par_rights_w = 0xAu;

enum os_status gen_objref_create_pair(uint32_t server, os_procid_t proc, os_handle_t h_r, os_handle_t h_w,
                                      os_size_t size, os_objid_t *obj, uint32_t *rights_r, uint32_t *rights_w)
{
    ult.n_par++;
    ult.server = server;
    ult.proc = proc;
    ult.h_r = h_r;
    ult.h_w = h_w;
    ult.size = os_size_v(size);
    *obj = os_objid(77);
    *rights_r = par_rights_r;
    *rights_w = par_rights_w;
    return par_st;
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

    open_st = add_st = drop_st = drop_all_st = par_st = OS_OK;
    par_rights_r = 0x9u;
    par_rights_w = 0xAu;
    add_falla_en = 0;
    if (setjmp(salida_bucle) == 0)
        objects_main();
    P = os_procid_make(3, 7);
    for (i = 0; i < 3; i++)
        CHECK_EQ(kal42_ipc_objects_install(&personalidad, P, i, DUENO_CONSOLA, os_objid(1), 0xAu, 0x42u, &h), OS_OK);
    memset(&ult, 0, sizeof ult);
    open_rights = 0xFu;
    open_action = 2;
    open_obj = 5;
}

static enum os_status abrir(const struct gen_caller *c, uint32_t owner, os_handle_t *h, uint32_t *accion)
{
    static const char nombre[] = "C:\\HITO5.DAT";

    return kal42_ipc_objects_open(c, owner, 0x12u, 0x42u, os_size(100), 0x6u, 0x6042u, (const uint8_t *)nombre,
                                  (uint32_t)sizeof nombre - 1, h, accion);
}

/* --- objects.open (D-256) ------------------------------------------------------------- */

static void abre_y_publica(void)
{
    os_handle_t h = os_handle(0), hq;
    uint32_t accion = 0, owner, rights, attrs;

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
    CHECK_EQ(ult.refuse, 0x6u);
    CHECK_EQ(ult.name_len, 12);
    CHECK(memcmp(ult.name, "C:\\HITO5.DAT", 12) == 0);
    CHECK_EQ(accion, 2);
    /* Published with the object and rights of the owner. */
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 3, &hq, &owner, &rights, &attrs), OS_OK);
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
                                               OS_BUSY, OS_NO_MEMORY, OS_QUOTA_EXCEEDED, OS_NOT_SUPPORTED,
                                               /* Spec H9, H9b R3: the error path of the PFS (D-332, 3) */
                                               OS_NAME_RANGE, OS_NO_VOLUME, OS_CORRUPT, OS_IO_ERROR,
                                               /* Spec H9, H9c R3: D-334 (1, 2 and 9) */
                                               OS_INVALID_NAME, OS_DIRECTORY_FULL,
                                               /* Spec H10, H10b: a missing directory of the path (D-344, 3) */
                                               OS_PATH_NOT_FOUND };
    os_handle_t h, hq;
    uint32_t accion, owner, rights, attrs, i;

    for (i = 0; i < sizeof rechazos / sizeof rechazos[0]; i++) {
        preparar();
        open_st = rechazos[i];
        CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), rechazos[i]);
        CHECK_EQ(kal42_ipc_objects_query(&proceso, 3, &hq, &owner, &rights, &attrs), OS_INVALID_HANDLE);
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
    uint32_t accion, owner, rights, attrs;

    /* An unexpected status: INTERNAL, nothing published, and the owner is told to drop (BUG-002).
     * Since H9b R3, IO_ERROR is a rejection of the owner; PEER_CLOSED is not. */
    preparar();
    open_st = OS_PEER_CLOSED;
    CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_INTERNAL);
    CHECK_EQ(ult.n_drop, 1);
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 3, &hq, &owner, &rights, &attrs), OS_INVALID_HANDLE);
    /* OK with reserved rights: INTERNAL, and the owner is told to drop the reference. */
    preparar();
    open_rights = 0x10u;
    CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_INTERNAL);
    CHECK_EQ(ult.n_drop, 1);
    CHECK_EQ(ult.server, DUENO_ARCHIVOS);
    CHECK_EQ(os_handle_index(ult.h), 3);
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 3, &hq, &owner, &rights, &attrs), OS_INVALID_HANDLE);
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
    CHECK_EQ(kal42_ipc_objects_install(&personalidad, P, 0xFFFFFFFFu, DUENO_CONSOLA, os_objid(1), 0xAu, 0x42u, &h), OS_OK);
    CHECK_EQ(ult.n_add, 1);
    CHECK_EQ(ult.server, DUENO_CONSOLA);
    CHECK_EQ(os_procid_v(ult.proc), os_procid_v(P));
    CHECK_EQ(os_handle_index(h), 3);
    /* Only the personality installs. */
    CHECK_EQ(kal42_ipc_objects_install(&proceso, P, 0xFFFFFFFFu, DUENO_CONSOLA, os_objid(1), 0xAu, 0x42u, &h),
             OS_ACCESS_DENIED);
    CHECK_EQ(ult.n_add, 1);
    CHECK_EQ(ult.n_open, 0);
}

static void close_igual(void)
{
    os_handle_t h, hq;
    uint32_t accion, owner, rights, attrs;

    preparar();
    CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_OK);
    CHECK_EQ(kal42_ipc_objects_close(&proceso, h), OS_OK);
    CHECK_EQ(ult.n_drop, 1);
    CHECK_EQ(ult.server, DUENO_ARCHIVOS);
    CHECK_EQ(os_procid_v(ult.proc), os_procid_v(P));
    CHECK_EQ(os_handle_v(ult.h), os_handle_v(h));
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 3, &hq, &owner, &rights, &attrs), OS_INVALID_HANDLE);
    CHECK_EQ(kal42_ipc_objects_close(&proceso, h), OS_INVALID_HANDLE);   /* old generation */
    /* A console handle closes as before. */
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 1, &hq, &owner, &rights, &attrs), OS_OK);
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
    uint32_t owner, rights, attrs, i;

    for (i = 0; i < sizeof rechazos / sizeof rechazos[0]; i++) {
        preparar();
        add_st = rechazos[i];
        CHECK_EQ(kal42_ipc_objects_install(&personalidad, P, 0xFFFFFFFFu, DUENO_CONSOLA, os_objid(1), 0xAu, 0x42u, &h),
                 rechazos[i]);
        CHECK_EQ(kal42_ipc_objects_query(&proceso, 3, &hq, &owner, &rights, &attrs), OS_INVALID_HANDLE);
    }
    /* An undeclared answer: INTERNAL, and the reserved index is free again. */
    preparar();
    add_st = OS_IO_ERROR;
    CHECK_EQ(kal42_ipc_objects_install(&personalidad, P, 0xFFFFFFFFu, DUENO_CONSOLA, os_objid(1), 0xAu, 0x42u, &h),
             OS_INTERNAL);
    add_st = OS_OK;
    CHECK_EQ(kal42_ipc_objects_install(&personalidad, P, 0xFFFFFFFFu, DUENO_CONSOLA, os_objid(1), 0xAu, 0x42u, &h), OS_OK);
    CHECK_EQ(os_handle_index(h), 3);
}

static void duenos_invalidos(void)
{
    os_handle_t h, hq;
    uint32_t accion, owner, rights, attrs;

    /* close (BUG-002): the owner fails the drop; INTERNAL and the entry stays, so the close can be repeated. */
    preparar();
    CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_OK);
    drop_st = OS_IO_ERROR;
    CHECK_EQ(kal42_ipc_objects_close(&proceso, h), OS_INTERNAL);
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 3, &hq, &owner, &rights, &attrs), OS_OK);
    CHECK_EQ(os_handle_v(hq), os_handle_v(h));
    drop_st = OS_OK;
    CHECK_EQ(kal42_ipc_objects_close(&proceso, h), OS_OK);
    CHECK_EQ(ult.n_drop, 2);
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 3, &hq, &owner, &rights, &attrs), OS_INVALID_HANDLE);
    CHECK_EQ(kal42_ipc_objects_close(&proceso, h), OS_INVALID_HANDLE);
    CHECK_EQ(ult.n_drop, 2);
}

/* BUG-002: an open undone with a failing drop leaves a pending entry that proclife.exit drops. */
static void apertura_pendiente(void)
{
    /* reserved rights; invalid reply (PEER_CLOSED: since H9b R3, IO_ERROR is a rejection of the owner) */
    static const enum os_status fallas[] = { OS_OK, OS_PEER_CLOSED };
    os_handle_t h, hq;
    uint32_t accion, owner, rights, attrs, usados = 0, n = 0, i;

    for (i = 0; i < sizeof fallas / sizeof fallas[0]; i++) {
        preparar();
        open_st = fallas[i];
        open_rights = fallas[i] == OS_OK ? 0x10u : 0xFu;
        drop_st = OS_IO_ERROR;
        CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_INTERNAL);
        CHECK_EQ(ult.n_drop, 1);
        CHECK_EQ(ult.server, DUENO_ARCHIVOS);
        CHECK_EQ(kal42_ipc_objects_query(&proceso, 3, &hq, &owner, &rights, &attrs), OS_INVALID_HANDLE);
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
    open_st = OS_PEER_CLOSED;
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
    uint32_t accion, owner, rights, attrs, i, usados = 0, n = 0;

    preparar();
    for (i = 0; i < 3; i++) {
        CHECK_EQ(kal42_ipc_objects_query(&proceso, i, &hq, &owner, &rights, &attrs), OS_OK);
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
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 0, &hq, &owner, &rights, &attrs), OS_OK);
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

/* --- Spec H7, R3: the word of the personality (D-294) ------------------------------- */

static void atributos_de_open(void)
{
    os_handle_t h, hq;
    uint32_t accion, owner, rights, attrs = 0;

    preparar();
    CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_OK);
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 3, &hq, &owner, &rights, &attrs), OS_OK);
    CHECK_EQ(attrs, 0x6042u);
    /* install keeps the word it is given; the owner never sees it. */
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 1, &hq, &owner, &rights, &attrs), OS_OK);
    CHECK_EQ(attrs, 0x42u);
    /* A native process gets the word in 0 (D-294, 1). */
    CHECK_EQ(abrir(&nativo, DUENO_ARCHIVOS, &h, &accion), OS_OK);
    CHECK_EQ(kal42_ipc_objects_query(&nativo, 4, &hq, &owner, &rights, &attrs), OS_OK);
    CHECK_EQ(attrs, 0);
    /* The word goes away with the handle: a new open at the same index has its own. */
    CHECK_EQ(kal42_ipc_objects_close(&proceso, h), OS_OK);
    CHECK_EQ(kal42_ipc_objects_open(&proceso, DUENO_ARCHIVOS, 0x12u, 0x42u, os_size(0), 0x6u, 0x22u,
                                    (const uint8_t *)"C:\\X", 4, &h, &accion), OS_OK);
    CHECK_EQ(os_handle_index(h), 4);
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 4, &hq, &owner, &rights, &attrs), OS_OK);
    CHECK_EQ(attrs, 0x22u);
}

static void set_attrs_autorizacion(void)
{
    os_handle_t h, hq;
    uint32_t owner, rights, attrs = 0;
    const os_procid_t Q = os_procid_make(4, 2);

    preparar();
    /* Only on the entries of the calling OS/2 process (badge), with the mask. */
    CHECK_EQ(kal42_ipc_objects_set_attrs(&proceso, 1, 0x7080u, 0x80u), OS_OK);
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 1, &hq, &owner, &rights, &attrs), OS_OK);
    CHECK_EQ(attrs, 0xC2u);
    CHECK_EQ(kal42_ipc_objects_set_attrs(&proceso, 1, 0x80u, 0x2000u), OS_OK);   /* outside the mask */
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 1, &hq, &owner, &rights, &attrs), OS_OK);
    CHECK_EQ(attrs, 0x42u);
    CHECK_EQ(kal42_ipc_objects_set_attrs(&proceso, 5, 0x80u, 0x80u), OS_INVALID_HANDLE);
    CHECK_EQ(kal42_ipc_objects_set_attrs(&proceso, GEN_MAX_HANDLES, 0x80u, 0x80u), OS_INVALID_ARGUMENT);
    /* Negative: a native process, a server and the personality are rejected. */
    CHECK_EQ(kal42_ipc_objects_set_attrs(&nativo, 1, 0x80u, 0x80u), OS_ACCESS_DENIED);
    CHECK_EQ(kal42_ipc_objects_set_attrs(&servidor, 1, 0x80u, 0x80u), OS_ACCESS_DENIED);
    CHECK_EQ(kal42_ipc_objects_set_attrs(&personalidad, 1, 0x80u, 0x80u), OS_ACCESS_DENIED);
    /* Another OS/2 process reaches only its own table: without one, NOT_FOUND. */
    CHECK_EQ(kal42_ipc_objects_set_attrs(&otro, 1, 0x80u, 0x80u), OS_NOT_FOUND);
    CHECK_EQ(kal42_ipc_objects_install(&personalidad, Q, 1, DUENO_CONSOLA, os_objid(1), 0xAu, 0x42u, &h), OS_OK);
    CHECK_EQ(kal42_ipc_objects_set_attrs(&otro, 1, 0x7080u, 0x80u), OS_OK);
    CHECK_EQ(kal42_ipc_objects_query(&otro, 1, &hq, &owner, &rights, &attrs), OS_OK);
    CHECK_EQ(attrs, 0xC2u);
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 1, &hq, &owner, &rights, &attrs), OS_OK);
    CHECK_EQ(attrs, 0x42u);   /* the entry of P did not change */
}

/* --- Spec H7, R3: dup (D-287, 4) ------------------------------------------------------- */

static void dup_nuevo_y_exacto(void)
{
    os_handle_t h, h2, hq;
    uint32_t accion, owner, rights, attrs = 0;

    preparar();
    CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_OK);   /* index 3, word 0x6042 */
    CHECK_EQ(kal42_ipc_objects_set_attrs(&proceso, 3, 0x7080u, 0x6080u), OS_OK);   /* 0x60C2 */
    memset(&ult, 0, sizeof ult);
    /* New: the lowest free index, objref.add on the same owner, object and rights, the word & ~clear. */
    CHECK_EQ(kal42_ipc_objects_dup(&proceso, 3, 0xFFFFFFFFu, 0x80u, &h2), OS_OK);
    CHECK_EQ(os_handle_index(h2), 4);
    CHECK_EQ(ult.n_add, 1);
    CHECK_EQ(ult.server, DUENO_ARCHIVOS);
    CHECK_EQ(os_procid_v(ult.proc), os_procid_v(P));
    CHECK_EQ(os_objid_v(ult.obj), 5);
    CHECK_EQ(ult.rights, 0xFu);
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 4, &hq, &owner, &rights, &attrs), OS_OK);
    CHECK_EQ(owner, DUENO_ARCHIVOS);
    CHECK_EQ(attrs, 0x6042u);
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 3, &hq, &owner, &rights, &attrs), OS_OK);
    CHECK_EQ(attrs, 0x60C2u);   /* the source keeps its word */
    /* Exact target not open: taken as it is. */
    CHECK_EQ(kal42_ipc_objects_dup(&proceso, 3, 10, 0x80u, &h2), OS_OK);
    CHECK_EQ(os_handle_index(h2), 10);
    /* Exact target occupied: closed first on its owner (the console), then the copy. */
    memset(&ult, 0, sizeof ult);
    CHECK_EQ(kal42_ipc_objects_dup(&proceso, 3, 1, 0x80u, &h2), OS_OK);
    CHECK_EQ(ult.n_drop, 1);
    CHECK_EQ(ult.n_add, 1);
    CHECK_EQ(os_handle_index(h2), 1);
    CHECK_EQ(os_handle_gen(h2), 1);   /* the generation of index 1 grew with the close */
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 1, &hq, &owner, &rights, &attrs), OS_OK);
    CHECK_EQ(owner, DUENO_ARCHIVOS);
    CHECK_EQ(attrs, 0x6042u);
    /* The same index: nothing changes, no IPC. */
    memset(&ult, 0, sizeof ult);
    CHECK_EQ(kal42_ipc_objects_dup(&proceso, 3, 3, 0x80u, &h2), OS_OK);
    CHECK_EQ(os_handle_v(h2), os_handle_v(h));
    CHECK_EQ(ult.n_add + ult.n_drop, 0);
}

static void dup_rechazos(void)
{
    os_handle_t h, hq;
    uint32_t owner, rights, attrs, i;

    preparar();
    CHECK_EQ(kal42_ipc_objects_dup(&proceso, 1, GEN_MAX_HANDLES, 0x80u, &h), OS_INVALID_ARGUMENT);
    CHECK_EQ(kal42_ipc_objects_dup(&proceso, 1, 0xFFFFFFFEu, 0x80u, &h), OS_INVALID_ARGUMENT);
    CHECK_EQ(kal42_ipc_objects_dup(&proceso, 5, 0xFFFFFFFFu, 0x80u, &h), OS_INVALID_HANDLE);
    CHECK_EQ(kal42_ipc_objects_dup(&proceso, 0x7FFFu, 0xFFFFFFFFu, 0x80u, &h), OS_INVALID_HANDLE);
    CHECK_EQ(kal42_ipc_objects_dup(&otro, 1, 0xFFFFFFFFu, 0x80u, &h), OS_NOT_FOUND);
    CHECK_EQ(kal42_ipc_objects_dup(&servidor, 1, 0xFFFFFFFFu, 0x80u, &h), OS_NOT_FOUND);
    /* The owner rejects the add: the reserved entry is free again. */
    add_st = OS_QUOTA_EXCEEDED;
    CHECK_EQ(kal42_ipc_objects_dup(&proceso, 1, 0xFFFFFFFFu, 0x80u, &h), OS_QUOTA_EXCEEDED);
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 3, &hq, &owner, &rights, &attrs), OS_INVALID_HANDLE);
    add_st = OS_IO_ERROR;
    CHECK_EQ(kal42_ipc_objects_dup(&proceso, 1, 0xFFFFFFFFu, 0x80u, &h), OS_INTERNAL);
    add_st = OS_OK;
    /* A full table. */
    for (i = 3; i < GEN_MAX_HANDLES; i++)
        CHECK_EQ(kal42_ipc_objects_dup(&proceso, 1, 0xFFFFFFFFu, 0x80u, &h), OS_OK);
    CHECK_EQ(kal42_ipc_objects_dup(&proceso, 1, 0xFFFFFFFFu, 0x80u, &h), OS_QUOTA_EXCEEDED);
}

/* --- Spec H7, R3: inherit (D-287; D-294, 3) --------------------------------------------- */

/* The child: PID index 5 with generation gen. */
static os_procid_t hijo_de(uint32_t gen)
{
    return os_procid_make(5, gen);
}

static const struct gen_caller del_hijo = { GEN_KIND_OS2, 5, 1 };

static void hereda_con_mascaras(void)
{
    os_handle_t h, hq;
    uint32_t accion, owner, rights, attrs = 0, usados = 0, n = 0;

    preparar();
    CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_OK);   /* 3: 0x6042 */
    CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_OK);   /* 4: NOINHERIT below */
    CHECK_EQ(kal42_ipc_objects_set_attrs(&proceso, 4, 0x7080u, 0x80u), OS_OK);
    memset(&ult, 0, sizeof ult);
    CHECK_EQ(kal42_ipc_objects_inherit(&personalidad, P, hijo_de(1), 0x80u, 0x4000u), OS_OK);
    /* 0 to 2 and 3, each with objref.add for the child; 4 is excluded. */
    CHECK_EQ(ult.n_add, 4);
    CHECK_EQ(os_procid_v(ult.proc), os_procid_v(hijo_de(1)));
    CHECK_EQ(kal42_ipc_objects_query(&del_hijo, 0, &hq, &owner, &rights, &attrs), OS_OK);
    CHECK_EQ(owner, DUENO_CONSOLA);
    CHECK_EQ(attrs, 0x42u);
    CHECK_EQ(kal42_ipc_objects_query(&del_hijo, 3, &hq, &owner, &rights, &attrs), OS_OK);
    CHECK_EQ(owner, DUENO_ARCHIVOS);
    CHECK_EQ(rights, 0xFu);
    CHECK_EQ(attrs, 0x2042u);   /* same index; WRITE_THROUGH cleared, FAIL_ON_ERROR kept */
    CHECK_EQ(kal42_ipc_objects_query(&del_hijo, 4, &hq, &owner, &rights, &attrs), OS_INVALID_HANDLE);
    /* The parent keeps its own words. */
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 3, &hq, &owner, &rights, &attrs), OS_OK);
    CHECK_EQ(attrs, 0x6042u);
    CHECK_EQ(kal42_ipc_objects_stats(&personalidad, &usados, &n), OS_OK);
    CHECK_EQ(usados, 9);
    CHECK_EQ(n, 2);
    /* Rejections: only the personality; a parent with a table; a child without one. */
    CHECK_EQ(kal42_ipc_objects_inherit(&proceso, P, hijo_de(2), 0x80u, 0), OS_ACCESS_DENIED);
    CHECK_EQ(kal42_ipc_objects_inherit(&de_proc, P, hijo_de(2), 0x80u, 0), OS_ACCESS_DENIED);
    CHECK_EQ(kal42_ipc_objects_inherit(&personalidad, os_procid_make(6, 1), os_procid_make(7, 1), 0x80u, 0),
             OS_NOT_FOUND);
    CHECK_EQ(kal42_ipc_objects_inherit(&personalidad, P, hijo_de(1), 0x80u, 0), OS_ALREADY_EXISTS);
    CHECK_EQ(kal42_ipc_objects_inherit(&personalidad, P, os_procid_make(0, 1), 0x80u, 0), OS_INVALID_ARGUMENT);
}

/* A parent whose entries are all excluded: the child still has a table for its opens. */
static void hereda_nada(void)
{
    os_handle_t h;
    uint32_t accion, i, usados = 0, n = 0;

    preparar();
    for (i = 0; i < 3; i++)
        CHECK_EQ(kal42_ipc_objects_set_attrs(&proceso, i, 0x7080u, 0x80u), OS_OK);
    CHECK_EQ(kal42_ipc_objects_inherit(&personalidad, P, hijo_de(1), 0x80u, 0), OS_OK);
    CHECK_EQ(kal42_ipc_objects_stats(&personalidad, &usados, &n), OS_OK);
    CHECK_EQ(n, 2);
    CHECK_EQ(abrir(&del_hijo, DUENO_ARCHIVOS, &h, &accion), OS_OK);
    CHECK_EQ(os_handle_index(h), 0);
}

/* D-287 (2): an add that fails leaves no entry, no reference and no table of the child. */
static void hereda_todo_o_nada(void)
{
    os_handle_t h, hq;
    uint32_t accion, owner, rights, attrs, usados = 0, n = 0;

    preparar();
    CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_OK);   /* 3 */
    memset(&ult, 0, sizeof ult);
    add_falla_en = 3;
    add_falla = OS_QUOTA_EXCEEDED;
    CHECK_EQ(kal42_ipc_objects_inherit(&personalidad, P, hijo_de(1), 0x80u, 0x4000u), OS_QUOTA_EXCEEDED);
    /* The two entries already installed are dropped on their owner. */
    CHECK_EQ(ult.n_add, 3);
    CHECK_EQ(ult.n_drop, 2);
    CHECK_EQ(os_procid_v(ult.proc), os_procid_v(hijo_de(1)));
    CHECK_EQ(kal42_ipc_objects_query(&del_hijo, 0, &hq, &owner, &rights, &attrs), OS_NOT_FOUND);
    CHECK_EQ(kal42_ipc_objects_stats(&personalidad, &usados, &n), OS_OK);
    CHECK_EQ(usados, 4);
    CHECK_EQ(n, 1);
    /* A new inherit for the same child works: nothing was left behind. */
    add_falla_en = 0;
    CHECK_EQ(kal42_ipc_objects_inherit(&personalidad, P, hijo_de(1), 0x80u, 0x4000u), OS_OK);
    CHECK_EQ(kal42_ipc_objects_query(&del_hijo, 3, &hq, &owner, &rights, &attrs), OS_OK);
    CHECK_EQ(os_handle_gen(hq), 0);
    CHECK_EQ(kal42_ipc_objects_query(&del_hijo, 0, &hq, &owner, &rights, &attrs), OS_OK);
    CHECK_EQ(os_handle_gen(hq), 1);   /* index 0 was installed and freed once */
    /* An owner that answers badly: INTERNAL, and also all or nothing. */
    preparar();
    add_falla_en = 2;
    add_falla = OS_IO_ERROR;
    CHECK_EQ(kal42_ipc_objects_inherit(&personalidad, P, hijo_de(1), 0x80u, 0), OS_INTERNAL);
    CHECK_EQ(kal42_ipc_objects_query(&del_hijo, 0, &hq, &owner, &rights, &attrs), OS_NOT_FOUND);
    /* A drop that fails while undoing: INTERNAL, and the table stays for proclife.exit (BUG-002). */
    preparar();
    add_falla_en = 3;
    add_falla = OS_NOT_FOUND;
    drop_st = OS_IO_ERROR;
    CHECK_EQ(kal42_ipc_objects_inherit(&personalidad, P, hijo_de(1), 0x80u, 0), OS_INTERNAL);
    CHECK_EQ(kal42_ipc_objects_stats(&personalidad, &usados, &n), OS_OK);
    CHECK_EQ(n, 2);
    drop_st = OS_OK;
    CHECK_EQ(kal42_ipc_proclife_exit(&de_proc, hijo_de(1)), OS_OK);
    CHECK_EQ(kal42_ipc_objects_stats(&personalidad, &usados, &n), OS_OK);
    CHECK_EQ(n, 1);
    CHECK_EQ(usados, 3);
}

/*
 * BUG-013 (maintenance after H9; D-287, 2): an objref.add without a valid
 * reply may have been registered by the owner, so its drop is requested,
 * in the undo of inherit and in dup alike. The scenario of the card: the
 * second add of an inherit, and the only add of a dup to a free index,
 * answer INTERNAL.
 */
static void invalid_add_reply_is_dropped(void)
{
    os_handle_t target, hq;
    uint32_t owner, rights, attrs, used = 0, tables = 0;

    /* inherit: the second add answers INTERNAL; both adds are dropped. */
    preparar();
    add_falla_en = 2;
    add_falla = OS_INTERNAL;
    CHECK_EQ(kal42_ipc_objects_inherit(&personalidad, P, hijo_de(1), 0, 0), OS_INTERNAL);
    CHECK_EQ(ult.n_add, 2);
    CHECK_EQ(ult.n_drop, 2);
    CHECK_EQ(os_handle_index(ult.drops[0]), 1);   /* the add without a reply, first */
    CHECK_EQ(os_handle_index(ult.drops[1]), 0);   /* then the published one */
    CHECK_EQ(os_procid_v(ult.proc), os_procid_v(hijo_de(1)));
    CHECK_EQ(kal42_ipc_objects_query(&del_hijo, 0, &hq, &owner, &rights, &attrs), OS_NOT_FOUND);
    CHECK_EQ(kal42_ipc_objects_stats(&personalidad, &used, &tables), OS_OK);
    CHECK_EQ(used, 3);
    CHECK_EQ(tables, 1);

    /* dup to the lowest free index: its only add answers INTERNAL; it is dropped. */
    preparar();
    add_falla_en = 1;
    add_falla = OS_INTERNAL;
    CHECK_EQ(kal42_ipc_objects_dup(&proceso, 0, UINT32_MAX, 0, &target), OS_INTERNAL);
    CHECK_EQ(ult.n_add, 1);
    CHECK_EQ(ult.n_drop, 1);
    CHECK_EQ(os_handle_index(ult.drops[0]), 3);
    CHECK_EQ(ult.server, DUENO_CONSOLA);
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 3, &hq, &owner, &rights, &attrs), OS_INVALID_HANDLE);
    /* The index is free again. */
    add_falla_en = 0;
    CHECK_EQ(kal42_ipc_objects_dup(&proceso, 0, UINT32_MAX, 0, &target), OS_OK);
    CHECK_EQ(os_handle_index(target), 3);

    /* The drop fails too: the entry stays pending, the table of the child
     * stays, and proclife.exit drops the references of its owner (BUG-002). */
    preparar();
    add_falla_en = 2;
    add_falla = OS_INTERNAL;
    drop_st = OS_IO_ERROR;
    CHECK_EQ(kal42_ipc_objects_inherit(&personalidad, P, hijo_de(1), 0, 0), OS_INTERNAL);
    CHECK_EQ(kal42_ipc_objects_stats(&personalidad, &used, &tables), OS_OK);
    CHECK_EQ(tables, 2);
    drop_st = OS_OK;
    memset(&ult, 0, sizeof ult);
    CHECK_EQ(kal42_ipc_proclife_exit(&de_proc, hijo_de(1)), OS_OK);
    CHECK_EQ(ult.n_drop_all, 1);
    CHECK_EQ(ult.drop_all_servers[0], DUENO_CONSOLA);
    CHECK_EQ(kal42_ipc_objects_stats(&personalidad, &used, &tables), OS_OK);
    CHECK_EQ(tables, 1);
    CHECK_EQ(used, 3);
}

/* D-287 (3): a parent that redirected 0 to 2 to a file; the child gets the file there. */
static void hereda_redireccion(void)
{
    os_handle_t h, hq;
    uint32_t accion, owner, rights, attrs = 0, i;

    preparar();
    CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_OK);   /* 3, object 5 */
    for (i = 0; i < 3; i++)
        CHECK_EQ(kal42_ipc_objects_dup(&proceso, 3, i, 0x80u, &hq), OS_OK);
    memset(&ult, 0, sizeof ult);
    CHECK_EQ(kal42_ipc_objects_inherit(&personalidad, P, hijo_de(1), 0x80u, 0x4000u), OS_OK);
    for (i = 0; i < 3; i++) {
        CHECK_EQ(kal42_ipc_objects_query(&del_hijo, i, &hq, &owner, &rights, &attrs), OS_OK);
        CHECK_EQ(owner, DUENO_ARCHIVOS);
        CHECK_EQ(attrs, 0x2042u);
    }
    CHECK_EQ(os_objid_v(ult.obj), 5);
    CHECK_EQ(ult.n_add, 4);
}

/* --- objects.create_pair (Spec H7, R4; D-295, 1) -------------------------------------- */

#define DUENO_PIPES 10u   /* pipes in idl/servers.toml */

static enum os_status crear_par(const struct gen_caller *c, os_handle_t *h_r, os_handle_t *h_w)
{
    return kal42_ipc_objects_create_pair(c, DUENO_PIPES, os_size(4096), 0x10u, 0x11u, h_r, h_w);
}

static void libre(uint32_t index)
{
    os_handle_t hq;
    uint32_t owner, rights, attrs;

    CHECK_EQ(kal42_ipc_objects_query(&proceso, index, &hq, &owner, &rights, &attrs), OS_INVALID_HANDLE);
}

static void par_publica(void)
{
    os_handle_t h_r, h_w, hq;
    uint32_t owner, rights, attrs;

    /* The two lowest free indices, read end first; both published with their word. */
    preparar();
    CHECK_EQ(crear_par(&proceso, &h_r, &h_w), OS_OK);
    CHECK_EQ(os_handle_index(h_r), 3);
    CHECK_EQ(os_handle_index(h_w), 4);
    CHECK_EQ(ult.n_par, 1);
    CHECK_EQ(ult.server, DUENO_PIPES);
    CHECK_EQ(os_procid_v(ult.proc), os_procid_v(P));
    CHECK_EQ(os_handle_v(ult.h_r), os_handle_v(h_r));
    CHECK_EQ(os_handle_v(ult.h_w), os_handle_v(h_w));
    CHECK_EQ(ult.size, 4096);
    CHECK_EQ(ult.n_add, 0);   /* the owner registered both references itself */
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 3, &hq, &owner, &rights, &attrs), OS_OK);
    CHECK_EQ(owner, DUENO_PIPES);
    CHECK_EQ(rights, 0x9u);
    CHECK_EQ(attrs, 0x10u);
    CHECK_EQ(kal42_ipc_objects_query(&proceso, 4, &hq, &owner, &rights, &attrs), OS_OK);
    CHECK_EQ(rights, 0xAu);
    CHECK_EQ(attrs, 0x11u);
    /* With a hole below: the hole and the next free one (the write end skips index 4 if it is taken). */
    CHECK_EQ(kal42_ipc_objects_close(&proceso, h_r), OS_OK);
    CHECK_EQ(crear_par(&proceso, &h_r, &h_w), OS_OK);
    CHECK_EQ(os_handle_index(h_r), 3);
    CHECK_EQ(os_handle_index(h_w), 5);
    /* A native process gets the words in 0 (D-294, 1). */
    CHECK_EQ(crear_par(&nativo, &h_r, &h_w), OS_OK);
    CHECK_EQ(kal42_ipc_objects_query(&nativo, os_handle_index(h_r), &hq, &owner, &rights, &attrs), OS_OK);
    CHECK_EQ(attrs, 0);
    /* Callers and owners: no table, a server, an owner without objref. */
    CHECK_EQ(crear_par(&otro, &h_r, &h_w), OS_NOT_FOUND);
    CHECK_EQ(crear_par(&servidor, &h_r, &h_w), OS_NOT_FOUND);
    CHECK_EQ(kal42_ipc_objects_create_pair(&proceso, GEN_SERVER_PROC, os_size(1), 0, 0, &h_r, &h_w),
             OS_INVALID_ARGUMENT);
}

static void par_rechazado(void)
{
    static const enum os_status rechazos[] = { OS_INVALID_ARGUMENT, OS_NO_MEMORY, OS_QUOTA_EXCEEDED,
                                               OS_NOT_SUPPORTED };
    os_handle_t h_r, h_w;
    unsigned i;

    /* The owner rejects: both reservations are cancelled, no drop (it kept nothing). */
    for (i = 0; i < sizeof rechazos / sizeof rechazos[0]; i++) {
        preparar();
        par_st = rechazos[i];
        CHECK_EQ(crear_par(&proceso, &h_r, &h_w), rechazos[i]);
        CHECK_EQ(ult.n_drop, 0);
        libre(3);
        libre(4);
        par_st = OS_OK;
        CHECK_EQ(crear_par(&proceso, &h_r, &h_w), OS_OK);
        CHECK_EQ(os_handle_index(h_r), 3);
        CHECK_EQ(os_handle_index(h_w), 4);
    }
    /* An invalid reply: INTERNAL, and both references dropped. */
    preparar();
    par_st = OS_IO_ERROR;
    CHECK_EQ(crear_par(&proceso, &h_r, &h_w), OS_INTERNAL);
    CHECK_EQ(ult.n_drop, 2);
    CHECK_EQ(os_handle_index(ult.drops[0]), 4);
    CHECK_EQ(os_handle_index(ult.drops[1]), 3);
    libre(3);
    libre(4);
    /* OK with reserved rights on the second end: INTERNAL, both dropped, nothing published. */
    preparar();
    par_rights_w = 0x10u;
    CHECK_EQ(crear_par(&proceso, &h_r, &h_w), OS_INTERNAL);
    CHECK_EQ(ult.n_drop, 2);
    libre(3);
    libre(4);
    /* A drop that fails leaves the entries pending for proclife.exit (BUG-002), not visible. */
    preparar();
    par_st = OS_IO_ERROR;
    drop_st = OS_IO_ERROR;
    CHECK_EQ(crear_par(&proceso, &h_r, &h_w), OS_INTERNAL);
    libre(3);
    libre(4);
}

static void par_sin_segundo_indice(void)
{
    os_handle_t h, h_r, h_w;
    uint32_t i, accion;

    /* Exactly one free index: the second reservation fails, the first is cancelled and the owner is never called. */
    preparar();
    for (i = 3; i < GEN_MAX_HANDLES - 1; i++)
        CHECK_EQ(kal42_ipc_objects_install(&personalidad, P, i, DUENO_CONSOLA, os_objid(1), 0xAu, 0, &h), OS_OK);
    CHECK_EQ(crear_par(&proceso, &h_r, &h_w), OS_QUOTA_EXCEEDED);
    CHECK_EQ(ult.n_par, 0);
    CHECK_EQ(ult.n_drop, 0);
    libre(GEN_MAX_HANDLES - 1);
    CHECK_EQ(abrir(&proceso, DUENO_ARCHIVOS, &h, &accion), OS_OK);
    CHECK_EQ(os_handle_index(h), GEN_MAX_HANDLES - 1);
    /* None free. */
    CHECK_EQ(crear_par(&proceso, &h_r, &h_w), OS_QUOTA_EXCEEDED);
    CHECK_EQ(ult.n_par, 0);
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
    atributos_de_open();
    set_attrs_autorizacion();
    dup_nuevo_y_exacto();
    dup_rechazos();
    hereda_con_mascaras();
    hereda_nada();
    hereda_todo_o_nada();
    invalid_add_reply_is_dropped();
    hereda_redireccion();
    par_publica();
    par_rechazado();
    par_sin_segundo_indice();
    printf("%d comprobaciones, %d fallas\n", prueba_checks, prueba_fallas);
    return prueba_fallas != 0;
}
