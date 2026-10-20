/*
 * Host tests of the state machine of proc (Spec S9, R3; D-197, D-198,
 * D-200) with fake services: termination sequence, CLEANUP_PENDING and its
 * retry, wait before and after the end, parent that ends, bank full,
 * permissions, limit, notices, thread 1 and cancel. Built with ASan and
 * UBSan.
 */

#include <string.h>

#include "procesos.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

#define PROC 6u        /* server id of proc */
#define PERS 1u        /* server id of the personality */
#define OBJECTS 5u
#define MEMORY 2u

static const uint32_t participantes[] = { OBJECTS, MEMORY };

/* --- Fake services ------------------------------------------------------------------ */

static struct {
    char traza[1024];            /* calls in order, «op(pid) » */
    uint32_t siguiente_pid;      /* index task.create hands out */
    uint32_t gen[GEN_MAX_TASKS];
    enum os_status create, create_thread, quiesce, destroy, exit_objects, exit_memory;
    uint32_t owner, kind, prio;  /* of the last task.create and create_thread */
    gen_token_t ficha;           /* next token of wait_defer (0: bank full) */
    int n_respuestas;
    gen_token_t ficha_resp;
    enum os_status st_resp;
    uint32_t reason_resp, code_resp;
    int n_avisos;
    uint32_t avisado;
    int n_registros;
    uint32_t reason_reg, code_reg;
} f;

static void anotar(const char *op, os_procid_t proc)
{
    char *t = f.traza + strlen(f.traza);

    snprintf(t, sizeof f.traza - (size_t)(t - f.traza), "%s(%u) ", op, os_procid_index(proc));
}

static enum os_status task_create(void *ctx, uint32_t kind, const uint8_t *image, uint32_t len, uint32_t owner,
                                  os_procid_t *proc)
{
    (void)ctx;
    (void)image;
    (void)len;
    if (f.create != OS_OK)
        return f.create;
    f.owner = owner;
    f.kind = kind;
    *proc = os_procid_make(f.siguiente_pid, f.gen[f.siguiente_pid]);
    anotar("create", *proc);
    f.siguiente_pid++;
    return OS_OK;
}

static enum os_status task_create_thread(void *ctx, os_procid_t proc, uint32_t tid, uint32_t prio)
{
    (void)ctx;
    CHECK_EQ(tid, 1);
    f.prio = prio;
    anotar("hilo", proc);
    return f.create_thread;
}

static enum os_status task_start_thread(void *ctx, os_procid_t proc, uint32_t tid)
{
    (void)ctx;
    CHECK_EQ(tid, 1);
    anotar("arranque", proc);
    return OS_OK;
}

static enum os_status task_quiesce(void *ctx, os_procid_t proc)
{
    (void)ctx;
    anotar("quiesce", proc);
    return f.quiesce;
}

static enum os_status task_destroy(void *ctx, os_procid_t proc)
{
    (void)ctx;
    anotar("destroy", proc);
    if (f.destroy == OS_OK)
        f.gen[os_procid_index(proc)]++;
    return f.destroy;
}

static enum os_status proclife_exit(void *ctx, uint32_t server, os_procid_t proc)
{
    (void)ctx;
    anotar(server == OBJECTS ? "objects" : "memory", proc);
    return server == OBJECTS ? f.exit_objects : f.exit_memory;
}

static gen_token_t wait_defer(void *ctx)
{
    (void)ctx;
    return f.ficha;
}

static void wait_reply(void *ctx, gen_token_t token, enum os_status st, uint32_t reason, uint32_t code)
{
    (void)ctx;
    f.n_respuestas++;
    f.ficha_resp = token;
    f.st_resp = st;
    f.reason_resp = reason;
    f.code_resp = code;
}

static void notify_owner(void *ctx, uint32_t server)
{
    (void)ctx;
    f.n_avisos++;
    f.avisado = server;
}

static void log_end(void *ctx, os_procid_t proc, uint32_t reason, uint32_t code)
{
    (void)ctx;
    (void)proc;
    f.n_registros++;
    f.reason_reg = reason;
    f.code_reg = code;
}

static const struct procs_ops ops = {
    0, task_create, task_create_thread, task_start_thread, task_quiesce, task_destroy, proclife_exit,
    wait_defer, wait_reply, notify_owner, log_end,
};

static struct procs p;

