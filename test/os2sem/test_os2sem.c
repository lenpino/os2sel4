/*
 * Host tests of lib/os2sem (Spec SM, R2 to R4): the table of handles, Create, Close
 * and Query, with sentinels in every output (D-246, 4): an output that the API
 * does not write must come back with the value it had. The state of owner
 * died is set by hand, because what leads to it (the end of the owner thread)
 * belongs to R5.
 */

#include "gen_errors.h"
#include "os2sem.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

#define SENT 0xEEEEEEEEu   /* sentinel of an output that must stay as it was */

static struct os2sem s;

#define PROC_A 0x10001ull
#define PROC_B 0x10002ull
#define SLOT_A 0u
#define SLOT_B 1u

static const struct os2sem_quien YO = { 5, 2, 7 };
static const struct os2sem_quien OTRO = { 5, 3, 1 };

static uint32_t crear(uint32_t slot, uint64_t proc, struct os2sem_quien q, uint32_t owned, uint32_t *h)
{
    return os2sem_crear(&s, slot, proc, q, 0, 0, owned, SENT, h);
}

static void formato_del_handle(void)
{
    uint32_t a = 0, b = 0, c = 0;

    os2sem_init(&s);
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 0, &a), 0);
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 0, &b), 0);
    CHECK(a != 0 && b != 0 && a != b);
    CHECK_EQ(a & 0xFFFFu, 1);
    CHECK_EQ(b & 0xFFFFu, 2);
    CHECK_EQ(a >> 16, 1);
    /* Closed and created again: the index is reused with a newer generation. */
    CHECK_EQ(os2sem_cerrar(&s, SLOT_A, PROC_A, a), 0);
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 0, &c), 0);
    CHECK_EQ(c & 0xFFFFu, 1);
    CHECK_EQ(c >> 16, 2);
    CHECK(c != a);
    /* The old handle names the same index but not the same generation. */
    CHECK_EQ(os2sem_cerrar(&s, SLOT_A, PROC_A, a), ERROR_INVALID_HANDLE);
    CHECK_EQ(os2sem_cerrar(&s, SLOT_A, PROC_A, c), 0);
}

static void validacion_de_create(void)
{
    uint32_t h = 0, pid, tid, cnt;

    os2sem_init(&s);
    /* A name: 50, temporary deviation of os2sel4 (D-219, 6). The output stays as it came. */
    h = 0;
    CHECK_EQ(os2sem_crear(&s, SLOT_A, PROC_A, YO, 0x12345678u, 0, 0, SENT, &h), ERROR_NOT_SUPPORTED);
    CHECK_EQ(h, SENT);
    CHECK_EQ(os2sem_crear(&s, SLOT_A, PROC_A, YO, 0, OS2SEM_DC_SEM_SHARED, 0, SENT, &h), ERROR_NOT_SUPPORTED);
    CHECK_EQ(h, SENT);
    CHECK_EQ(os2sem_crear(&s, SLOT_A, PROC_A, YO, 1, OS2SEM_DC_SEM_SHARED, 1, SENT, &h), ERROR_NOT_SUPPORTED);
    CHECK_EQ(h, SENT);
    /* A bit of flAttr other than DC_SEM_SHARED: 87, also with a name. */
    CHECK_EQ(os2sem_crear(&s, SLOT_A, PROC_A, YO, 0, 0x2u, 0, SENT, &h), ERROR_INVALID_PARAMETER);
    CHECK_EQ(h, SENT);
    CHECK_EQ(os2sem_crear(&s, SLOT_A, PROC_A, YO, 1, 0x80000000u, 0, SENT, &h), ERROR_INVALID_PARAMETER);
    CHECK_EQ(h, SENT);
    CHECK_EQ(os2sem_crear(&s, SLOT_A, PROC_A, YO, 0, 0xFFFFFFFFu, 0, SENT, &h), ERROR_INVALID_PARAMETER);
    /* A slot that does not exist, or a procid 0: 8. */
    CHECK_EQ(os2sem_crear(&s, OS2SEM_MAX_PROCS, PROC_A, YO, 0, 0, 0, SENT, &h), ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(h, SENT);
    CHECK_EQ(os2sem_crear(&s, SLOT_A, 0, YO, 0, 0, 0, SENT, &h), ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(h, SENT);
    /* None of those consumed an entry: the first valid one is index 1. */
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 0, &h), 0);
    CHECK_EQ(h & 0xFFFFu, 1);
    /* A nonzero fState with no other flag is a valid owned mutex. */
    CHECK_EQ(os2sem_crear(&s, SLOT_A, PROC_A, YO, 0, 0, 0xFFu, SENT, &h), 0);
    pid = tid = cnt = SENT;
    CHECK_EQ(os2sem_consultar(&s, SLOT_A, PROC_A, h, SENT, SENT, SENT, &pid, &tid, &cnt), 0);
    CHECK_EQ(cnt, 1);
}

static void tabla_llena(void)
{
    uint32_t h[OS2SEM_MAX_SEMS + 1], extra = 0, i;

    os2sem_init(&s);
    for (i = 0; i < OS2SEM_MAX_SEMS; i++)
        CHECK_EQ(crear(SLOT_A, PROC_A, YO, 0, &h[i]), 0);
    /* One more than os2_max_sems: 290, and the output stays as it came. */
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 0, &extra), ERROR_TOO_MANY_HANDLES);
    CHECK_EQ(extra, SENT);
    /* Another process has a table of its own. */
    CHECK_EQ(crear(SLOT_B, PROC_B, YO, 0, &extra), 0);
    /* Closing one makes room for exactly one. */
    CHECK_EQ(os2sem_cerrar(&s, SLOT_A, PROC_A, h[7]), 0);
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 0, &h[OS2SEM_MAX_SEMS]), 0);
    CHECK_EQ(h[OS2SEM_MAX_SEMS] & 0xFFFFu, 8);
    extra = SENT;
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 0, &extra), ERROR_TOO_MANY_HANDLES);
    CHECK_EQ(extra, SENT);
}

static void handles_invalidos(void)
{
    static const uint32_t malos[] = { 0, 0xFFFFFFFFu, SENT, 0x00010000u, 0x00010000u + OS2SEM_MAX_SEMS + 1u,
                                      0x00020001u, 0x00000001u, 0x80000000u };
    uint32_t h = 0, pid, tid, cnt, i;

    os2sem_init(&s);
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 0, &h), 0);
    for (i = 0; i < sizeof malos / sizeof malos[0]; i++) {
        CHECK_EQ(os2sem_cerrar(&s, SLOT_A, PROC_A, malos[i]), ERROR_INVALID_HANDLE);
        pid = tid = cnt = SENT;
        CHECK_EQ(os2sem_consultar(&s, SLOT_A, PROC_A, malos[i], SENT, SENT, SENT, &pid, &tid, &cnt),
                 ERROR_INVALID_HANDLE);
    }
    /* The valid one was not touched. */
    CHECK_EQ(os2sem_cerrar(&s, SLOT_A, PROC_A, h), 0);
}

static void consulta_con_centinelas(void)
{
    uint32_t h = 0, pid, tid, cnt;

    os2sem_init(&s);
    /* Invalid handle: 6, and none of the three outputs is written (D-246, 4). */
    pid = tid = cnt = 0;
    CHECK_EQ(os2sem_consultar(&s, SLOT_A, PROC_A, 0x00010001u, 0x5555u, 0x1111u, 0x2222u, &pid, &tid, &cnt),
             ERROR_INVALID_HANDLE);
    CHECK_EQ(pid, 0x5555u);
    CHECK_EQ(tid, 0x1111u);
    CHECK_EQ(cnt, 0x2222u);
    /* Free: 0, PID and TID as they came, count 0 (the only output written). */
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 0, &h), 0);
    pid = tid = cnt = 0;
    CHECK_EQ(os2sem_consultar(&s, SLOT_A, PROC_A, h, 0x5555u, 0x1111u, 0x2222u, &pid, &tid, &cnt), 0);
    CHECK_EQ(pid, 0x5555u);
    CHECK_EQ(tid, 0x1111u);
    CHECK_EQ(cnt, 0);
    /* Owned: PID, TID and count of the owner, not the sentinels. */
    CHECK_EQ(os2sem_cerrar(&s, SLOT_A, PROC_A, h), 0);
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 1, &h), 0);
    pid = tid = cnt = 0;
    CHECK_EQ(os2sem_consultar(&s, SLOT_A, PROC_A, h, SENT, SENT, SENT, &pid, &tid, &cnt), 0);
    CHECK_EQ(pid, YO.pid);
    CHECK_EQ(tid, YO.tid);
    CHECK_EQ(cnt, 1);
}

static void cierre(void)
{
    uint32_t h = 0, pid, tid, cnt;

    os2sem_init(&s);
    /* Free: 0, and the handle is gone for good. */
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 0, &h), 0);
    CHECK_EQ(os2sem_cerrar(&s, SLOT_A, PROC_A, h), 0);
    CHECK_EQ(os2sem_cerrar(&s, SLOT_A, PROC_A, h), ERROR_INVALID_HANDLE);
    pid = tid = cnt = SENT;
    CHECK_EQ(os2sem_consultar(&s, SLOT_A, PROC_A, h, SENT, SENT, SENT, &pid, &tid, &cnt), ERROR_INVALID_HANDLE);
    /* With an owner (the caller's own, or another thread's): 301, still there. */
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 1, &h), 0);
    CHECK_EQ(os2sem_cerrar(&s, SLOT_A, PROC_A, h), ERROR_SEM_BUSY);
    CHECK_EQ(crear(SLOT_A, PROC_A, OTRO, 1, &h), 0);
    CHECK_EQ(os2sem_cerrar(&s, SLOT_A, PROC_A, h), ERROR_SEM_BUSY);
    CHECK_EQ(os2sem_consultar(&s, SLOT_A, PROC_A, h, SENT, SENT, SENT, &pid, &tid, &cnt), 0);
    CHECK_EQ(tid, OTRO.tid);
}

static struct os2sem_entrada *entrada(uint32_t slot, uint32_t h)
{
    return &s.p[slot].e[(h & 0xFFFFu) - 1u];
}

