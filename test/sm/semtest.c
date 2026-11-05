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
 *   anidar     the owner requests the mutex 65 535 times (the next gives 103),
 *              Query shows the count, and the releases end at 0 (the next is 288)
 *   no_dueno   288 for DosReleaseMutexSem of a thread that is not the owner and
 *              of a free mutex; 301 for DosCloseMutexSem of an owned one
 *   maximo     DosCreateMutexSem until the table is full (64): the next is 290
 *   muerto     R5, D-246: the owner thread ends with two threads waiting; both
 *              get 105 once, Query gives 105 with the TID of the dead owner and
 *              count 1, request and release give 105, and the close gives 0
 *   tid        case 11: a wait ends with 640 and its thread ends; a new thread
 *              (the same TID, if the system reuses it) is not the owner when
 *              thread 1 releases; the new thread that releases the mutex of an
 *              owner that died gets 105, not a success
 *   fin        last, with the process still holding waits: thread 1 returns
 *              while two threads wait (one indefinitely, one with a deadline
 *              of 10 minutes): COM2 must show no waits and no alarm afterwards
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

/* --- R5: nesting, ownership, table limit, end of threads and of the process ---------- */

static volatile ULONG g_h, g_h2, g_soltar, g_tomado, g_tid_dueno, g_rc_dueno;
static volatile ULONG g_fin[4], g_rc[4], g_propio[4];

static ULONG propio(void)
{
    return *(ULONG *)s0_fs(0x0C);   /* tib2_ultid */
}

/*
 * Thread 1 waits up to ms for the thread with TID tid to end; 1 if it did. Any
 * answer other than «not terminated» (294) counts: the end of a thread that
 * nobody was waiting for may already be gone (Spec S10, R8; D-209).
 */
static int fin_de(ULONG tid, ULONG ms)
{
    ULONG t;

    for (t = 0; t < ms; t += 5) {
        ULONG w = tid;

        if (DosWaitThread(&w, DCWW_NOWAIT) != 294u)
            return 1;
        DosSleep(5);
    }
    return 0;
}

static void c_anidar(void)
{
    ULONG h = 0, i, rc, mal = 0, pid = 0, tid = 0, cnt = 0, rc103 = 0, rc288 = 0;

    DosCreateMutexSem(0, &h, 0, 0);
    for (i = 0; i < 65535u; i++) {
        rc = DosRequestMutexSem(h, SEM_INDEFINITE_WAIT);
        if (rc != 0)
            mal++;
    }
    rc103 = DosRequestMutexSem(h, SEM_INDEFINITE_WAIT);
    DosQueryMutexSem(h, &pid, &tid, &cnt);
    s0_dec("anidar", "malos", mal);
    s0_dec("anidar", "mas_uno", rc103);
    s0_dec("anidar", "cuenta", cnt);
    mal = 0;
    for (i = 0; i < 65535u; i++) {
        if (DosReleaseMutexSem(h) != 0)
            mal++;
    }
    rc288 = DosReleaseMutexSem(h);
    cnt = 0xEEEEEEEEu;
    DosQueryMutexSem(h, &pid, &tid, &cnt);
    s0_dec("anidar", "malas_liberaciones", mal);
    s0_dec("anidar", "liberar_de_mas", rc288);
    s0_dec("anidar", "cuenta_final", cnt);
    DosCloseMutexSem(h);
}

static ULONG __syscall liberador(ULONG k)
{
    g_rc[k] = DosReleaseMutexSem(g_h);
    g_fin[k] = 1;
    return 0;
}

static void c_no_dueno(void)
{
    ULONG h = 0, tid = 0, rc_otro, rc_libre, rc_cierre, rc_cierre2;

    DosCreateMutexSem(0, &h, 0, 1);   /* thread 1 owns it */
    g_h = h;
    g_fin[0] = g_rc[0] = 0;
    DosCreateThread(&tid, (PFN)liberador, 0, FLAGS, PILA);
    esperar(&g_fin[0], 3000);
    rc_otro = g_rc[0];
    DosWaitThread(&tid, DCWW_WAIT);
    rc_cierre = DosCloseMutexSem(h);   /* owned: 301 */
    DosReleaseMutexSem(h);
    rc_libre = DosReleaseMutexSem(h);  /* free: 288 */
    rc_cierre2 = DosCloseMutexSem(h);
    s0_dec("no_dueno", "liberar_otro", rc_otro);
    s0_dec("no_dueno", "liberar_libre", rc_libre);
    s0_dec("no_dueno", "cerrar_con_dueno", rc_cierre);
    s0_dec("no_dueno", "cerrar_libre", rc_cierre2);
}

