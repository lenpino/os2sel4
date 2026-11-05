/*
 * SEMTEST.EXE: the mutex semaphores of the OS/2 personality in the SM image
 * (Spec SM, R4; D-216 to D-219, D-246, D-247; test/sm/README.md), on the output
 * library of S0. Only thread 1 writes; the other threads leave what they see
 * in W[] and thread 1 reads it after they end. Every wait of thread 1 is
 * bounded, so a hang is reported («colgado») and the next case runs.
 *   contador   four threads add 10 000 times each to a shared counter inside
 *              the mutex (a DosSleep(0) every 64 turns makes the others wait
 *              in the server): the total must be exact
 *   plazos     DosRequestMutexSem on a mutex that thread 1 owns: 0 gives 640
 *              at once; 1, 31 and 100 ms give 640 after a wait (QSV_MS_COUNT
 *              ticks of 31 ms, so the difference is only bounded)
 *   carrera    case 10 of the spec: 200 times, thread 1 releases about when
 *              the deadline of another thread expires (offset from 0 to 80 ms
 *              against a deadline of 40 ms); each wait ends exactly once,
 *              with 0 (and Query shows the waiter as the owner) or with 640
 *              (and it does not own); never both
 * The cases that need the end of threads (owner died, reuse of the TID) come
 * with R5.
 */

#include "s0.h"

typedef void (__syscall *PFN)(ULONG);

#define FLAGS (CREATE_READY | STACK_COMMITTED)
#define PILA 0x4000u
#define QSV_MS_COUNT 14u
#define HILOS 4u
#define VUELTAS 10000u
#define CARRERAS 200u
#define ESPERA_MAX 60000u   /* ms that thread 1 waits for the others */

static volatile ULONG contador;
static volatile ULONG hecho[HILOS], malos[HILOS];   /* per thread: nobody else writes a slot */
static ULONG h_contador;

static ULONG leer(ULONG indice)
{
    ULONG v[1];

    v[0] = 0;
    DosQuerySysInfo(indice, indice, v, sizeof v);
    return v[0];
}

/* Waits up to ms for *flag to be nonzero; 1 if it was. */
static int esperar(volatile ULONG *flag, ULONG ms)
{
    ULONG t;

    for (t = 0; t < ms && !*flag; t += 5)
        DosSleep(5);
    return *flag != 0;
}

static ULONG __syscall sumador(ULONG k)
{
    ULONG i, rc, mal = 0;

    for (i = 0; i < VUELTAS; i++) {
        rc = DosRequestMutexSem(h_contador, SEM_INDEFINITE_WAIT);
        if (rc != 0) {
            mal++;
            continue;
        }
        contador = contador + 1;   /* not atomic: the mutex makes it so */
        if (i % 64 == k)
            DosSleep(0);
        if (DosReleaseMutexSem(h_contador) != 0)
            mal++;
    }
    malos[k] = mal;
    hecho[k] = 1;
    return 0;
}

static void c_contador(void)
{
    ULONG k, t, tid, creados = 0, h = 0, listos = 0, mal = 0;

    DosCreateMutexSem(0, &h, 0, 0);
    h_contador = h;
    for (k = 0; k < HILOS; k++)
        creados += DosCreateThread(&tid, (PFN)sumador, k, FLAGS, PILA) == 0;
    for (t = 0; t < ESPERA_MAX; t += 10) {
        for (k = 0, listos = 0; k < HILOS; k++)
            listos += hecho[k] != 0;
        if (listos == creados)
            break;
        DosSleep(10);
    }
    for (k = 0; k < HILOS; k++)
        mal += malos[k];
    s0_dec("contador", "hilos", creados);
    s0_dec("contador", "terminados", listos);
    s0_dec("contador", "total", contador);
    s0_dec("contador", "esperado", creados * VUELTAS);
    s0_dec("contador", "malos", mal);
    DosCloseMutexSem(h);
}

/* One request with a deadline from another thread; the result is left in W. */
static volatile ULONG w_op, w_h, w_to, w_fin, w_rc, w_rc2, w_antes, w_despues, w_propio, w_q_rc, w_q_tid;