static void preparar(uint32_t max_procs)
{
    const struct procs_config c = { PROC, PERS, max_procs, participantes, 2 };

    memset(&f, 0, sizeof f);
    f.siguiente_pid = 1;
    for (unsigned i = 0; i < GEN_MAX_TASKS; i++)
        f.gen[i] = 1;
    f.ficha = 0x100000001ull;
    procs_init(&p, &ops, &c);
}

static const struct gen_caller pers = { GEN_KIND_SERVER, PERS, 0 };

/* Native caller of the process proc (thread tid). */
static struct gen_caller nativo(os_procid_t proc, uint32_t tid)
{
    struct gen_caller c = { GEN_KIND_NATIVE, os_procid_index(proc), tid };

    return c;
}

static const uint8_t imagen[] = "hijo";

/* Boot process with priority prio. */
static os_procid_t arranque(uint32_t prio)
{
    os_procid_t proc = os_procid(0);

    CHECK_EQ(procs_boot(&p, imagen, 4, prio, &proc), OS_OK);
    return proc;
}

static uint32_t estado(os_procid_t proc)
{
    struct procs_ent *e = procs_find(&p, proc);

    return e != 0 ? e->state : PROCS_FREE;
}

/* --- Tests ---------------------------------------------------------------------------- */

static void secuencia_de_terminacion(void)
{
    os_procid_t proc;

    preparar(63);
    CHECK_EQ(procs_create(&p, &pers, GEN_KIND_OS2, imagen, 4, os_procid(0), &proc), OS_OK);
    CHECK_EQ(f.owner, PERS);
    CHECK_EQ(f.kind, GEN_KIND_OS2);
    CHECK_EQ(p.used, 1);
    f.traza[0] = 0;
    CHECK_EQ(procs_terminate(&p, &pers, proc, PROCS_EXIT, 0), OS_OK);
    /* quiesce, proclife in exit_order and destroy, once each. */
    CHECK(strcmp(f.traza, "quiesce(1) objects(1) memory(1) destroy(1) ") == 0);
    CHECK_EQ(estado(proc), PROCS_FREE);
    CHECK_EQ(p.used, 0);
    /* Without a parent: logged and dropped; asked by its owner: no notice. */
    CHECK_EQ(f.n_registros, 1);
    CHECK_EQ(f.n_avisos, 0);
    CHECK_EQ(procs_terminate(&p, &pers, proc, PROCS_EXIT, 0), OS_NOT_FOUND);
}

static void not_found_cuenta_como_hecho(void)
{
    os_procid_t proc;

    preparar(63);
    CHECK_EQ(procs_create(&p, &pers, GEN_KIND_OS2, imagen, 4, os_procid(0), &proc), OS_OK);
    f.exit_objects = OS_NOT_FOUND;   /* idempotent participant */
    CHECK_EQ(procs_terminate(&p, &pers, proc, PROCS_EXIT, 0), OS_OK);
    CHECK_EQ(estado(proc), PROCS_FREE);
}

static void cleanup_pending_y_reintento(void)
{
    os_procid_t proc, otro;
    uint32_t st = 9, reason = 9, code = 9;
    os_procid_t padre = os_procid(1);

    preparar(63);
    CHECK_EQ(procs_create(&p, &pers, GEN_KIND_OS2, imagen, 4, os_procid(0), &proc), OS_OK);
    CHECK_EQ(procs_create(&p, &pers, GEN_KIND_OS2, imagen, 4, os_procid(0), &otro), OS_OK);
    f.exit_memory = OS_INTERNAL;
    f.traza[0] = 0;
    CHECK_EQ(procs_terminate(&p, &pers, proc, PROCS_EXIT, 3), OS_BUSY);
    CHECK(strcmp(f.traza, "quiesce(1) objects(1) memory(1) ") == 0);
    CHECK_EQ(procs_query(&p, &pers, proc, &st, &padre, &reason, &code), OS_OK);
    CHECK_EQ(st, PROCS_CLEANUP_PENDING);
    CHECK_EQ(reason, PROCS_EXIT);
    CHECK_EQ(code, 3);
    CHECK_EQ(os_procid_v(padre), 0);
    CHECK_EQ(p.used, 2);   /* the PID index is kept until the end */

    /* The retry does not repeat the steps already done. */
    f.exit_memory = OS_OK;
    f.traza[0] = 0;
    CHECK_EQ(procs_query(&p, &pers, otro, &st, &padre, &reason, &code), OS_OK);
    CHECK(strcmp(f.traza, "memory(1) destroy(1) ") == 0);
    CHECK_EQ(st, PROCS_RUNNING);
    CHECK_EQ(estado(proc), PROCS_FREE);
    CHECK_EQ(f.n_registros, 1);
    CHECK_EQ(f.code_reg, 3);

    /* A failing quiesce or destroy also leaves it pending; terminate retries. */
    f.destroy = OS_INTERNAL;
    CHECK_EQ(procs_terminate(&p, &pers, otro, PROCS_KILLED, 1), OS_BUSY);
    f.destroy = OS_OK;
    f.traza[0] = 0;
    CHECK_EQ(procs_terminate(&p, &pers, otro, PROCS_EXIT, 0), OS_NOT_FOUND);   /* retried first */
    CHECK(strcmp(f.traza, "destroy(2) ") == 0);
    CHECK_EQ(f.reason_reg, PROCS_KILLED);
    CHECK_EQ(p.used, 0);
}

