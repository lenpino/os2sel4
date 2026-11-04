/*
 * Host tests of lib/os2sem (Spec SM, R2): the table of handles, Create, Close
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

static uint64_t semilla = 987654321;

static uint32_t azar(uint32_t n)
{
    semilla = semilla * 6364136223846793005ull + 1442695040888963407ull;
    return (uint32_t)(semilla >> 33) % n;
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
    return PRUEBA_FIN();
}