static void dueno_muerto(void)
{
    uint32_t h = 0, pid, tid, cnt;
    struct os2sem_entrada *e;

    os2sem_init(&s);
    CHECK_EQ(crear(SLOT_A, PROC_A, OTRO, 1, &h), 0);
    /* The state R5 will leave: the owner died, its data stay as history. */
    e = entrada(SLOT_A, h);
    e->estado = OS2SEM_DUENO_MUERTO;
    e->cuenta = 1;
    /* Query: 105, PID and TID of the dead owner, count 1; nothing is a sentinel. */
    pid = tid = cnt = SENT;
    CHECK_EQ(os2sem_consultar(&s, SLOT_A, PROC_A, h, SENT, SENT, SENT, &pid, &tid, &cnt), ERROR_SEM_OWNER_DIED);
    CHECK_EQ(pid, OTRO.pid);
    CHECK_EQ(tid, OTRO.tid);
    CHECK_EQ(cnt, 1);
    /* A new thread that reuses the TID (another generation) is not confused with it: the data are by value. */
    CHECK_EQ(e->dueno.gen, OTRO.gen);
    /* Close in owner died: 0 (observed, D-246); then the handle is invalid. */
    CHECK_EQ(os2sem_cerrar(&s, SLOT_A, PROC_A, h), 0);
    CHECK_EQ(os2sem_cerrar(&s, SLOT_A, PROC_A, h), ERROR_INVALID_HANDLE);
}

static void por_proceso(void)
{
    uint32_t h = 0, pid, tid, cnt;

    os2sem_init(&s);
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 0, &h), 0);
    /* The handle of one process names nothing in another. */
    CHECK_EQ(os2sem_cerrar(&s, SLOT_B, PROC_B, h), ERROR_INVALID_HANDLE);
    pid = tid = cnt = SENT;
    CHECK_EQ(os2sem_consultar(&s, SLOT_B, PROC_B, h, SENT, SENT, SENT, &pid, &tid, &cnt), ERROR_INVALID_HANDLE);
    CHECK_EQ(os2sem_cerrar(&s, SLOT_A, PROC_A, h), 0);
    /* A new process in the slot (another procid) finds no handle of the previous one. */
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 1, &h), 0);
    CHECK_EQ(os2sem_cerrar(&s, SLOT_A, PROC_A + 0x100ull, h), ERROR_INVALID_HANDLE);
    CHECK_EQ(crear(SLOT_A, PROC_A + 0x100ull, YO, 0, &h), 0);
    CHECK_EQ(h & 0xFFFFu, 1);
    CHECK_EQ(h >> 16, 1);
}

static uint32_t azar(uint32_t n);

/* --- R3: DosRequestMutexSem and DosReleaseMutexSem ----------------------------------- */

/* Simulated backend: tokens are consecutive numbers, replies are recorded. */
static uint64_t sig_ficha;
static int banco_lleno;
static struct { uint64_t ficha; uint32_t rc; } resp[64];
static unsigned nresp;
static unsigned dadas;      /* tokens handed out */

static uint64_t guardar(void *ctx)
{
    (void)ctx;
    if (banco_lleno)
        return 0;
    dadas++;
    return ++sig_ficha;
}

static void responder(void *ctx, uint64_t ficha, uint32_t rc)
{
    (void)ctx;
    if (nresp < sizeof resp / sizeof resp[0]) {
        resp[nresp].ficha = ficha;
        resp[nresp].rc = rc;
    }
    nresp++;
}

/* Simulated clock and time server: the clock, the failure switches and the alarm slot of the server. */
static uint64_t reloj_t;
static int reloj_ok;
static int armar_ok;
static uint64_t alarma_sim;     /* instant armed in time, 0 if none */
static unsigned armadas;        /* calls to armar */

static unsigned relojes;        /* reads of the clock */

static bool ahora(void *ctx, uint64_t *t)
{
    (void)ctx;
    relojes++;
    if (!reloj_ok)
        return false;
    *t = reloj_t;
    return true;
}

static bool armar(void *ctx, uint64_t instante)
{
    (void)ctx;
    armadas++;
    if (!armar_ok)
        return false;
    alarma_sim = instante;
    return true;
}

static uint64_t soltadas[64];   /* tokens dropped without a reply (R5) */
static unsigned nsoltadas;

static void descartar(void *ctx, uint64_t ficha)
{
    (void)ctx;
    if (nsoltadas < sizeof soltadas / sizeof soltadas[0])
        soltadas[nsoltadas] = ficha;
    nsoltadas++;
}

static const struct os2sem_ops OPS = { 0, guardar, responder, ahora, armar, descartar };

static void reiniciar(void)
{
    os2sem_init(&s);
    sig_ficha = 0;
    banco_lleno = 0;
    nresp = 0;
    nsoltadas = 0;
    relojes = 0;
    dadas = 0;
    reloj_t = 1000;
    reloj_ok = 1;
    armar_ok = 1;
    alarma_sim = 0;
    armadas = 0;
}

static uint32_t pedir(struct os2sem_quien q, uint32_t h, uint64_t plazo)
{
    return os2sem_pedir(&s, SLOT_A, PROC_A, q, h, plazo, &OPS);
}

static uint32_t liberar(struct os2sem_quien q, uint32_t h)
{
    return os2sem_liberar(&s, SLOT_A, PROC_A, q, h, &OPS);
}

static void consulta(uint32_t h, uint32_t *tid, uint32_t *cnt)
{
    uint32_t pid = SENT;

    *tid = *cnt = SENT;
    CHECK_EQ(os2sem_consultar(&s, SLOT_A, PROC_A, h, SENT, SENT, SENT, &pid, tid, cnt), 0);
}

static void pedir_libre_y_anidar(void)
{
    uint32_t h = 0, tid, cnt;

    reiniciar();
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 0, &h), 0);
    CHECK_EQ(pedir(YO, h, OS2SEM_PLAZO_INDEFINIDO), 0);
    consulta(h, &tid, &cnt);
    CHECK_EQ(tid, YO.tid);
    CHECK_EQ(cnt, 1);
    CHECK_EQ(pedir(YO, h, OS2SEM_PLAZO_INMEDIATO), 0);
    CHECK_EQ(pedir(YO, h, 12345), 0);          /* the deadline does not matter to its owner */
    consulta(h, &tid, &cnt);
    CHECK_EQ(cnt, 3);
    CHECK_EQ(dadas, 0);                        /* no wait was deferred */
    /* A mutex created owned is the same as one requested. */
    CHECK_EQ(liberar(YO, h), 0);
    CHECK_EQ(liberar(YO, h), 0);
    CHECK_EQ(liberar(YO, h), 0);
    consulta(h, &tid, &cnt);
    CHECK_EQ(cnt, 0);
    CHECK_EQ(tid, SENT);                       /* free: the TID is not written */
}

static void limite_de_anidamiento(void)
{
    uint32_t h = 0, tid, cnt, i;

    reiniciar();
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 0, &h), 0);
    for (i = 0; i < OS2SEM_CUENTA_MAX; i++)
        CHECK_EQ(pedir(YO, h, OS2SEM_PLAZO_INMEDIATO), 0);
    /* SEMMTX (ArcaOS 20.45): the request 65 536 gives 103 and the count stays at 65 535. */
    CHECK_EQ(pedir(YO, h, OS2SEM_PLAZO_INMEDIATO), ERROR_TOO_MANY_SEM_REQUESTS);
    consulta(h, &tid, &cnt);
    CHECK_EQ(cnt, OS2SEM_CUENTA_MAX);
    for (i = 0; i < OS2SEM_CUENTA_MAX; i++)
        CHECK_EQ(liberar(YO, h), 0);
    CHECK_EQ(liberar(YO, h), ERROR_NOT_OWNER);   /* the 65 536th release: 288 */
}

static void ocupado_inmediato(void)
{
    uint32_t h = 0, tid, cnt;

    reiniciar();
    CHECK_EQ(crear(SLOT_A, PROC_A, OTRO, 1, &h), 0);
    /* Owned by another thread, plazo 0: 640 at once, nothing deferred, nothing changes. */
    CHECK_EQ(pedir(YO, h, OS2SEM_PLAZO_INMEDIATO), ERROR_TIMEOUT);
    CHECK_EQ(dadas, 0);
    consulta(h, &tid, &cnt);
    CHECK_EQ(tid, OTRO.tid);
    CHECK_EQ(cnt, 1);
}

static void espera_y_liberacion(void)
{
    uint32_t h = 0, tid, cnt;
    struct os2sem_quien b = { 5, 4, 1 }, c = { 5, 5, 1 };

    reiniciar();
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 1, &h), 0);
    CHECK_EQ(pedir(OTRO, h, OS2SEM_PLAZO_INDEFINIDO), OS2SEM_DIFERIDA);
    CHECK_EQ(pedir(b, h, OS2SEM_PLAZO_INDEFINIDO), OS2SEM_DIFERIDA);
    CHECK_EQ(pedir(c, h, OS2SEM_PLAZO_INDEFINIDO), OS2SEM_DIFERIDA);
    CHECK_EQ(nresp, 0);
    CHECK_EQ(s.p[SLOT_A].e[(h & 0xFFFFu) - 1u].nesperas, 3);
    /* A nested owner: the first release only lowers the count. */
    CHECK_EQ(pedir(YO, h, OS2SEM_PLAZO_INMEDIATO), 0);
    CHECK_EQ(liberar(YO, h), 0);
    CHECK_EQ(nresp, 0);
    /* The last release gives the mutex to the first waiter (provisional FIFO), answered once with 0. */
    CHECK_EQ(liberar(YO, h), 0);
    CHECK_EQ(nresp, 1);
    CHECK_EQ(resp[0].ficha, 1);
    CHECK_EQ(resp[0].rc, 0);
    consulta(h, &tid, &cnt);
    CHECK_EQ(tid, OTRO.tid);
    CHECK_EQ(cnt, 1);
    CHECK_EQ(s.p[SLOT_A].e[(h & 0xFFFFu) - 1u].nesperas, 2);
    /* The former owner no longer owns it. */
    CHECK_EQ(liberar(YO, h), ERROR_NOT_OWNER);
    CHECK_EQ(liberar(OTRO, h), 0);
    CHECK_EQ(resp[1].ficha, 2);
    CHECK_EQ(liberar(b, h), 0);
    CHECK_EQ(resp[2].ficha, 3);
    CHECK_EQ(liberar(c, h), 0);
    CHECK_EQ(nresp, 3);                      /* nobody was left to answer */
    consulta(h, &tid, &cnt);
    CHECK_EQ(cnt, 0);
    CHECK_EQ(os2sem_cerrar(&s, SLOT_A, PROC_A, h), 0);
}