static void wait_antes_de_terminar(void)
{
    os_procid_t padre, hijo;
    uint32_t reason = 9, code = 9;
    struct gen_caller c;

    preparar(63);
    padre = arranque(100);
    c = nativo(padre, 2);
    CHECK_EQ(procs_create(&p, &c, GEN_KIND_NATIVE, imagen, 4, padre, &hijo), OS_OK);
    CHECK_EQ(f.owner, PROC);
    CHECK_EQ(f.prio, 100);   /* exact priority of the parent */
    CHECK_EQ(procs_wait(&p, &c, hijo, &reason, &code), OS_OK);
    CHECK_EQ(f.n_respuestas, 0);   /* deferred */
    c = nativo(hijo, 1);
    procs_exit(&p, &c, 7);
    CHECK_EQ(f.n_respuestas, 1);
    CHECK_EQ(f.ficha_resp, 0x100000001ull);
    CHECK_EQ(f.st_resp, OS_OK);
    CHECK_EQ(f.reason_resp, PROCS_EXIT);
    CHECK_EQ(f.code_resp, 7);
    CHECK_EQ(estado(hijo), PROCS_FREE);
    CHECK_EQ(f.n_registros, 0);
    CHECK_EQ(f.n_avisos, 0);   /* owner is proc */
}

static void wait_despues_de_terminar(void)
{
    os_procid_t padre, hijo, viejo;
    uint32_t reason = 9, code = 9, st = 0;
    struct gen_caller c, h;

    preparar(63);
    padre = arranque(80);
    c = nativo(padre, 1);
    CHECK_EQ(procs_create(&p, &c, GEN_KIND_NATIVE, imagen, 4, padre, &hijo), OS_OK);
    procs_fault(&p, hijo, 6);
    CHECK_EQ(estado(hijo), PROCS_EXITED);
    CHECK_EQ(procs_query(&p, &c, hijo, &st, &viejo, &reason, &code), OS_OK);
    CHECK_EQ(st, PROCS_EXITED);
    CHECK_EQ(os_procid_v(viejo), os_procid_v(padre));
    CHECK_EQ(procs_wait(&p, &c, hijo, &reason, &code), OS_OK);
    CHECK_EQ(reason, PROCS_FAULT);
    CHECK_EQ(code, 6);
    CHECK_EQ(f.n_respuestas, 0);   /* answered at once, not deferred */
    CHECK_EQ(estado(hijo), PROCS_FREE);
    CHECK_EQ(procs_wait(&p, &c, hijo, &reason, &code), OS_NOT_FOUND);

    /* A stale procid (other generation) is not found. */
    CHECK_EQ(procs_create(&p, &c, GEN_KIND_NATIVE, imagen, 4, padre, &hijo), OS_OK);
    viejo = os_procid_make(os_procid_index(hijo), os_procid_gen(hijo) - 1);
    CHECK_EQ(procs_wait(&p, &c, viejo, &reason, &code), OS_NOT_FOUND);
    h = nativo(hijo, 1);
    procs_exit(&p, &h, 0);
}