static ULONG __syscall trabajo(ULONG k)
{
    ULONG pid = 0, tid = 0, cnt = 0;

    (void)k;
    w_propio = *(ULONG *)s0_fs(0x0C);   /* tib2_ultid */
    w_antes = leer(QSV_MS_COUNT);
    w_rc = DosRequestMutexSem(w_h, w_to);
    w_despues = leer(QSV_MS_COUNT);
    if (w_op == 1) {
        w_q_rc = DosQueryMutexSem(w_h, &pid, &tid, &cnt);
        w_q_tid = tid;
        if (w_rc == 0)
            w_rc2 = DosReleaseMutexSem(w_h);
    }
    w_fin = 1;
    return 0;
}

/* Starts the worker with the mutex h and the deadline to; returns its TID or 0. */
static ULONG lanzar(ULONG op, ULONG h, ULONG to)
{
    ULONG tid = 0;

    w_op = op;
    w_h = h;
    w_to = to;
    w_fin = w_rc = w_rc2 = w_q_rc = w_q_tid = 0;
    if (DosCreateThread(&tid, (PFN)trabajo, 0, FLAGS, PILA) != 0)
        return 0;
    return tid;
}

static void c_plazos(void)
{
    static const ULONG ms[] = { 0, 1, 31, 100 };
    static const char *const nombre[] = { "plazo_0", "plazo_1", "plazo_31", "plazo_100" };
    ULONG i, h = 0xEEEEEEEEu, tid;

    DosCreateMutexSem(0, &h, 0, 1);   /* thread 1 owns it for the whole case */
    for (i = 0; i < 4; i++) {
        tid = lanzar(0, h, ms[i]);
        if (tid == 0 || !esperar(&w_fin, 3000)) {
            s0_dec(nombre[i], "colgado", 1);
            continue;
        }
        DosWaitThread(&tid, DCWW_WAIT);
        s0_dec(nombre[i], "apiret", w_rc);
        s0_dec(nombre[i], "dif_ms", w_despues - w_antes);
    }
    DosReleaseMutexSem(h);
    DosCloseMutexSem(h);
}

static void c_carrera(void)
{
    ULONG i, j, h = 0, t0, d, tid;
    ULONG n0 = 0, n640 = 0, otro = 0, mal = 0, colgado = 0, ocupado = 0;

    DosCreateMutexSem(0, &h, 0, 0);
    for (i = 0; i < CARRERAS; i++) {
        d = (i * 7) % 81;
        if (DosRequestMutexSem(h, SEM_IMMEDIATE_RETURN) != 0)
            ocupado++;
        tid = lanzar(1, h, 40);
        t0 = leer(QSV_MS_COUNT);
        while (leer(QSV_MS_COUNT) - t0 < d)
            ;
        for (j = 0; j < (i * 37) % 300; j++)
            leer(QSV_MS_COUNT);
        DosReleaseMutexSem(h);
        if (tid == 0 || !esperar(&w_fin, 3000)) {
            colgado++;
            break;
        }
        DosWaitThread(&tid, DCWW_WAIT);
        if (w_rc == 0) {
            n0++;
            if (w_q_rc != 0 || w_q_tid != w_propio || w_rc2 != 0)
                mal++;
        } else if (w_rc == 640) {
            n640++;
            if (w_q_tid == w_propio)
                mal++;
        } else {
            otro++;
        }
    }
    s0_dec("carrera", "iteraciones", CARRERAS);
    s0_dec("carrera", "con_0", n0);
    s0_dec("carrera", "con_640", n640);
    s0_dec("carrera", "otro", otro);
    s0_dec("carrera", "mal", mal);
    s0_dec("carrera", "ocupado", ocupado);
    s0_dec("carrera", "colgado", colgado);
    DosCloseMutexSem(h);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    (void)e;
    s0_ini("SEMTEST");
    c_contador();
    c_plazos();
    c_carrera();
    return 0;
}