static void liberacion_ajena(void)
{
    uint32_t h = 0;
    struct os2sem_quien reutiliza = { OTRO.pid, OTRO.tid, OTRO.gen + 1 };

    reiniciar();
    CHECK_EQ(crear(SLOT_A, PROC_A, OTRO, 1, &h), 0);
    CHECK_EQ(liberar(YO, h), ERROR_NOT_OWNER);                 /* another thread */
    CHECK_EQ(liberar(reutiliza, h), ERROR_NOT_OWNER);          /* the same TID, another generation (D-219) */
    CHECK_EQ(liberar(OTRO, h), 0);
    CHECK_EQ(liberar(OTRO, h), ERROR_NOT_OWNER);               /* free */
    /* Another pid with the same TID and generation is not the owner either. */
    CHECK_EQ(crear(SLOT_A, PROC_A, OTRO, 1, &h), 0);
    CHECK_EQ(liberar((struct os2sem_quien){ OTRO.pid + 1, OTRO.tid, OTRO.gen }, h), ERROR_NOT_OWNER);
}

static void dueno_muerto_pedir_y_liberar(void)
{
    uint32_t h = 0, pid, tid, cnt;
    struct os2sem_entrada *e;

    reiniciar();
    CHECK_EQ(crear(SLOT_A, PROC_A, OTRO, 1, &h), 0);
    e = entrada(SLOT_A, h);
    e->estado = OS2SEM_DUENO_MUERTO;
    e->cuenta = 1;
    /* D-246 (2): every request, release and query answers 105 and changes nothing, also for a new
     * thread that reuses the TID of the dead owner. */
    CHECK_EQ(pedir(YO, h, OS2SEM_PLAZO_INMEDIATO), ERROR_SEM_OWNER_DIED);
    CHECK_EQ(pedir(YO, h, OS2SEM_PLAZO_INDEFINIDO), ERROR_SEM_OWNER_DIED);
    CHECK_EQ(pedir(OTRO, h, 77), ERROR_SEM_OWNER_DIED);
    CHECK_EQ(liberar(YO, h), ERROR_SEM_OWNER_DIED);
    CHECK_EQ(liberar((struct os2sem_quien){ OTRO.pid, OTRO.tid, OTRO.gen + 1 }, h), ERROR_SEM_OWNER_DIED);
    CHECK_EQ(dadas, 0);
    CHECK_EQ(e->estado, OS2SEM_DUENO_MUERTO);
    CHECK_EQ(e->nesperas, 0);
    pid = tid = cnt = SENT;
    CHECK_EQ(os2sem_consultar(&s, SLOT_A, PROC_A, h, SENT, SENT, SENT, &pid, &tid, &cnt), ERROR_SEM_OWNER_DIED);
    CHECK_EQ(tid, OTRO.tid);
    CHECK_EQ(cnt, 1);
}

static void invalidos_y_banco_lleno(void)
{
    uint32_t h = 0, tid, cnt, i;

    reiniciar();
    CHECK_EQ(pedir(YO, 0, OS2SEM_PLAZO_INMEDIATO), ERROR_INVALID_HANDLE);
    CHECK_EQ(liberar(YO, SENT), ERROR_INVALID_HANDLE);
    CHECK_EQ(crear(SLOT_A, PROC_A, OTRO, 1, &h), 0);
    CHECK_EQ(os2sem_pedir(&s, OS2SEM_MAX_PROCS, PROC_A, YO, h, 0, &OPS), ERROR_INVALID_HANDLE);
    /* The bank of deferred replies is full: 8, and the request leaves no trace. */
    banco_lleno = 1;
    CHECK_EQ(pedir(YO, h, OS2SEM_PLAZO_INDEFINIDO), ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(entrada(SLOT_A, h)->nesperas, 0);
    banco_lleno = 0;
    /* The queue is full (it cannot happen: one wait per thread): 8. */
    for (i = 0; i < OS2SEM_MAX_ESPERAS; i++)
        CHECK_EQ(pedir((struct os2sem_quien){ 5, 100 + i, 1 }, h, OS2SEM_PLAZO_INDEFINIDO), OS2SEM_DIFERIDA);
    CHECK_EQ(pedir(YO, h, OS2SEM_PLAZO_INDEFINIDO), ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(dadas, OS2SEM_MAX_ESPERAS);
    /* Closing a mutex that has an owner (and waiters) gives 301. */
    CHECK_EQ(os2sem_cerrar(&s, SLOT_A, PROC_A, h), ERROR_SEM_BUSY);
    consulta(h, &tid, &cnt);
    CHECK_EQ(tid, OTRO.tid);
}

#define HILOS 5u

/*
 * Random requests and releases of HILOS threads on two mutexes against a
 * reference model (owner, count and FIFO of waiters). A thread that waits does
 * not act (it is blocked); every token is answered at most once, only by a
 * release of the owner, only when its waiter reaches the head, and a waiter
 * that has been answered owns the mutex with count 1. At the end of each
 * sequence the owners release everything and no token is left unanswered.
 */
static void propiedad_de_espera(void)
{
    unsigned seq, paso;

    for (seq = 0; seq < 20000; seq++) {
        struct { int dueno; uint32_t cuenta; int cola[HILOS]; uint64_t fichas[HILOS]; unsigned n; } m[2] = {
            { -1, 0, { 0 }, { 0 }, 0 }, { -1, 0, { 0 }, { 0 }, 0 } };
        int espera[HILOS];     /* mutex a thread waits on, or -1 */
        uint32_t h[2] = { 0, 0 };
        unsigned t, k;

        reiniciar();
        CHECK_EQ(crear(SLOT_A, PROC_A, YO, 0, &h[0]), 0);
        CHECK_EQ(crear(SLOT_A, PROC_A, YO, 0, &h[1]), 0);
        for (t = 0; t < HILOS; t++)
            espera[t] = -1;
        for (paso = 0; paso < 60; paso++) {
            t = azar(HILOS);
            k = azar(2);
            struct os2sem_quien q = { 5, 10 + t, 1 + t };

            if (espera[t] >= 0)
                continue;
            if (azar(2)) {
                uint32_t modo = azar(3), rc;
                uint64_t plazo = modo == 0 ? OS2SEM_PLAZO_INMEDIATO : OS2SEM_PLAZO_INDEFINIDO;
                unsigned antes = nresp;

                rc = pedir(q, h[k], plazo);
                CHECK_EQ(nresp, antes);   /* a request never answers a deferred reply */
                if (m[k].dueno < 0) {
                    CHECK_EQ(rc, 0);
                    m[k].dueno = (int)t;
                    m[k].cuenta = 1;
                } else if (m[k].dueno == (int)t) {
                    CHECK_EQ(rc, 0);
                    m[k].cuenta++;
                } else if (plazo == OS2SEM_PLAZO_INMEDIATO) {
                    CHECK_EQ(rc, ERROR_TIMEOUT);
                } else {
                    CHECK_EQ(rc, OS2SEM_DIFERIDA);
                    m[k].cola[m[k].n] = (int)t;
                    m[k].fichas[m[k].n++] = sig_ficha;
                    espera[t] = (int)k;
                }
            } else {
                unsigned antes = nresp;
                uint32_t rc = liberar(q, h[k]);

                if (m[k].dueno != (int)t) {
                    CHECK_EQ(rc, ERROR_NOT_OWNER);
                    CHECK_EQ(nresp, antes);
                } else {
                    CHECK_EQ(rc, 0);
                    if (--m[k].cuenta > 0) {
                        CHECK_EQ(nresp, antes);
                    } else if (m[k].n == 0) {
                        m[k].dueno = -1;
                        CHECK_EQ(nresp, antes);
                    } else {
                        unsigned i, w = (unsigned)m[k].cola[0];

                        CHECK_EQ(nresp, antes + 1);
                        CHECK_EQ(resp[antes].ficha, m[k].fichas[0]);
                        CHECK_EQ(resp[antes].rc, 0);
                        for (i = 1; i < m[k].n; i++) {
                            m[k].cola[i - 1] = m[k].cola[i];
                            m[k].fichas[i - 1] = m[k].fichas[i];
                        }
                        m[k].n--;
                        m[k].dueno = (int)w;
                        m[k].cuenta = 1;
                        espera[w] = -1;
                    }
                }
            }
        }
        /* The owners release everything: every token handed out ends up answered exactly once. */
        for (k = 0; k < 2; k++) {
            while (m[k].dueno >= 0) {
                struct os2sem_quien q = { 5, 10 + (uint32_t)m[k].dueno, 1 + (uint32_t)m[k].dueno };

                CHECK_EQ(liberar(q, h[k]), 0);
                if (--m[k].cuenta == 0) {
                    if (m[k].n == 0) {
                        m[k].dueno = -1;
                    } else {
                        unsigned i;

                        m[k].dueno = m[k].cola[0];
                        m[k].cuenta = 1;
                        for (i = 1; i < m[k].n; i++) {
                            m[k].cola[i - 1] = m[k].cola[i];
                            m[k].fichas[i - 1] = m[k].fichas[i];
                        }
                        m[k].n--;
                    }
                }
            }
        }
        CHECK_EQ(nresp, dadas);
        {
            unsigned i, j;

            for (i = 0; i < nresp && i < sizeof resp / sizeof resp[0]; i++) {
                for (j = 0; j < i; j++)
                    CHECK(resp[j].ficha != resp[i].ficha);
            }
        }
    }
}

static uint64_t semilla = 987654321;

static uint32_t azar(uint32_t n)
{
    semilla = semilla * 6364136223846793005ull + 1442695040888963407ull;
    return (uint32_t)(semilla >> 33) % n;
}

/* --- R4: deadlines and the alarm (D-218) --------------------------------------------- */

/* The time server fires the alarm when the clock reaches it: the slot is emptied, then os2sem is told. */
static void disparar_vencidas(void)
{
    unsigned vueltas;

    /* Bounded: an alarm that is armed again for an instant already reached would loop for ever. */
    for (vueltas = 0; vueltas < 8 && alarma_sim != 0 && alarma_sim <= reloj_t; vueltas++) {
        alarma_sim = 0;
        os2sem_vencer(&s, &OPS);
    }
    CHECK(alarma_sim == 0 || alarma_sim > reloj_t);
}

static void plazo_arma_la_alarma(void)
{
    uint32_t h = 0;
    struct os2sem_quien b = { 5, 4, 1 }, c = { 5, 5, 1 };

    reiniciar();
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 1, &h), 0);
    CHECK_EQ(alarma_sim, 0);
    CHECK_EQ(pedir(OTRO, h, 5000), OS2SEM_DIFERIDA);
    CHECK_EQ(alarma_sim, 5000);
    CHECK_EQ(armadas, 1);
    CHECK_EQ(pedir(b, h, 3000), OS2SEM_DIFERIDA);     /* nearer: replaces it */
    CHECK_EQ(alarma_sim, 3000);
    CHECK_EQ(armadas, 2);
    CHECK_EQ(pedir(c, h, 4000), OS2SEM_DIFERIDA);     /* not the nearest: the call is saved */
    CHECK_EQ(alarma_sim, 3000);
    CHECK_EQ(armadas, 2);
    CHECK_EQ(os2sem_proximo_plazo(&s), 3000);
    /* An indefinite wait and the one of 0 do not touch the alarm. */
    CHECK_EQ(pedir(YO, h, OS2SEM_PLAZO_INMEDIATO), 0);
    CHECK_EQ(armadas, 2);
    CHECK_EQ(nresp, 0);
}