static void padre_que_termina(void)
{
    os_procid_t padre, vivo, muerto, nieto;
    uint32_t reason, code;
    struct gen_caller c, h;

    preparar(63);
    padre = arranque(90);
    c = nativo(padre, 1);
    CHECK_EQ(procs_create(&p, &c, GEN_KIND_NATIVE, imagen, 4, padre, &vivo), OS_OK);
    CHECK_EQ(procs_create(&p, &c, GEN_KIND_NATIVE, imagen, 4, padre, &muerto), OS_OK);
    h = nativo(vivo, 1);
    CHECK_EQ(procs_create(&p, &h, GEN_KIND_NATIVE, imagen, 4, vivo, &nieto), OS_OK);
    h = nativo(muerto, 1);
    procs_exit(&p, &h, 4);
    CHECK_EQ(estado(muerto), PROCS_EXITED);
    CHECK_EQ(procs_wait(&p, &c, vivo, &reason, &code), OS_OK);   /* deferred */

    /* The parent faults: the EXITED child is dropped, the pending wait answered. */
    f.n_registros = 0;
    procs_fault(&p, padre, 14);
    CHECK_EQ(estado(padre), PROCS_FREE);
    CHECK_EQ(estado(muerto), PROCS_FREE);
    CHECK_EQ(f.n_respuestas, 1);
    CHECK_EQ(f.st_resp, OS_INTERRUPTED);
    CHECK_EQ(f.n_registros, 2);   /* the dropped child and the parent */
    /* The live child has no parent now: its end is logged. */
    CHECK_EQ(os_procid_v(procs_find(&p, vivo)->parent), 0);
    h = nativo(vivo, 1);
    procs_exit(&p, &h, 5);
    CHECK_EQ(f.n_registros, 3);
    CHECK_EQ(f.code_reg, 5);
    /* And its own child loses its parent too. */
    CHECK_EQ(os_procid_v(procs_find(&p, nieto)->parent), 0);
    h = nativo(nieto, 1);
    procs_exit(&p, &h, 0);
    CHECK_EQ(p.used, 0);
}

static void banco_lleno(void)
{
    os_procid_t padre, hijo;
    uint32_t reason, code;
    struct gen_caller c, otro_hilo;

    preparar(63);
    padre = arranque(100);
    c = nativo(padre, 1);
    CHECK_EQ(procs_create(&p, &c, GEN_KIND_NATIVE, imagen, 4, padre, &hijo), OS_OK);
    f.ficha = 0;
    CHECK_EQ(procs_wait(&p, &c, hijo, &reason, &code), OS_QUOTA_EXCEEDED);
    f.ficha = 5;
    CHECK_EQ(procs_wait(&p, &c, hijo, &reason, &code), OS_OK);
    /* A second waiting thread for the same child does not fit either. */
    otro_hilo = nativo(padre, 2);
    CHECK_EQ(procs_wait(&p, &otro_hilo, hijo, &reason, &code), OS_QUOTA_EXCEEDED);
}

static void permisos(void)
{
    os_procid_t padre, hijo, ajeno, os2;
    uint32_t reason, code, st;
    os_procid_t q;
    struct gen_caller c, x;
    const struct gen_caller otro_servidor = { GEN_KIND_SERVER, OBJECTS, 0 };
    const struct gen_caller hilo_os2 = { GEN_KIND_OS2, 3, 1 };
    const struct gen_caller pers_hilo = { GEN_KIND_SERVER, PERS, 1 };

    preparar(63);
    padre = arranque(100);
    ajeno = arranque(100);
    c = nativo(padre, 1);
    x = nativo(ajeno, 1);
    CHECK_EQ(procs_create(&p, &c, GEN_KIND_NATIVE, imagen, 4, padre, &hijo), OS_OK);
    CHECK_EQ(procs_create(&p, &hilo_os2, GEN_KIND_NATIVE, imagen, 4, os_procid(0), &q), OS_ACCESS_DENIED);
    CHECK_EQ(procs_create(&p, &otro_servidor, GEN_KIND_OS2, imagen, 4, os_procid(0), &q), OS_ACCESS_DENIED);
    CHECK_EQ(procs_create(&p, &pers_hilo, GEN_KIND_OS2, imagen, 4, os_procid(0), &q), OS_ACCESS_DENIED);
    CHECK_EQ(procs_create(&p, &c, GEN_KIND_OS2, imagen, 4, os_procid(0), &q), OS_INVALID_ARGUMENT);
    CHECK_EQ(procs_create(&p, &c, GEN_KIND_NATIVE, imagen, 4, ajeno, &q), OS_ACCESS_DENIED);
    CHECK_EQ(procs_create(&p, &pers, 3, imagen, 4, os_procid(0), &q), OS_INVALID_ARGUMENT);
    /* parent against the badge (precision of D-197). */
    CHECK_EQ(procs_create(&p, &pers, GEN_KIND_OS2, imagen, 4, os_procid_make(40, 1), &q), OS_ACCESS_DENIED);
    CHECK_EQ(procs_wait(&p, &x, hijo, &reason, &code), OS_ACCESS_DENIED);
    CHECK_EQ(procs_wait(&p, &pers, hijo, &reason, &code), OS_ACCESS_DENIED);
    CHECK_EQ(procs_query(&p, &x, hijo, &st, &q, &reason, &code), OS_ACCESS_DENIED);
    CHECK_EQ(procs_query(&p, &pers, hijo, &st, &q, &reason, &code), OS_ACCESS_DENIED);   /* owner is proc */
    /* terminate: only the owner server; the native parent cannot (milestone 6). */
    CHECK_EQ(procs_terminate(&p, &c, hijo, PROCS_KILLED, 0), OS_ACCESS_DENIED);
    CHECK_EQ(procs_terminate(&p, &pers, hijo, PROCS_KILLED, 0), OS_ACCESS_DENIED);
    CHECK_EQ(procs_create(&p, &pers, GEN_KIND_OS2, imagen, 4, os_procid(0), &os2), OS_OK);
    CHECK_EQ(procs_terminate(&p, &otro_servidor, os2, PROCS_EXIT, 0), OS_ACCESS_DENIED);
    CHECK_EQ(procs_terminate(&p, &pers, os2, 4, 0), OS_INVALID_ARGUMENT);
    CHECK_EQ(procs_cancel(&p, &c, padre, 1), OS_ACCESS_DENIED);
    /* proc.exit of a thread that is not of a native process is ignored. */
    procs_exit(&p, &hilo_os2, 0);
    procs_exit(&p, &pers, 0);
    CHECK_EQ(p.used, 4);
    /* A fault only ends processes of proc. */
    procs_fault(&p, os2, 6);
    CHECK_EQ(estado(os2), PROCS_RUNNING);
}