static void c_maximo(void)
{
    ULONG hs[80], n = 0, rc = 0, i, cerrados = 0;

    for (i = 0; i < 80 && rc == 0; i++) {
        hs[i] = 0;
        rc = DosCreateMutexSem(0, &hs[i], 0, 0);
        if (rc == 0)
            n++;
    }
    s0_dec("maximo", "creados", n);
    s0_dec("maximo", "apiret", rc);
    for (i = 0; i < n; i++)
        cerrados += DosCloseMutexSem(hs[i]) == 0;
    s0_dec("maximo", "cerrados", cerrados);
    rc = DosCreateMutexSem(0, &hs[0], 0, 0);   /* the table is usable again */
    s0_dec("maximo", "otra_vez", rc);
    DosCloseMutexSem(hs[0]);
}

/* The owner takes the mutex, says so and ends when thread 1 lets it. */
static ULONG __syscall dueno_que_muere(ULONG k)
{
    ULONG t;

    (void)k;
    g_tid_dueno = propio();
    g_rc_dueno = DosRequestMutexSem(g_h, SEM_INDEFINITE_WAIT);
    g_tomado = 1;
    for (t = 0; t < 10000 && !g_soltar; t += 5)
        DosSleep(5);
    return 0;
}

static ULONG __syscall espera_indefinida(ULONG k)
{
    g_propio[k] = propio();
    g_rc[k] = DosRequestMutexSem(g_h, SEM_INDEFINITE_WAIT);
    g_fin[k] = 1;
    return 0;
}

static void c_muerto(void)
{
    ULONG h = 0, td = 0, ta = 0, tb = 0, pid = 0, tid = 0, cnt = 0, i;
    ULONG rc_q, rc_p0, rc_pi, rc_rel, rc_cierre;

    DosCreateMutexSem(0, &h, 0, 0);
    g_h = h;
    g_soltar = g_tomado = g_tid_dueno = g_rc_dueno = 0;
    for (i = 0; i < 4; i++)
        g_fin[i] = g_rc[i] = 0;
    DosCreateThread(&td, (PFN)dueno_que_muere, 0, FLAGS, PILA);
    esperar(&g_tomado, 3000);
    DosCreateThread(&ta, (PFN)espera_indefinida, 0, FLAGS, PILA);
    DosCreateThread(&tb, (PFN)espera_indefinida, 1, FLAGS, PILA);
    DosSleep(150);   /* both are blocked in the server */
    s0_dec("muerto", "bloqueadas", g_fin[0] == 0 && g_fin[1] == 0);
    pid = tid = cnt = 0;
    rc_q = DosQueryMutexSem(h, &pid, &tid, &cnt);
    s0_dec("muerto", "query_antes", rc_q);
    s0_dec("muerto", "tid_antes", tid == g_tid_dueno);
    s0_dec("muerto", "cuenta_antes", cnt);
    g_soltar = 1;
    if (!esperar(&g_fin[0], 3000) || !esperar(&g_fin[1], 3000)) {
        s0_dec("muerto", "colgado", 1);
        return;
    }
    fin_de(td, 3000);
    s0_dec("muerto", "dueno_apiret", g_rc_dueno);
    s0_dec("muerto", "espera_a", g_rc[0]);
    s0_dec("muerto", "espera_b", g_rc[1]);
    pid = tid = cnt = 0;
    rc_q = DosQueryMutexSem(h, &pid, &tid, &cnt);
    s0_dec("muerto", "query_despues", rc_q);
    s0_dec("muerto", "tid_muerto", tid == g_tid_dueno);
    s0_dec("muerto", "cuenta_despues", cnt);
    rc_p0 = DosRequestMutexSem(h, SEM_IMMEDIATE_RETURN);
    rc_pi = DosRequestMutexSem(h, SEM_INDEFINITE_WAIT);
    rc_rel = DosReleaseMutexSem(h);
    s0_dec("muerto", "pedir_inmediato", rc_p0);
    s0_dec("muerto", "pedir_indefinido", rc_pi);
    s0_dec("muerto", "liberar", rc_rel);
    rc_cierre = DosCloseMutexSem(h);
    s0_dec("muerto", "cerrar", rc_cierre);
    DosWaitThread(&ta, DCWW_NOWAIT);
    DosWaitThread(&tb, DCWW_NOWAIT);
}