static void indefinido_no_arma(void)
{
    uint32_t h = 0;

    reiniciar();
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 1, &h), 0);
    CHECK_EQ(pedir(OTRO, h, OS2SEM_PLAZO_INDEFINIDO), OS2SEM_DIFERIDA);
    CHECK_EQ(armadas, 0);
    CHECK_EQ(alarma_sim, 0);
    CHECK_EQ(os2sem_proximo_plazo(&s), 0);
    reloj_t = UINT64_MAX - 1;                          /* the clock never expires it */
    os2sem_vencer(&s, &OPS);
    CHECK_EQ(nresp, 0);
}

static void vencimiento_en_orden(void)
{
    uint32_t h = 0, tid, cnt;
    struct os2sem_quien b = { 5, 4, 1 }, c = { 5, 5, 1 };

    reiniciar();
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 1, &h), 0);
    CHECK_EQ(pedir(OTRO, h, 1500), OS2SEM_DIFERIDA);   /* token 1 */
    CHECK_EQ(pedir(b, h, 2500), OS2SEM_DIFERIDA);      /* token 2 */
    CHECK_EQ(pedir(c, h, OS2SEM_PLAZO_INDEFINIDO), OS2SEM_DIFERIDA);   /* token 3 */
    CHECK_EQ(alarma_sim, 1500);
    /* A spurious notification before any deadline: nothing is answered and the alarm is armed again. */
    alarma_sim = 0;
    os2sem_vencer(&s, &OPS);
    CHECK_EQ(nresp, 0);
    CHECK_EQ(alarma_sim, 1500);
    /* The first one expires: 640, out of the queue, and the alarm goes to the next. */
    reloj_t = 1500;
    disparar_vencidas();
    CHECK_EQ(nresp, 1);
    CHECK_EQ(resp[0].ficha, 1);
    CHECK_EQ(resp[0].rc, ERROR_TIMEOUT);
    CHECK_EQ(alarma_sim, 2500);
    CHECK_EQ(s.p[SLOT_A].e[(h & 0xFFFFu) - 1u].nesperas, 2);
    /* Both remaining ones are in the past at once: only the finite one expires; no alarm is left. */
    reloj_t = 9000;
    disparar_vencidas();
    CHECK_EQ(nresp, 2);
    CHECK_EQ(resp[1].ficha, 2);
    CHECK_EQ(resp[1].rc, ERROR_TIMEOUT);
    CHECK_EQ(alarma_sim, 0);
    /* An expired wait cannot also get the mutex: the owner releases and the indefinite one gets it. */
    CHECK_EQ(liberar(YO, h), 0);
    CHECK_EQ(nresp, 3);
    CHECK_EQ(resp[2].ficha, 3);
    CHECK_EQ(resp[2].rc, 0);
    consulta(h, &tid, &cnt);
    CHECK_EQ(tid, c.tid);
    /* Another notification: nothing happens. */
    disparar_vencidas();
    os2sem_vencer(&s, &OPS);
    CHECK_EQ(nresp, 3);
    CHECK_EQ(alarma_sim, 0);
}

static void liberar_con_vencidas(void)
{
    uint32_t h = 0, tid, cnt;
    struct os2sem_quien b = { 5, 4, 1 }, c = { 5, 5, 1 };

    reiniciar();
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 1, &h), 0);
    CHECK_EQ(pedir(OTRO, h, 1500), OS2SEM_DIFERIDA);   /* 1 */
    CHECK_EQ(pedir(b, h, 6000), OS2SEM_DIFERIDA);      /* 2 */
    CHECK_EQ(pedir(c, h, 1600), OS2SEM_DIFERIDA);      /* 3 */
    /* The clock passes the first and the third before the owner releases; the alarm has not run yet. */
    reloj_t = 2000;
    CHECK_EQ(liberar(YO, h), 0);
    CHECK_EQ(nresp, 2);
    CHECK_EQ(resp[0].ficha, 1);
    CHECK_EQ(resp[0].rc, ERROR_TIMEOUT);              /* expired before the one that gets it */
    CHECK_EQ(resp[1].ficha, 2);
    CHECK_EQ(resp[1].rc, 0);
    consulta(h, &tid, &cnt);
    CHECK_EQ(tid, b.tid);
    CHECK_EQ(cnt, 1);
    /* The third one, expired and still queued behind the owner, is left for the alarm: it is due now. */
    CHECK_EQ(alarma_sim, 1600);
    disparar_vencidas();
    CHECK_EQ(nresp, 3);
    CHECK_EQ(resp[2].ficha, 3);
    CHECK_EQ(resp[2].rc, ERROR_TIMEOUT);
    CHECK_EQ(alarma_sim, 0);
    /* All expired: the mutex ends free, with nobody answered 0. */
    CHECK_EQ(pedir(YO, h, 3000), OS2SEM_DIFERIDA);     /* 4 */
    reloj_t = 4000;
    CHECK_EQ(liberar(b, h), 0);
    CHECK_EQ(nresp, 4);
    CHECK_EQ(resp[3].ficha, 4);
    CHECK_EQ(resp[3].rc, ERROR_TIMEOUT);
    consulta(h, &tid, &cnt);
    CHECK_EQ(cnt, 0);
    CHECK_EQ(alarma_sim, 0);
}

static void reloj_y_alarma_que_fallan(void)
{
    uint32_t h = 0;
    struct os2sem_quien b = { 5, 4, 1 };

    /* No clock when the owner releases: the first waiter wins and the alarm still follows the queue. */
    reiniciar();
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 1, &h), 0);
    CHECK_EQ(pedir(OTRO, h, 1500), OS2SEM_DIFERIDA);
    CHECK_EQ(pedir(b, h, 6000), OS2SEM_DIFERIDA);
    reloj_ok = 0;
    CHECK_EQ(liberar(YO, h), 0);
    CHECK_EQ(nresp, 1);
    CHECK_EQ(resp[0].ficha, 1);
    CHECK_EQ(resp[0].rc, 0);
    CHECK_EQ(alarma_sim, 6000);
    /* No clock when the alarm goes off: nothing is resolved, and the next change arms it again. */
    alarma_sim = 0;
    os2sem_vencer(&s, &OPS);
    CHECK_EQ(nresp, 1);
    CHECK_EQ(s.alarma_valida, 0);
    reloj_ok = 1;
    reloj_t = 7000;
    CHECK_EQ(liberar(OTRO, h), 0);                      /* b expired: 640, free mutex, alarm cancelled */
    CHECK_EQ(nresp, 2);
    CHECK_EQ(resp[1].rc, ERROR_TIMEOUT);
    CHECK_EQ(alarma_sim, 0);
    CHECK_EQ(s.alarma_valida, 1);
    /* time.alarm fails: the state is not valid and the next change retries. */
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 1, &h), 0);
    armar_ok = 0;
    CHECK_EQ(pedir(OTRO, h, 9000), OS2SEM_DIFERIDA);
    CHECK_EQ(s.alarma_valida, 0);
    CHECK_EQ(alarma_sim, 0);
    armar_ok = 1;
    CHECK_EQ(pedir(b, h, 9500), OS2SEM_DIFERIDA);
    CHECK_EQ(alarma_sim, 9000);
    CHECK_EQ(s.alarma_valida, 1);
}

/*
 * Exactly one resolution per wait, with a simulated clock, time server and
 * replies (D-218, 3 and 4). Two mutexes, five threads, random requests with an
 * immediate, an indefinite or a finite deadline, releases and jumps of the
 * clock; the alarm goes off when the clock reaches it, as time does. A model of
 * the queues says, after every step, which tokens must have been answered and
 * with what; every token is answered once, and with no wait left no alarm is
 * armed (and with some, the alarm is the nearest finite deadline).
 */
#define SEQ_PLAZOS 100000u

struct mod_cola {
    int dueno;
    uint32_t cuenta;
    unsigned n;
    int hilo[HILOS];
    uint64_t ficha[HILOS];
    uint64_t plazo[HILOS];
    int muerto;                 /* owner died (R5): requests and releases give 105 */
};

static uint64_t mod_proximo(const struct mod_cola m[2])
{
    uint64_t min = 0;
    unsigned k, i;

    for (k = 0; k < 2; k++) {
        for (i = 0; i < m[k].n; i++) {
            if (m[k].plazo[i] != OS2SEM_PLAZO_INDEFINIDO && (min == 0 || m[k].plazo[i] < min))
                min = m[k].plazo[i];
        }
    }
    return min;
}

static void mod_quitar(struct mod_cola *m, unsigned i)
{
    for (; i + 1 < m->n; i++) {
        m->hilo[i] = m->hilo[i + 1];
        m->ficha[i] = m->ficha[i + 1];
        m->plazo[i] = m->plazo[i + 1];
    }
    m->n--;
}

/* Expected answers since `antes`, then checked in order; `esp` collects them. */
struct esperada {
    uint64_t ficha;
    uint32_t rc;
};

static void verificar_respuestas(unsigned antes, const struct esperada *e, unsigned n)
{
    unsigned i;

    CHECK_EQ(nresp, antes + n);
    for (i = 0; i < n && antes + i < sizeof resp / sizeof resp[0]; i++) {
        CHECK_EQ(resp[antes + i].ficha, e[i].ficha);
        CHECK_EQ(resp[antes + i].rc, e[i].rc);
    }
}

/* Fires the alarms due and checks the answers they produce against the model. */
static void modelo_disparar(struct mod_cola m[2], int *espera)
{
    unsigned guard;

    for (guard = 0; guard < 4 && alarma_sim != 0 && alarma_sim <= reloj_t; guard++) {
        struct esperada e[2 * HILOS];
        unsigned n = 0, k, i, antes = nresp;

        for (k = 0; k < 2; k++) {
            for (i = 0; i < m[k].n;) {
                if (m[k].plazo[i] != OS2SEM_PLAZO_INDEFINIDO && m[k].plazo[i] <= reloj_t) {
                    e[n].ficha = m[k].ficha[i];
                    e[n++].rc = ERROR_TIMEOUT;
                    espera[m[k].hilo[i]] = -1;
                    mod_quitar(&m[k], i);
                } else {
                    i++;
                }
            }
        }
        alarma_sim = 0;
        os2sem_vencer(&s, &OPS);
        verificar_respuestas(antes, e, n);
    }
}