static void padre_segun_el_llamador(void)
{
    os_procid_t nativo1, propio, hijo, q;
    struct gen_caller c;

    preparar(63);
    nativo1 = arranque(100);   /* owned by proc */
    c = nativo(nativo1, 1);
    /* A native process: its own procid or 0; anything else is denied. */
    CHECK_EQ(procs_create(&p, &c, GEN_KIND_NATIVE, imagen, 4, nativo1, &hijo), OS_OK);
    CHECK_EQ(procs_create(&p, &c, GEN_KIND_NATIVE, imagen, 4, os_procid(0), &q), OS_OK);
    CHECK_EQ(os_procid_v(procs_find(&p, q)->parent), 0);
    CHECK_EQ(procs_create(&p, &c, GEN_KIND_NATIVE, imagen, 4, hijo, &q), OS_ACCESS_DENIED);   /* its child */
    CHECK_EQ(procs_create(&p, &c, GEN_KIND_NATIVE, imagen, 4,
                          os_procid_make(os_procid_index(nativo1), os_procid_gen(nativo1) + 1), &q),
             OS_ACCESS_DENIED);   /* itself with another generation */
    /* The personality: 0 or a live process it owns. */
    CHECK_EQ(procs_create(&p, &pers, GEN_KIND_NATIVE, imagen, 4, os_procid(0), &propio), OS_OK);
    CHECK_EQ(procs_create(&p, &pers, GEN_KIND_NATIVE, imagen, 4, propio, &q), OS_OK);
    CHECK_EQ(os_procid_v(procs_find(&p, q)->parent), os_procid_v(propio));
    CHECK_EQ(procs_create(&p, &pers, GEN_KIND_OS2, imagen, 4, nativo1, &q), OS_ACCESS_DENIED);   /* owned by proc */
    CHECK_EQ(procs_create(&p, &pers, GEN_KIND_OS2, imagen, 4, os_procid_make(50, 1), &q), OS_ACCESS_DENIED);
    /* A process that is no longer running is not a valid parent either. */
    c = nativo(propio, 1);
    procs_exit(&p, &c, 0);
    CHECK_EQ(procs_create(&p, &pers, GEN_KIND_NATIVE, imagen, 4, propio, &q), OS_ACCESS_DENIED);
}