static ULONG __syscall espera_con_plazo(ULONG k)
{
    g_propio[k] = propio();
    g_rc[k] = DosRequestMutexSem(g_h, 30);
    g_fin[k] = 1;
    return 0;
}

/* The new thread does not touch the mutex: thread 1 releases and Query tells who owns it. */
static ULONG __syscall hilo_nuevo(ULONG k)
{
    g_propio[k] = propio();
    g_fin[k] = 1;
    return 0;
}

static ULONG __syscall libera_el_nuevo(ULONG k)
{
    g_propio[k] = propio();
    g_rc[k] = DosReleaseMutexSem(g_h);
    g_fin[k] = 1;
    return 0;
}

static void c_tid(void)
{
    ULONG h = 0, t1 = 0, t2 = 0, t3 = 0, t4 = 0, pid = 0, tid = 0, cnt = 0, rc;
    ULONG i;

    /* A wait that expires (640), its thread ends, a new thread, and thread 1 releases. */
    for (i = 0; i < 4; i++)
        g_fin[i] = g_rc[i] = g_propio[i] = 0;
    DosCreateMutexSem(0, &h, 0, 1);   /* thread 1 owns it */
    g_h = h;
    DosCreateThread(&t1, (PFN)espera_con_plazo, 0, FLAGS, PILA);
    esperar(&g_fin[0], 3000);
    fin_de(t1, 3000);
    DosCreateThread(&t2, (PFN)hilo_nuevo, 1, FLAGS, PILA);
    esperar(&g_fin[1], 3000);
    fin_de(t2, 3000);
    s0_dec("tid", "espera", g_rc[0]);
    s0_dec("tid", "mismo_tid", t1 == t2);
    rc = DosReleaseMutexSem(h);
    pid = tid = cnt = 0xEEEEEEEEu;
    DosQueryMutexSem(h, &pid, &tid, &cnt);
    s0_dec("tid", "liberar", rc);
    s0_dec("tid", "libre_cuenta", cnt);
    s0_dec("tid", "libre_tid_sin_tocar", tid == 0xEEEEEEEEu);
    DosCloseMutexSem(h);

    /* An owner ends and its TID is reused by the thread that releases the mutex: 105 (D-246). */
    for (i = 0; i < 4; i++)
        g_fin[i] = g_rc[i] = 0;
    h = 0;
    DosCreateMutexSem(0, &h, 0, 0);
    g_h = h;
    g_soltar = g_tomado = 0;
    DosCreateThread(&t3, (PFN)dueno_que_muere, 0, FLAGS, PILA);
    esperar(&g_tomado, 3000);
    g_soltar = 1;
    fin_de(t3, 3000);
    DosCreateThread(&t4, (PFN)libera_el_nuevo, 2, FLAGS, PILA);
    esperar(&g_fin[2], 3000);
    fin_de(t4, 3000);
    s0_dec("tid", "dueno_mismo_tid", t3 == t4);
    s0_dec("tid", "liberar_nuevo", g_rc[2]);
    DosCloseMutexSem(h);
}

static ULONG __syscall espera_final(ULONG k)
{
    g_rc[k] = DosRequestMutexSem(k == 0 ? g_h : g_h2, k == 0 ? SEM_INDEFINITE_WAIT : 600000u);
    g_fin[k] = 1;
    return 0;
}

/* The last case: the process ends with two threads blocked in the server, one with a deadline. */
static void c_fin(void)
{
    ULONG h1 = 0, h2 = 0, ta = 0, tb = 0;

    DosCreateMutexSem(0, &h1, 0, 1);
    DosCreateMutexSem(0, &h2, 0, 1);
    g_h = h1;
    g_h2 = h2;
    g_fin[0] = g_fin[1] = 0;
    DosCreateThread(&ta, (PFN)espera_final, 0, FLAGS, PILA);
    DosCreateThread(&tb, (PFN)espera_final, 1, FLAGS, PILA);
    DosSleep(200);
    s0_dec("fin", "bloqueadas", g_fin[0] == 0 && g_fin[1] == 0);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    (void)e;
    s0_ini("SEMTEST");
    c_contador();
    c_plazos();
    c_carrera();
    c_anidar();
    c_no_dueno();
    c_maximo();
    c_muerto();
    c_tid();
    c_fin();
    return 0;
}