static void propiedad_de_plazos(void)
{
    unsigned seq, paso;

    for (seq = 0; seq < SEQ_PLAZOS; seq++) {
        struct mod_cola m[2] = { { -1, 0, 0, { 0 }, { 0 }, { 0 }, 0 }, { -1, 0, 0, { 0 }, { 0 }, { 0 }, 0 } };
        int espera[HILOS];
        uint32_t h[2] = { 0, 0 };
        unsigned t, k;

        reiniciar();
        CHECK_EQ(crear(SLOT_A, PROC_A, YO, 0, &h[0]), 0);
        CHECK_EQ(crear(SLOT_A, PROC_A, YO, 0, &h[1]), 0);
        for (t = 0; t < HILOS; t++)
            espera[t] = -1;
        for (paso = 0; paso < 40; paso++) {
            struct os2sem_quien q;
            unsigned op = azar(9);

            t = azar(HILOS);
            k = azar(2);
            q = (struct os2sem_quien){ 5, 10 + t, 1 + t };
            if (op == 0) {
                /* The clock moves; the alarm goes off if it was reached, as in the time server. */
                reloj_t += 1 + azar(3) * azar(400);
                modelo_disparar(m, espera);
            } else if (op == 1) {
                /* A spurious notification: nothing expired, nothing answered. */
                unsigned antes = nresp;
                struct esperada e[1] = { { 0, 0 } };

                alarma_sim = 0;
                os2sem_vencer(&s, &OPS);
                verificar_respuestas(antes, e, 0);
            } else if (espera[t] >= 0) {
                continue;
            } else if (op == 8) {
                /* The thread ends (R5): what it owns passes to owner died and its waits get 105 once. */
                unsigned antes = nresp, n = 0;
                struct esperada e[HILOS];

                for (k = 0; k < 2; k++) {
                    if (m[k].dueno != (int)t)
                        continue;
                    while (m[k].n > 0) {
                        e[n].ficha = m[k].ficha[0];
                        e[n++].rc = ERROR_SEM_OWNER_DIED;
                        espera[m[k].hilo[0]] = -1;
                        mod_quitar(&m[k], 0);
                    }
                    m[k].dueno = -1;
                    m[k].muerto = 1;
                }
                os2sem_hilo_fin(&s, SLOT_A, PROC_A, q, &OPS);
                verificar_respuestas(antes, e, n);
                CHECK_EQ(nsoltadas, 0);
            } else if (op < 5) {
                uint32_t modo = azar(4), rc;
                uint64_t plazo = modo == 0 ? OS2SEM_PLAZO_INMEDIATO : modo == 1 ? OS2SEM_PLAZO_INDEFINIDO : reloj_t + 1 + azar(700);
                unsigned antes = nresp;

                rc = pedir(q, h[k], plazo);
                CHECK_EQ(nresp, antes);
                if (m[k].muerto) {
                    CHECK_EQ(rc, ERROR_SEM_OWNER_DIED);
                } else if (m[k].dueno < 0) {
                    CHECK_EQ(rc, 0);
                    m[k].dueno = (int)t;
                    m[k].cuenta = 1;
                } else if (m[k].dueno == (int)t) {
                    CHECK_EQ(rc, 0);
                    m[k].cuenta++;
                } else if (plazo == OS2SEM_PLAZO_INMEDIATO) {
                    CHECK_EQ(rc, ERROR_TIMEOUT);
                } else {
                    CHECK_EQ(rc, OS2SEM_DIFERIDA);
                    m[k].hilo[m[k].n] = (int)t;
                    m[k].ficha[m[k].n] = sig_ficha;
                    m[k].plazo[m[k].n++] = plazo;
                    espera[t] = (int)k;
                }
            } else {
                unsigned antes = nresp;
                uint32_t rc = liberar(q, h[k]);
                struct esperada e[HILOS];
                unsigned n = 0;

                if (m[k].muerto) {
                    CHECK_EQ(rc, ERROR_SEM_OWNER_DIED);
                    CHECK_EQ(nresp, antes);
                } else if (m[k].dueno != (int)t) {
                    CHECK_EQ(rc, ERROR_NOT_OWNER);
                    CHECK_EQ(nresp, antes);
                } else {
                    CHECK_EQ(rc, 0);
                    if (--m[k].cuenta == 0) {
                        m[k].dueno = -1;
                        /* Expired ones at the front are answered 640; the first not expired owns it. */
                        while (m[k].n > 0) {
                            int w = m[k].hilo[0];
                            int vencida = m[k].plazo[0] != OS2SEM_PLAZO_INDEFINIDO && m[k].plazo[0] <= reloj_t;

                            e[n].ficha = m[k].ficha[0];
                            e[n++].rc = vencida ? ERROR_TIMEOUT : 0;
                            espera[w] = -1;
                            mod_quitar(&m[k], 0);
                            if (!vencida) {
                                m[k].dueno = w;
                                m[k].cuenta = 1;
                                break;
                            }
                        }
                    }
                    verificar_respuestas(antes, e, n);
                }
            }
            /* Invariants after the step, once the alarms that were due have gone off. */
            modelo_disparar(m, espera);
            CHECK_EQ(s.alarma_valida, 1);
            CHECK_EQ(s.alarma, mod_proximo(m));
            CHECK_EQ(alarma_sim, mod_proximo(m));           /* no wait: no alarm */
            CHECK_EQ(os2sem_proximo_plazo(&s), mod_proximo(m));
            CHECK_EQ(os2sem_esperas(&s), m[0].n + m[1].n);
            for (k = 0; k < 2; k++) {
                unsigned i;

                CHECK_EQ(s.p[SLOT_A].e[(h[k] & 0xFFFFu) - 1u].nesperas, m[k].n);
                for (i = 0; i < m[k].n; i++)
                    CHECK(m[k].plazo[i] == OS2SEM_PLAZO_INDEFINIDO || m[k].plazo[i] > reloj_t);
            }
        }
        /* Drain: the clock passes every deadline, the owners release, and no token is left. */
        reloj_t += 100000;
        modelo_disparar(m, espera);
        for (k = 0; k < 2; k++) {
            while (m[k].dueno >= 0) {
                struct os2sem_quien q = { 5, 10 + (uint32_t)m[k].dueno, 1 + (uint32_t)m[k].dueno };

                CHECK_EQ(liberar(q, h[k]), 0);
                if (--m[k].cuenta == 0) {
                    m[k].dueno = -1;
                    if (m[k].n > 0) {
                        m[k].dueno = m[k].hilo[0];
                        m[k].cuenta = 1;
                        mod_quitar(&m[k], 0);
                    }
                }
            }
        }
        CHECK_EQ(nresp, dadas);                  /* every token handed out was answered... */
        CHECK_EQ(alarma_sim, 0);
        {
            unsigned i, j;

            for (i = 0; i < nresp && i < sizeof resp / sizeof resp[0]; i++) {
                for (j = 0; j < i; j++)
                    CHECK(resp[j].ficha != resp[i].ficha);   /* ... exactly once */
            }
        }
    }
}

/*
 * Random creates, closes and queries of two processes against a reference
 * model: the handles each one holds, and whether they are owned. A handle
 * that is not held is always invalid, and one that is held always answers
 * what the model says, with the sentinels intact where nothing is written.
 */
static void propiedad(void)
{
    unsigned seq, paso;

    for (seq = 0; seq < 2000; seq++) {
        uint32_t tenido[2][OS2SEM_MAX_SEMS + 4] = { { 0 } }, dueno[2][OS2SEM_MAX_SEMS + 4] = { { 0 } };
        uint32_t n[2] = { 0, 0 };

        os2sem_init(&s);
        for (paso = 0; paso < 80; paso++) {
            uint32_t p = azar(2), h = 0, pid, tid, cnt, k;
            uint64_t proc = p ? PROC_B : PROC_A;
            uint32_t slot = p ? SLOT_B : SLOT_A, rc;

            switch (azar(3)) {
            case 0:
                k = azar(2);
                rc = crear(slot, proc, YO, k, &h);
                if (n[p] < OS2SEM_MAX_SEMS) {
                    CHECK_EQ(rc, 0);
                    tenido[p][n[p]] = h;
                    dueno[p][n[p]++] = k;
                } else {
                    CHECK_EQ(rc, ERROR_TOO_MANY_HANDLES);
                    CHECK_EQ(h, SENT);
                }
                break;
            case 1:
                if (n[p] == 0)
                    break;
                k = azar(n[p]);
                rc = os2sem_cerrar(&s, slot, proc, tenido[p][k]);
                CHECK_EQ(rc, dueno[p][k] ? ERROR_SEM_BUSY : 0);
                if (!dueno[p][k]) {
                    tenido[p][k] = tenido[p][--n[p]];
                    dueno[p][k] = dueno[p][n[p]];
                }
                break;
            default:
                k = n[p] ? azar(n[p] + 1) : 0;
                h = k < n[p] ? tenido[p][k] : 0x00FF0000u | azar(8);
                pid = tid = cnt = SENT;
                rc = os2sem_consultar(&s, slot, proc, h, SENT, SENT, SENT, &pid, &tid, &cnt);
                if (k < n[p]) {
                    CHECK_EQ(rc, 0);
                    CHECK_EQ(cnt, dueno[p][k] ? 1u : 0u);
                    CHECK_EQ(pid, dueno[p][k] ? YO.pid : SENT);
                    CHECK_EQ(tid, dueno[p][k] ? YO.tid : SENT);
                } else {
                    CHECK_EQ(rc, ERROR_INVALID_HANDLE);
                    CHECK_EQ(pid, SENT);
                    CHECK_EQ(tid, SENT);
                    CHECK_EQ(cnt, SENT);
                }
                break;
            }
        }
    }
}

/* --- R5: termination ----------------------------------------------------------------- */

/* How many times the token was answered, and how many times it was dropped. */
static unsigned respuestas_de(uint64_t ficha)
{
    unsigned n = 0, i;

    for (i = 0; i < nresp && i < sizeof resp / sizeof resp[0]; i++)
        n += resp[i].ficha == ficha;
    return n;
}

static unsigned soltadas_de(uint64_t ficha)
{
    unsigned n = 0, i;

    for (i = 0; i < nsoltadas && i < sizeof soltadas / sizeof soltadas[0]; i++)
        n += soltadas[i] == ficha;
    return n;
}

static const struct os2sem_quien TRES = { 5, 4, 1 };
static const struct os2sem_quien REUSO = { 5, 2, 8 };   /* the TID of YO, another generation */