static void limite_y_errores_de_create(void)
{
    os_procid_t a, b;
    struct gen_caller c;

    preparar(2);
    a = arranque(100);
    c = nativo(a, 1);
    CHECK_EQ(procs_create(&p, &pers, GEN_KIND_OS2, imagen, 4, os_procid(0), &b), OS_OK);
    CHECK_EQ(procs_create(&p, &pers, GEN_KIND_OS2, imagen, 4, os_procid(0), &b), OS_QUOTA_EXCEEDED);
    CHECK_EQ(procs_create(&p, &c, GEN_KIND_NATIVE, imagen, 4, a, &b), OS_QUOTA_EXCEEDED);

    /* task.create statuses pass through; a failing thread 1 undoes the task. */
    preparar(63);
    a = arranque(100);
    c = nativo(a, 1);
    f.create = OS_NOT_FOUND;
    CHECK_EQ(procs_create(&p, &c, GEN_KIND_NATIVE, imagen, 4, a, &b), OS_NOT_FOUND);
    f.create = OS_OK;
    f.create_thread = OS_NO_MEMORY;
    f.traza[0] = 0;
    CHECK_EQ(procs_create(&p, &c, GEN_KIND_NATIVE, imagen, 4, a, &b), OS_NO_MEMORY);
    CHECK(strcmp(f.traza, "create(2) hilo(2) quiesce(2) destroy(2) ") == 0);
    CHECK_EQ(p.used, 1);
    f.create_thread = OS_ALREADY_EXISTS;
    CHECK_EQ(procs_create(&p, &c, GEN_KIND_NATIVE, imagen, 4, a, &b), OS_INTERNAL);
}

static void avisos_y_arranque(void)
{
    os_procid_t proc, b;
    struct gen_caller c;

    /* A native process of the personality that calls proc.exit: notice to its owner. */
    preparar(63);
    CHECK_EQ(procs_create(&p, &pers, GEN_KIND_NATIVE, imagen, 4, os_procid(0), &proc), OS_OK);
    CHECK(strstr(f.traza, "hilo") == 0);   /* the personality starts its threads */
    c = nativo(proc, 1);
    procs_exit(&p, &c, 0);
    CHECK_EQ(f.n_avisos, 1);
    CHECK_EQ(f.avisado, PERS);

    /* Boot process: owner proc, no parent, thread 1 with its priority. */
    f.traza[0] = 0;
    b = arranque(150);
    CHECK(strcmp(f.traza, "create(2) hilo(2) arranque(2) ") == 0);
    CHECK_EQ(f.owner, PROC);
    CHECK_EQ(f.kind, GEN_KIND_NATIVE);
    CHECK_EQ(f.prio, 150);
    CHECK_EQ(os_procid_v(procs_find(&p, b)->parent), 0);
    c = nativo(b, 1);
    procs_exit(&p, &c, 0);
    CHECK_EQ(f.n_avisos, 1);   /* owner proc: no notice */
}

static void cancelar(void)
{
    os_procid_t padre, hijo;
    uint32_t reason, code;
    struct gen_caller c, h;
    const struct gen_caller servidor = { GEN_KIND_SERVER, OBJECTS, 0 };

    preparar(63);
    padre = arranque(100);
    c = nativo(padre, 3);
    CHECK_EQ(procs_create(&p, &c, GEN_KIND_NATIVE, imagen, 4, padre, &hijo), OS_OK);
    CHECK_EQ(procs_wait(&p, &c, hijo, &reason, &code), OS_OK);
    CHECK_EQ(procs_cancel(&p, &servidor, padre, 2), OS_OK);   /* another thread: nothing */
    CHECK_EQ(f.n_respuestas, 0);
    CHECK_EQ(procs_cancel(&p, &servidor, padre, 3), OS_OK);
    CHECK_EQ(f.n_respuestas, 1);
    CHECK_EQ(f.st_resp, OS_INTERRUPTED);
    /* The child keeps running and can be waited again. */
    CHECK_EQ(estado(hijo), PROCS_RUNNING);
    f.ficha = 9;
    CHECK_EQ(procs_wait(&p, &c, hijo, &reason, &code), OS_OK);
    h = nativo(hijo, 1);
    procs_exit(&p, &h, 2);
    CHECK_EQ(f.n_respuestas, 2);
    CHECK_EQ(f.ficha_resp, 9);
    CHECK_EQ(f.code_resp, 2);
}

int main(void)
{
    PRUEBA(secuencia_de_terminacion);
    PRUEBA(not_found_cuenta_como_hecho);
    PRUEBA(cleanup_pending_y_reintento);
    PRUEBA(wait_antes_de_terminar);
    PRUEBA(wait_despues_de_terminar);
    PRUEBA(padre_que_termina);
    PRUEBA(banco_lleno);
    PRUEBA(permisos);
    PRUEBA(padre_segun_el_llamador);
    PRUEBA(limite_y_errores_de_create);
    PRUEBA(avisos_y_arranque);
    PRUEBA(cancelar);
    return PRUEBA_FIN();
}