static void fin_del_dueno(void)
{
    uint32_t h = 0, pid = SENT, tid = SENT, cnt = SENT;

    reiniciar();
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 0, &h), 0);
    CHECK_EQ(pedir(YO, h, OS2SEM_PLAZO_INDEFINIDO), 0);
    CHECK_EQ(pedir(OTRO, h, 5000), OS2SEM_DIFERIDA);                    /* token 1, finite */
    CHECK_EQ(pedir(TRES, h, OS2SEM_PLAZO_INDEFINIDO), OS2SEM_DIFERIDA); /* token 2 */
    CHECK_EQ(alarma_sim, 5000);
    os2sem_hilo_fin(&s, SLOT_A, PROC_A, YO, &OPS);
    /* Each wait got 105 once, nobody owns, no wait or alarm is left. */
    CHECK_EQ(nresp, 2);
    CHECK_EQ(respuestas_de(1), 1);
    CHECK_EQ(respuestas_de(2), 1);
    CHECK_EQ(resp[0].rc, ERROR_SEM_OWNER_DIED);
    CHECK_EQ(resp[1].rc, ERROR_SEM_OWNER_DIED);
    CHECK_EQ(nsoltadas, 0);
    CHECK_EQ(os2sem_esperas(&s), 0);
    CHECK_EQ(os2sem_proximo_plazo(&s), 0);
    CHECK_EQ(alarma_sim, 0);
    /* The history is by value: PID and TID of the dead owner, count 1. */
    CHECK_EQ(os2sem_consultar(&s, SLOT_A, PROC_A, h, SENT, SENT, SENT, &pid, &tid, &cnt), ERROR_SEM_OWNER_DIED);
    CHECK_EQ(pid, YO.pid);
    CHECK_EQ(tid, YO.tid);
    CHECK_EQ(cnt, 1);
    /* A request, a release (also of a thread that reuses the TID) and the waits' own threads give 105. */
    CHECK_EQ(pedir(OTRO, h, OS2SEM_PLAZO_INDEFINIDO), ERROR_SEM_OWNER_DIED);
    CHECK_EQ(pedir(YO, h, OS2SEM_PLAZO_INMEDIATO), ERROR_SEM_OWNER_DIED);
    CHECK_EQ(liberar(REUSO, h), ERROR_SEM_OWNER_DIED);
    CHECK_EQ(liberar(YO, h), ERROR_SEM_OWNER_DIED);
    /* A later deadline or a second end of the same thread resolves nothing again. */
    reloj_t = 9000;
    os2sem_vencer(&s, &OPS);
    os2sem_hilo_fin(&s, SLOT_A, PROC_A, YO, &OPS);
    CHECK_EQ(nresp, 2);
    CHECK_EQ(alarma_sim, 0);
    CHECK_EQ(os2sem_cerrar(&s, SLOT_A, PROC_A, h), 0);
}

static void fin_de_hilo_con_cuenta(void)
{
    uint32_t h = 0, cnt = SENT, pid = SENT, tid = SENT;

    reiniciar();
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 1, &h), 0);
    CHECK_EQ(pedir(YO, h, 0), 0);
    CHECK_EQ(pedir(YO, h, 0), 0);                     /* count 3 */
    os2sem_hilo_fin(&s, SLOT_A, PROC_A, YO, &OPS);
    CHECK_EQ(nresp, 0);                               /* no waiters: nothing to answer */
    CHECK_EQ(os2sem_consultar(&s, SLOT_A, PROC_A, h, SENT, SENT, SENT, &pid, &tid, &cnt), ERROR_SEM_OWNER_DIED);
    CHECK_EQ(cnt, 1);                                 /* the count of the dead owner is 1 (D-246) */
}

static void fin_de_hilo_ajeno(void)
{
    uint32_t h1 = 0, h2 = 0, tid, cnt;

    reiniciar();
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 1, &h1), 0);
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 1, &h2), 0);
    CHECK_EQ(pedir(OTRO, h1, 7000), OS2SEM_DIFERIDA);                /* token 1: OTRO waits */
    CHECK_EQ(pedir(OTRO, h2, 8000), OS2SEM_DIFERIDA);                /* token 2 (a stopped thread may hold two in the model) */
    CHECK_EQ(alarma_sim, 7000);
    /* A thread that owns nothing ends while it waits: its tokens are dropped, never answered. */
    os2sem_hilo_fin(&s, SLOT_A, PROC_A, OTRO, &OPS);
    CHECK_EQ(nresp, 0);
    CHECK_EQ(soltadas_de(1), 1);
    CHECK_EQ(soltadas_de(2), 1);
    CHECK_EQ(os2sem_esperas(&s), 0);
    CHECK_EQ(alarma_sim, 0);                                         /* no wait is left: no alarm */
    /* The owner is not touched. */
    consulta(h1, &tid, &cnt);
    CHECK_EQ(tid, YO.tid);
    CHECK_EQ(cnt, 1);
    CHECK_EQ(liberar(YO, h1), 0);
    /* A thread that ends and owns nothing, with waits of others queued: they stay and the alarm follows them. */
    CHECK_EQ(pedir(OTRO, h2, 9000), OS2SEM_DIFERIDA);                /* token 3 */
    CHECK_EQ(pedir(TRES, h2, 6000), OS2SEM_DIFERIDA);                /* token 4 */
    CHECK_EQ(alarma_sim, 6000);
    os2sem_hilo_fin(&s, SLOT_A, PROC_A, TRES, &OPS);
    CHECK_EQ(soltadas_de(4), 1);
    CHECK_EQ(os2sem_esperas(&s), 1);
    CHECK_EQ(alarma_sim, 9000);                                      /* recalculated to the remaining one */
    CHECK_EQ(nresp, 0);
}

static void fin_del_proceso(void)
{
    uint32_t ha = 0, hb = 0, h2 = 0;
    const struct os2sem_quien B1 = { 6, 2, 1 }, B2 = { 6, 3, 1 };

    reiniciar();
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 1, &ha), 0);
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 1, &h2), 0);
    CHECK_EQ(crear(SLOT_B, PROC_B, B1, 1, &hb), 0);
    CHECK_EQ(os2sem_pedir(&s, SLOT_A, PROC_A, OTRO, ha, 4000, &OPS), OS2SEM_DIFERIDA);             /* token 1 */
    CHECK_EQ(os2sem_pedir(&s, SLOT_A, PROC_A, TRES, h2, OS2SEM_PLAZO_INDEFINIDO, &OPS), OS2SEM_DIFERIDA); /* 2 */
    CHECK_EQ(os2sem_pedir(&s, SLOT_B, PROC_B, B2, hb, 6000, &OPS), OS2SEM_DIFERIDA);               /* token 3 */
    CHECK_EQ(alarma_sim, 4000);
    os2sem_proceso_fin(&s, SLOT_A, PROC_A, &OPS);
    /* Tokens dropped, none answered; the other process keeps its wait and the alarm goes to it. */
    CHECK_EQ(nresp, 0);
    CHECK_EQ(soltadas_de(1), 1);
    CHECK_EQ(soltadas_de(2), 1);
    CHECK_EQ(soltadas_de(3), 0);
    CHECK_EQ(os2sem_esperas(&s), 1);
    CHECK_EQ(alarma_sim, 6000);
    /* The table is gone: its handles name nothing, for the same process or a new one in the slot. */
    CHECK_EQ(os2sem_cerrar(&s, SLOT_A, PROC_A, ha), ERROR_INVALID_HANDLE);
    CHECK_EQ(os2sem_cerrar(&s, SLOT_A, PROC_A + 0x100ull, ha), ERROR_INVALID_HANDLE);
    /* Ending it again, or a slot with another process, does nothing. */
    os2sem_proceso_fin(&s, SLOT_A, PROC_A, &OPS);
    os2sem_proceso_fin(&s, SLOT_B, PROC_A, &OPS);
    CHECK_EQ(nsoltadas, 2);
    CHECK_EQ(os2sem_esperas(&s), 1);
    /* The last process: no waits and no alarm. */
    os2sem_proceso_fin(&s, SLOT_B, PROC_B, &OPS);
    CHECK_EQ(soltadas_de(3), 1);
    CHECK_EQ(os2sem_esperas(&s), 0);
    CHECK_EQ(alarma_sim, 0);
    /* An expired deadline of the dropped wait never answers: the alarm that was due finds nothing. */
    reloj_t = 99999;
    os2sem_vencer(&s, &OPS);
    CHECK_EQ(nresp, 0);
    CHECK_EQ(alarma_sim, 0);
}

/*
 * Phase 1 of the termination (Spec S13, R1; D-250, 5; D-251, 4 and 5): with
 * the threads stopped, every wait of the process is dropped unanswered and
 * every mutex of another thread passes to thread 1 with its count, under the
 * identity (PID, TID 1 and the generation of its record) that runs the
 * routines. No owner died, no reply, the alarm recalculated.
 */
static void terminacion_transfiere(void)
{
    const struct os2sem_quien UNO = { 5, 1, 4 }, UNO_OTRA_GEN = { 5, 1, 5 }, MUERE = { 5, 6, 2 };
    const struct os2sem_quien B1 = { 6, 2, 1 }, B2 = { 6, 3, 1 };
    uint32_t h1 = 0, h2 = 0, h3 = 0, h4 = 0, h5 = 0, hb = 0, pid = SENT, tid = SENT, cnt = SENT;

    reiniciar();
    CHECK_EQ(crear(SLOT_A, PROC_A, OTRO, 1, &h1), 0);
    CHECK_EQ(pedir(OTRO, h1, OS2SEM_PLAZO_INMEDIATO), 0);                   /* count 2 */
    CHECK_EQ(crear(SLOT_A, PROC_A, UNO, 1, &h2), 0);
    CHECK_EQ(pedir(TRES, h2, 4000), OS2SEM_DIFERIDA);                       /* token 1 */
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 1, &h3), 0);
    CHECK_EQ(pedir(UNO, h3, OS2SEM_PLAZO_INDEFINIDO), OS2SEM_DIFERIDA);     /* token 2: thread 1 waited */
    CHECK_EQ(crear(SLOT_A, PROC_A, MUERE, 1, &h4), 0);
    os2sem_hilo_fin(&s, SLOT_A, PROC_A, MUERE, &OPS);                       /* owner died before the end */
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 0, &h5), 0);
    CHECK_EQ(crear(SLOT_B, PROC_B, B1, 1, &hb), 0);
    CHECK_EQ(os2sem_pedir(&s, SLOT_B, PROC_B, B2, hb, 6000, &OPS), OS2SEM_DIFERIDA);   /* token 3 */
    CHECK_EQ(alarma_sim, 4000);
    nresp = 0;

    os2sem_terminando(&s, SLOT_A, PROC_A, UNO, &OPS);
    /* The waits of the process are dropped, none answered; the other process keeps its wait and the alarm. */
    CHECK_EQ(nresp, 0);
    CHECK_EQ(soltadas_de(1), 1);
    CHECK_EQ(soltadas_de(2), 1);
    CHECK_EQ(soltadas_de(3), 0);
    CHECK_EQ(os2sem_esperas(&s), 1);
    CHECK_EQ(alarma_sim, 6000);
    /* h1 is of thread 1 with the count of its owner. */
    CHECK_EQ(os2sem_consultar(&s, SLOT_A, PROC_A, h1, SENT, SENT, SENT, &pid, &tid, &cnt), 0);
    CHECK_EQ(pid, 5);
    CHECK_EQ(tid, 1);
    CHECK_EQ(cnt, 2);
    /* h2 was already of thread 1; h3, of another thread whose waiter was thread 1. */
    CHECK_EQ(os2sem_consultar(&s, SLOT_A, PROC_A, h2, SENT, SENT, SENT, &pid, &tid, &cnt), 0);
    CHECK_EQ(tid, 1);
    CHECK_EQ(cnt, 1);
    CHECK_EQ(os2sem_consultar(&s, SLOT_A, PROC_A, h3, SENT, SENT, SENT, &pid, &tid, &cnt), 0);
    CHECK_EQ(tid, 1);
    CHECK_EQ(cnt, 1);
    /* Owner died stays; a free one stays free. */
    CHECK_EQ(os2sem_consultar(&s, SLOT_A, PROC_A, h4, SENT, SENT, SENT, &pid, &tid, &cnt), ERROR_SEM_OWNER_DIED);
    CHECK_EQ(tid, 6);
    pid = tid = cnt = SENT;
    CHECK_EQ(os2sem_consultar(&s, SLOT_A, PROC_A, h5, SENT, SENT, SENT, &pid, &tid, &cnt), 0);
    CHECK_EQ(tid, SENT);
    CHECK_EQ(cnt, 0);
    /* The identity is the one of the record of thread 1: another generation is not the owner. */
    CHECK_EQ(liberar(UNO_OTRA_GEN, h1), ERROR_NOT_OWNER);
    CHECK_EQ(liberar(OTRO, h1), ERROR_NOT_OWNER);
    CHECK_EQ(pedir(UNO, h1, OS2SEM_PLAZO_INMEDIATO), 0);                    /* count 3, as in DLLTERM case 8 */
    CHECK_EQ(liberar(UNO, h1), 0);
    CHECK_EQ(liberar(UNO, h1), 0);
    CHECK_EQ(liberar(UNO, h1), 0);
    CHECK_EQ(liberar(UNO, h1), ERROR_NOT_OWNER);
    CHECK_EQ(liberar(UNO, h3), 0);
    CHECK_EQ(nresp, 0);
    /* Again, or a slot of another process, does nothing more. */
    os2sem_terminando(&s, SLOT_A, PROC_A, UNO, &OPS);
    os2sem_terminando(&s, SLOT_B, PROC_A, UNO, &OPS);
    CHECK_EQ(soltadas_de(3), 0);
    CHECK_EQ(os2sem_esperas(&s), 1);
    /* Phase 3 releases the table. */
    os2sem_proceso_fin(&s, SLOT_A, PROC_A, &OPS);
    CHECK_EQ(os2sem_cerrar(&s, SLOT_A, PROC_A, h1), ERROR_INVALID_HANDLE);
    os2sem_proceso_fin(&s, SLOT_B, PROC_B, &OPS);
    CHECK_EQ(os2sem_esperas(&s), 0);
    CHECK_EQ(alarma_sim, 0);
}

static void fin_con_fallo_de_alarma(void)
{
    uint32_t h = 0;

    reiniciar();
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 1, &h), 0);
    CHECK_EQ(pedir(OTRO, h, 3000), OS2SEM_DIFERIDA);
    armar_ok = 0;                                     /* cancelling fails: the next change re-arms */
    os2sem_proceso_fin(&s, SLOT_A, PROC_A, &OPS);
    CHECK_EQ(soltadas_de(1), 1);
    CHECK_EQ(os2sem_esperas(&s), 0);
    CHECK_EQ(nresp, 0);
    armar_ok = 1;
    CHECK_EQ(crear(SLOT_A, PROC_A + 0x100ull, YO, 1, &h), 0);
    CHECK_EQ(os2sem_pedir(&s, SLOT_A, PROC_A + 0x100ull, OTRO, h, 4000, &OPS), OS2SEM_DIFERIDA);
    CHECK_EQ(alarma_sim, 4000);
}

/* --- R6: tests for the boundaries and the guards that the mutants of lib/os2sem showed --- */

/* The last handle of a full table is a handle like any other (idx == os2_max_sems). */
static void ultimo_handle(void)
{
    uint32_t h[OS2SEM_MAX_SEMS], tid, cnt, i;

    reiniciar();
    for (i = 0; i < OS2SEM_MAX_SEMS; i++)
        CHECK_EQ(crear(SLOT_A, PROC_A, YO, 0, &h[i]), 0);
    CHECK_EQ(h[OS2SEM_MAX_SEMS - 1] & 0xFFFFu, OS2SEM_MAX_SEMS);
    CHECK_EQ(pedir(YO, h[OS2SEM_MAX_SEMS - 1], OS2SEM_PLAZO_INDEFINIDO), 0);
    consulta(h[OS2SEM_MAX_SEMS - 1], &tid, &cnt);
    CHECK_EQ(tid, YO.tid);
    CHECK_EQ(cnt, 1);
    CHECK_EQ(liberar(YO, h[OS2SEM_MAX_SEMS - 1]), 0);
    CHECK_EQ(os2sem_cerrar(&s, SLOT_A, PROC_A, h[OS2SEM_MAX_SEMS - 1]), 0);
    CHECK_EQ(os2sem_cerrar(&s, SLOT_A, PROC_A, h[OS2SEM_MAX_SEMS - 1]), ERROR_INVALID_HANDLE);
}

/* The generation of an entry counts 1 to 0xFFFF and then starts again at 1, never 0. */
static void vuelta_de_generacion(void)
{
    uint32_t h = 0, i, previo = 0;

    reiniciar();
    for (i = 0; i < 0xFFFFu + 3u; i++) {
        CHECK_EQ(crear(SLOT_A, PROC_A, YO, 0, &h), 0);
        CHECK_EQ(h & 0xFFFFu, 1);
        CHECK_EQ(h >> 16, i % 0xFFFFu + 1u);
        if (i > 0)
            CHECK(os2sem_cerrar(&s, SLOT_A, PROC_A, previo) == ERROR_INVALID_HANDLE);   /* the old one stays dead */
        CHECK_EQ(os2sem_cerrar(&s, SLOT_A, PROC_A, h), 0);
        previo = h;
    }
}

/* A process whose procid is 1 is a process like any other for the scans of all the tables. */
static void procid_uno(void)
{
    uint32_t h = 0;

    reiniciar();
    CHECK_EQ(crear(SLOT_A, 1, YO, 1, &h), 0);
    CHECK_EQ(os2sem_pedir(&s, SLOT_A, 1, OTRO, h, 5000, &OPS), OS2SEM_DIFERIDA);
    CHECK_EQ(os2sem_esperas(&s), 1);
    CHECK_EQ(os2sem_proximo_plazo(&s), 5000);
    CHECK_EQ(alarma_sim, 5000);
    reloj_t = 6000;
    alarma_sim = 0;
    os2sem_vencer(&s, &OPS);
    CHECK_EQ(nresp, 1);
    CHECK_EQ(resp[0].rc, ERROR_TIMEOUT);
    CHECK_EQ(os2sem_esperas(&s), 0);
}

/* Without a finite deadline among the waits the release does not read the clock (D-218). */
static void liberar_sin_plazos_no_lee_el_reloj(void)
{
    static const struct os2sem_quien TRES = { 5, 4, 1 };
    uint32_t h = 0;

    reiniciar();
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 1, &h), 0);
    CHECK_EQ(pedir(OTRO, h, OS2SEM_PLAZO_INDEFINIDO), OS2SEM_DIFERIDA);
    CHECK_EQ(pedir(TRES, h, OS2SEM_PLAZO_INDEFINIDO), OS2SEM_DIFERIDA);
    s.p[SLOT_A].e[0].espera[2].plazo = 0;   /* a stale entry just past the queue must not count */
    CHECK_EQ(liberar(YO, h), 0);
    CHECK_EQ(relojes, 0);
    CHECK_EQ(nresp, 1);
    CHECK_EQ(resp[0].rc, 0);
    CHECK_EQ(armadas, 0);
}

/*
 * A full queue (OS2SEM_MAX_ESPERAS waits) in the last entry of the last table:
 * every pass over the queue stops at its count. The tests run under ASan, which
 * sees a read or a write one past the end of the queue or of the local arrays.
 */
static uint32_t cola_llena(uint32_t slot, uint64_t proc, uint32_t *h)
{
    uint32_t i, ultimo = 0;

    for (i = 0; i < OS2SEM_MAX_SEMS; i++)
        CHECK_EQ(os2sem_crear(&s, slot, proc, YO, 0, 0, 0, SENT, &ultimo), 0);
    *h = ultimo;                                          /* the last entry of the table */
    CHECK_EQ(os2sem_pedir(&s, slot, proc, YO, ultimo, OS2SEM_PLAZO_INDEFINIDO, &OPS), 0);
    for (i = 0; i < OS2SEM_MAX_ESPERAS; i++) {
        struct os2sem_quien q = { 5, 100 + i, 1 };

        CHECK_EQ(os2sem_pedir(&s, slot, proc, q, ultimo, OS2SEM_PLAZO_INDEFINIDO, &OPS), OS2SEM_DIFERIDA);
    }
    CHECK_EQ(os2sem_esperas(&s), OS2SEM_MAX_ESPERAS);
    return OS2SEM_MAX_ESPERAS;
}

static void cola_llena_liberar_y_terminar(void)
{
    uint32_t h = 0, n;

    /* Release: the first waiter owns it, the others stay in order. */
    reiniciar();
    n = cola_llena(OS2SEM_MAX_PROCS - 1u, PROC_A, &h);
    CHECK_EQ(os2sem_liberar(&s, OS2SEM_MAX_PROCS - 1u, PROC_A, YO, h, &OPS), 0);
    CHECK_EQ(nresp, 1);
    CHECK_EQ(resp[0].rc, 0);
    CHECK_EQ(os2sem_esperas(&s), n - 1u);
    CHECK_EQ(s.p[OS2SEM_MAX_PROCS - 1u].e[OS2SEM_MAX_SEMS - 1u].espera[0].quien.tid, 101);
    /* The end of the owner: every wait gets 105 once. */
    reiniciar();
    n = cola_llena(OS2SEM_MAX_PROCS - 1u, PROC_A, &h);
    os2sem_hilo_fin(&s, OS2SEM_MAX_PROCS - 1u, PROC_A, YO, &OPS);
    CHECK_EQ(nresp, n);
    CHECK_EQ(nsoltadas, 0);
    CHECK_EQ(resp[n - 1u].rc, ERROR_SEM_OWNER_DIED);
    CHECK_EQ(os2sem_esperas(&s), 0);
    /* The end of the process: every token is dropped, none is answered. */
    reiniciar();
    n = cola_llena(OS2SEM_MAX_PROCS - 1u, PROC_A, &h);
    os2sem_proceso_fin(&s, OS2SEM_MAX_PROCS - 1u, PROC_A, &OPS);
    CHECK_EQ(nresp, 0);
    CHECK_EQ(nsoltadas, n);
    CHECK_EQ(os2sem_esperas(&s), 0);
}

/* A slot outside the table and a procid of 0 are no process: the ends change nothing, not even the alarm. */
static void fin_de_lo_que_no_existe(void)
{
    static const struct os2sem_quien tres = { 5, 4, 1 };
    uint32_t h = 0, antes;

    reiniciar();
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 1, &h), 0);
    CHECK_EQ(pedir(OTRO, h, 5000), OS2SEM_DIFERIDA);
    /* The slot just past the table: the word that follows the tables is the armed instant, 5000. */
    os2sem_hilo_fin(&s, OS2SEM_MAX_PROCS, 5000, YO, &OPS);
    os2sem_proceso_fin(&s, OS2SEM_MAX_PROCS, 5000, &OPS);
    CHECK_EQ(os2sem_esperas(&s), 1);
    CHECK_EQ(nresp, 0);
    CHECK_EQ(nsoltadas, 0);
    /* A free slot with procid 0, with the alarm unarmed after a failure: nothing re-arms it. */
    armar_ok = 0;
    CHECK_EQ(pedir(tres, h, 4000), OS2SEM_DIFERIDA);   /* the nearest deadline changes: arming fails */
    CHECK_EQ(s.alarma_valida, 0);
    armar_ok = 1;
    antes = armadas;
    os2sem_hilo_fin(&s, SLOT_B, 0, YO, &OPS);
    os2sem_proceso_fin(&s, SLOT_B, 0, &OPS);
    CHECK_EQ(armadas, antes);
    CHECK_EQ(s.alarma_valida, 0);
}

/* os2sem_terminando, the slot just past the table: the word after the tables is the armed instant, 5000. */
static void terminando_indice_fuera_de_rango(void)
{
    static const struct os2sem_quien UNO = { 5, 1, 4 };
    uint32_t h = 0, antes;

    reiniciar();
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 1, &h), 0);
    CHECK_EQ(pedir(OTRO, h, 5000), OS2SEM_DIFERIDA);
    antes = armadas;
    os2sem_terminando(&s, OS2SEM_MAX_PROCS, 5000, UNO, &OPS);
    CHECK_EQ(os2sem_esperas(&s), 1);
    CHECK_EQ(nresp, 0);
    CHECK_EQ(nsoltadas, 0);
    CHECK_EQ(armadas, antes);
    CHECK_EQ(alarma_sim, 5000);
}

/* os2sem_terminando: a procid of 1 is a process like any other; a procid of 0 is none. */
static void terminando_procid_uno(void)
{
    static const struct os2sem_quien UNO = { 5, 1, 4 };
    uint32_t h = 0, pid = SENT, tid = SENT, cnt = SENT, antes;

    reiniciar();
    CHECK_EQ(crear(SLOT_A, 1, YO, 1, &h), 0);
    CHECK_EQ(os2sem_pedir(&s, SLOT_A, 1, OTRO, h, 5000, &OPS), OS2SEM_DIFERIDA);
    CHECK_EQ(alarma_sim, 5000);
    os2sem_terminando(&s, SLOT_A, 1, UNO, &OPS);
    CHECK_EQ(nresp, 0);
    CHECK_EQ(nsoltadas, 1);
    CHECK_EQ(os2sem_esperas(&s), 0);
    CHECK_EQ(alarma_sim, 0);
    CHECK_EQ(os2sem_consultar(&s, SLOT_A, 1, h, SENT, SENT, SENT, &pid, &tid, &cnt), 0);
    CHECK_EQ(tid, 1);
    CHECK_EQ(cnt, 1);
    /* A free slot with procid 0: nothing is re-armed. */
    antes = armadas;
    os2sem_terminando(&s, SLOT_B, 0, UNO, &OPS);
    CHECK_EQ(armadas, antes);
}

/* os2sem_terminando with a full queue in the last entry of the last table: ASan sees a pass beyond its count. */
static void terminando_cola_llena(void)
{
    static const struct os2sem_quien UNO = { 5, 1, 4 };
    uint32_t h = 0, n, i, pid = SENT, tid = SENT, cnt = SENT;

    reiniciar();
    n = cola_llena(OS2SEM_MAX_PROCS - 1u, PROC_A, &h);
    os2sem_terminando(&s, OS2SEM_MAX_PROCS - 1u, PROC_A, UNO, &OPS);
    CHECK_EQ(nresp, 0);
    CHECK_EQ(nsoltadas, n);
    for (i = 1; i <= n; i++)
        CHECK_EQ(soltadas_de(i), 1);
    CHECK_EQ(os2sem_esperas(&s), 0);
    CHECK_EQ(os2sem_consultar(&s, OS2SEM_MAX_PROCS - 1u, PROC_A, h, SENT, SENT, SENT, &pid, &tid, &cnt), 0);
    CHECK_EQ(tid, 1);
    CHECK_EQ(cnt, 1);
}

/*
 * A signal interrupts a wait (Spec H10, H10d, rule 6): os2sem_interrupt takes
 * the wait of one thread out of its queue and the deadlines, recalculates the
 * alarm and gives its token, unanswered; the owner and the other waits stay.
 */
static void interrumpir_espera(void)
{
    uint32_t h = 0, tid, cnt;
    uint64_t ficha = 0;

    reiniciar();
    CHECK_EQ(crear(SLOT_A, PROC_A, YO, 1, &h), 0);
    CHECK_EQ(pedir(OTRO, h, 5000), OS2SEM_DIFERIDA);                    /* token 1, finite */
    CHECK_EQ(pedir(TRES, h, OS2SEM_PLAZO_INDEFINIDO), OS2SEM_DIFERIDA); /* token 2 */
    CHECK_EQ(alarma_sim, 5000);
    CHECK_EQ(os2sem_interrupt(&s, SLOT_A, PROC_A, OTRO, &OPS, &ficha), 1);
    CHECK_EQ(ficha, 1);
    CHECK_EQ(nresp, 0);                               /* no reply: the server answers 95 */
    CHECK_EQ(nsoltadas, 0);
    CHECK_EQ(os2sem_esperas(&s), 1);
    CHECK_EQ(os2sem_proximo_plazo(&s), 0);
    CHECK_EQ(alarma_sim, 0);                          /* its deadline went with it */
    consulta(h, &tid, &cnt);
    CHECK_EQ(tid, YO.tid);                            /* the owner stays */
    CHECK_EQ(cnt, 1);
    /* A second interrupt, or one of a thread with no wait, gives 0. */
    CHECK_EQ(os2sem_interrupt(&s, SLOT_A, PROC_A, OTRO, &OPS, &ficha), 0);
    CHECK_EQ(os2sem_interrupt(&s, SLOT_A, PROC_A, YO, &OPS, &ficha), 0);
    CHECK_EQ(os2sem_interrupt(&s, SLOT_B, PROC_B, TRES, &OPS, &ficha), 0);
    CHECK_EQ(os2sem_interrupt(&s, OS2SEM_MAX_PROCS, PROC_A, TRES, &OPS, &ficha), 0);
    /* The release goes to the remaining wait, once. */
    CHECK_EQ(liberar(YO, h), 0);
    CHECK_EQ(nresp, 1);
    CHECK(resp[0].ficha == 2 && resp[0].rc == 0);
    consulta(h, &tid, &cnt);
    CHECK_EQ(tid, TRES.tid);
    /* The interrupted thread can ask again, and waits as a new wait. */
    CHECK_EQ(pedir(OTRO, h, OS2SEM_PLAZO_INDEFINIDO), OS2SEM_DIFERIDA);
    CHECK_EQ(os2sem_esperas(&s), 1);
}

int main(void)
{
    PRUEBA(formato_del_handle);
    PRUEBA(validacion_de_create);
    PRUEBA(tabla_llena);
    PRUEBA(handles_invalidos);
    PRUEBA(consulta_con_centinelas);
    PRUEBA(cierre);
    PRUEBA(dueno_muerto);
    PRUEBA(por_proceso);
    PRUEBA(propiedad);
    PRUEBA(pedir_libre_y_anidar);
    PRUEBA(limite_de_anidamiento);
    PRUEBA(ocupado_inmediato);
    PRUEBA(espera_y_liberacion);
    PRUEBA(liberacion_ajena);
    PRUEBA(dueno_muerto_pedir_y_liberar);
    PRUEBA(invalidos_y_banco_lleno);
    PRUEBA(propiedad_de_espera);
    PRUEBA(plazo_arma_la_alarma);
    PRUEBA(indefinido_no_arma);
    PRUEBA(vencimiento_en_orden);
    PRUEBA(liberar_con_vencidas);
    PRUEBA(reloj_y_alarma_que_fallan);
    PRUEBA(propiedad_de_plazos);
    PRUEBA(fin_del_dueno);
    PRUEBA(fin_de_hilo_con_cuenta);
    PRUEBA(fin_de_hilo_ajeno);
    PRUEBA(fin_del_proceso);
    PRUEBA(terminacion_transfiere);
    PRUEBA(fin_con_fallo_de_alarma);
    PRUEBA(ultimo_handle);
    PRUEBA(vuelta_de_generacion);
    PRUEBA(procid_uno);
    PRUEBA(liberar_sin_plazos_no_lee_el_reloj);
    PRUEBA(cola_llena_liberar_y_terminar);
    PRUEBA(fin_de_lo_que_no_existe);
    PRUEBA(terminando_indice_fuera_de_rango);
    PRUEBA(terminando_procid_uno);
    PRUEBA(terminando_cola_llena);
    PRUEBA(interrumpir_espera);
    return PRUEBA_FIN();
}
