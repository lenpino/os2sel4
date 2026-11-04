/*
 * SEMMTX.EXE (Spec S0, group H, added by Spec SM, R0; D-216 to D-219). Dual:
 * imports DosWrite, DosQuerySysInfo, DosExit, DosSleep, DosCreateThread,
 * DosWaitThread and the five mutex APIs. Only thread 1 writes; the other
 * threads store what they see in W[] and thread 1 reads it after they end.
 * Every wait of thread 1 is bounded (wait_end), so a hung case is reported
 * («colgado») and the next one runs.
 *   hmtx        HMTX values of three DosCreateMutexSem, after closing the
 *               second and creating another one
 *   estado      fState = TRUE: DosQueryMutexSem (pid is nonzero, tid, count)
 *   anidar      the owner requests the mutex up to 65535 times and once more;
 *               count in Query; releases down to 0 and one more
 *   no_dueno    DosReleaseMutexSem from a thread that is not the owner, and
 *               on a free mutex
 *   cierre_*    DosCloseMutexSem: free (libre), owned by the caller (propio),
 *               owned by another thread (otro), with a waiter (esperas), and
 *               on a handle already closed (doble)
 *   muerto_*    owner died: sin = the owner thread ends with no waiter;
 *               dos = it ends with two waiters (a, then b). Per waiter: the
 *               code it gets, who owns the mutex afterwards (Query), the
 *               count, and what the waiter that comes next gets
 *   orden       three threads of the same priority wait in a known order
 *               (50 ms apart); order in which they get the mutex
 *   plazo_<n>   DosRequestMutexSem with n = 0, 1, 10, 31, 32 and 100 ms on a
 *               mutex owned by thread 1: APIRET and the difference of
 *               QSV_MS_COUNT, next to the same difference of DosSleep(n)
 *   carrera     200 times: thread 1 releases about when the deadline of
 *               another thread expires (offset from -40 to +40 ms); each wait
 *               ends exactly once, with 0 (and Query shows the waiter as
 *               owner) or 640 (and it does not own); the totals and the
 *               violations («mal»)
 *   tid_plazo   a waiter ends with 640; a new thread is created (same TID or
 *               not); thread 1 releases: the new thread is not the owner
 *   tid_dueno   an owner thread ends; a new thread (same TID or not) calls
 *               DosReleaseMutexSem: its APIRET
 *   nombre      a name and DC_SEM_SHARED
 * Variant, a process of its own (D-160), built from this file:
 *   SEMMTXU.EXE (-DSEMMTX_UNO) thread 1 owns a mutex while another thread
 *               waits for it, and ends with DosExit(EXIT_THREAD, 33): the
 *               other thread writes what it gets 300 ms later (case «uno»)
 *   SEMMTXN.EXE (-DSEMMTX_PNULO) a process per case (argument CREATE or
 *               QUERY, D-160): a null phmtx in DosCreateMutexSem and a null
 *               ppid in DosQueryMutexSem, under the exception handler of
 *               lib/xcpt.c; it writes the APIRET or the exception (D-51)
 *   SEMMTXP.EXE (-DSEMMTX_PRIO) case «orden_prio», informative: the same three
 *               waiters as «orden», each with another priority set by
 *               DosSetPriority (PRTYS_THREAD, PRTYC_REGULAR, deltas 0, +30
 *               and +15); order in which they get the mutex. os2sel4 has no
 *               DosSetPriority, so this variant is its own EXE and only the
 *               base probe is decided by scripts/s0-dual.sh (reglas.txt,
 *               D-217)
 */

#include "s0.h"

typedef void (__syscall *PFN)(ULONG);

#define FLAGS (CREATE_READY | STACK_COMMITTED)
#define PILA 0x4000u
#define QSV_MS_COUNT 14u
#define QSV_TIMER_INTERVAL 22u
#define NW 8u
#define MAX_ANIDAR 65535u
#define CARRERAS 200u

/* tib2_ultid of the calling thread (fs:[0x0C] points to the TIB2). */
static ULONG mi_tid(void)
{
    return *(ULONG *)s0_fs(0x0C);
}

#if !defined(SEMMTX_UNO) && !defined(SEMMTX_PNULO)
#define PRTYS_THREAD 2u
#define PRTYC_REGULAR 2u
enum { OP_NADA, OP_PEDIR, OP_DUENO, OP_LIBERAR, OP_CERRAR, OP_PLAZO, OP_CARRERA };

typedef struct {
    volatile ULONG op, h, to;      /* order given by thread 1 */
    volatile ULONG go;             /* thread 1 lets the owner go on */
    volatile ULONG soltar;         /* release right after getting it */
    volatile ULONG tid;            /* from DosCreateThread */
    volatile ULONG propio;         /* tib2_ultid read by the thread itself */
    volatile ULONG tengo;          /* the thread has got the mutex */
    volatile ULONG rc, rc2;        /* APIRET of the request and of the next call */
    volatile ULONG ord;            /* order in which it got the mutex */
    volatile ULONG antes, despues; /* QSV_MS_COUNT around the request */
    volatile ULONG q_rc, q_tid, q_cnt; /* Query done by the thread itself */
    volatile ULONG fin;            /* the thread has finished */
    volatile ULONG retorno;        /* 1: the thread returns holding the mutex */
} TRABAJO;

static TRABAJO W[NW];
static volatile ULONG orden;

static ULONG leer(ULONG indice)
{
    ULONG v[1];

    v[0] = 0;
    DosQuerySysInfo(indice, indice, v, sizeof v);
    return v[0];
}


/* The worker thread; arg is the index in W[]. */
static ULONG __syscall trabajo(ULONG k)
{
    TRABAJO *w = &W[k];
    ULONG pid, tid, cnt;

    w->propio = mi_tid();
    switch (w->op) {
    case OP_PEDIR:
    case OP_DUENO:
        w->rc = DosRequestMutexSem(w->h, w->to);
        if (w->rc == 0 || w->rc == 105) {
            w->tengo = 1;
            w->ord = ++orden;
            while (w->op == OP_DUENO && !w->go)
                DosSleep(1);
            if (w->retorno)
                break;
            if (w->soltar || w->op == OP_DUENO)
                w->rc2 = DosReleaseMutexSem(w->h);
        }
        break;
    case OP_LIBERAR:
        w->rc = DosReleaseMutexSem(w->h);
        break;
    case OP_CERRAR:
        w->rc = DosCloseMutexSem(w->h);
        break;
    case OP_PLAZO:
        w->antes = leer(QSV_MS_COUNT);
        w->rc = DosRequestMutexSem(w->h, w->to);
        w->despues = leer(QSV_MS_COUNT);
        if (w->rc == 0)
            w->rc2 = DosReleaseMutexSem(w->h);
        break;
    case OP_CARRERA:
        w->rc = DosRequestMutexSem(w->h, w->to);
        pid = tid = cnt = 0;
        w->q_rc = DosQueryMutexSem(w->h, &pid, &tid, &cnt);
        w->q_tid = tid;
        w->q_cnt = cnt;
        if (w->rc == 0)
            w->rc2 = DosReleaseMutexSem(w->h);
        break;
    default:
        break;
    }
    w->fin = 1;
    return 0;
}

/* Clears W[k], sets its order and creates the thread; returns its TID or 0. */
static ULONG lanzar(ULONG k, ULONG op, ULONG h, ULONG to)
{
    ULONG tid = 0;

    s0_llenar(&W[k], 0, sizeof W[k]);
    W[k].op = op;
    W[k].h = h;
    W[k].to = to;
    if (DosCreateThread(&tid, (PFN)trabajo, k, FLAGS, PILA) != 0)
        return 0;
    W[k].tid = tid;
    return tid;
}

/* Waits up to ms for W[k] to finish; 1 if it did. */
static int fin_de(ULONG k, ULONG ms)
{
    ULONG t;

    for (t = 0; t < ms && !W[k].fin; t += 5)
        DosSleep(5);
    return W[k].fin != 0;
}

/* Reaps thread k (the TID can be reused after this) and reports a hang. */
static void cosechar(const char *caso, ULONG k)
{
    ULONG t = W[k].tid;

    if (!fin_de(k, 3000)) {
        s0_dec(caso, "colgado", k);
        return;
    }
    DosWaitThread(&t, DCWW_WAIT);
}

static void cat(char *dst, const char *a, const char *b)
{
    while (*a)
        *dst++ = *a++;
    while (*b)
        *dst++ = *b++;
    *dst = 0;
}

/* Query of thread 1: <pre>_apiret, <pre>_pid_nz, <pre>_tid, <pre>_count. */
static ULONG nuevo(const char *caso, const char *campo, ULONG attr, ULONG estado)
{
    ULONG h = 0xEEEEEEEEu;
    APIRET rc = DosCreateMutexSem(0, &h, attr, estado);
    char c[40];

    cat(c, campo, "_crear");
    s0_dec(caso, c, rc);
    cat(c, campo, "_hmtx");
    s0_hex(caso, c, h);
    return rc == 0 ? h : 0;
}

#ifndef SEMMTX_PRIO
static void consulta(const char *caso, const char *pre, ULONG h)
{
    char campo[40];
    ULONG pid = 0xEEEEEEEEu, tid = 0xEEEEEEEEu, cnt = 0xEEEEEEEEu;
    APIRET rc = DosQueryMutexSem(h, &pid, &tid, &cnt);

    cat(campo, pre, "_apiret");
    s0_dec(caso, campo, rc);
    cat(campo, pre, "_pid_nz");
    s0_dec(caso, campo, pid != 0 && pid != 0xEEEEEEEEu);
    cat(campo, pre, "_pid");
    s0_hex(caso, campo, pid);
    cat(campo, pre, "_tid");
    s0_hex(caso, campo, tid);
    cat(campo, pre, "_count");
    s0_hex(caso, campo, cnt);
}


static void c_hmtx(void)
{
    ULONG a = nuevo("hmtx", "a", 0, 0), b = nuevo("hmtx", "b", 0, 0), c = nuevo("hmtx", "c", 0, 0);
    ULONG d;

    s0_dec("hmtx", "cierra_b", DosCloseMutexSem(b));
    d = nuevo("hmtx", "d", 0, 0);
    s0_dec("hmtx", "cierra_a", DosCloseMutexSem(a));
    s0_dec("hmtx", "cierra_c", DosCloseMutexSem(c));
    s0_dec("hmtx", "cierra_d", DosCloseMutexSem(d));
    nuevo("hmtx", "e", 0, 0);
}

static void c_estado(void)
{
    ULONG h = nuevo("estado", "m", 0, 1);

    consulta("estado", "q", h);
    s0_dec("estado", "tid_propio", mi_tid());
    s0_dec("estado", "libera", DosReleaseMutexSem(h));
    consulta("estado", "q_libre", h);
    DosCloseMutexSem(h);
}

static void c_anidar(void)
{
    ULONG h = nuevo("anidar", "m", 0, 0), i, primero = 0;
    APIRET rc = 0;

    for (i = 1; i <= MAX_ANIDAR; i++) {
        rc = DosRequestMutexSem(h, SEM_IMMEDIATE_RETURN);
        if (rc != 0 && primero == 0)
            primero = i;
    }
    s0_dec("anidar", "primer_error", primero);
    consulta("anidar", "q65535", h);
    s0_dec("anidar", "mas", DosRequestMutexSem(h, SEM_IMMEDIATE_RETURN));
    consulta("anidar", "q_mas", h);
    for (i = 0; i < MAX_ANIDAR + 2 && DosReleaseMutexSem(h) == 0; i++)
        ;
    s0_dec("anidar", "liberaciones", i);
    s0_dec("anidar", "ultima", DosReleaseMutexSem(h));
    consulta("anidar", "q_fin", h);
    DosCloseMutexSem(h);
}

static void c_no_dueno(void)
{
    ULONG h = nuevo("no_dueno", "m", 0, 1);

    lanzar(0, OP_LIBERAR, h, 0);
    cosechar("no_dueno", 0);
    s0_dec("no_dueno", "otro_hilo", W[0].rc);
    consulta("no_dueno", "q_tras_otro", h);
    s0_dec("no_dueno", "libera_dueno", DosReleaseMutexSem(h));
    s0_dec("no_dueno", "libre", DosReleaseMutexSem(h));
    DosCloseMutexSem(h);
}

static void c_cierre(void)
{
    ULONG h = nuevo("cierre_libre", "m", 0, 0);

    s0_dec("cierre_libre", "cierra", DosCloseMutexSem(h));
    s0_dec("cierre_doble", "cierra", DosCloseMutexSem(h));
    consulta("cierre_doble", "q", h);

    h = nuevo("cierre_propio", "m", 0, 1);
    s0_dec("cierre_propio", "cierra", DosCloseMutexSem(h));
    consulta("cierre_propio", "q", h);
    s0_dec("cierre_propio", "libera", DosReleaseMutexSem(h));
    s0_dec("cierre_propio", "cierra2", DosCloseMutexSem(h));

    h = nuevo("cierre_otro", "m", 0, 0);
    lanzar(0, OP_DUENO, h, SEM_IMMEDIATE_RETURN);
    DosSleep(100);
    s0_dec("cierre_otro", "cierra", DosCloseMutexSem(h));
    consulta("cierre_otro", "q", h);
    W[0].go = 1;
    cosechar("cierre_otro", 0);
    s0_dec("cierre_otro", "otro_libera", W[0].rc2);
    s0_dec("cierre_otro", "cierra2", DosCloseMutexSem(h));

    h = nuevo("cierre_esperas", "m", 0, 1);
    lanzar(0, OP_PEDIR, h, SEM_INDEFINITE_WAIT);
    W[0].soltar = 1;
    DosSleep(100);
    s0_dec("cierre_esperas", "cierra", DosCloseMutexSem(h));
    s0_dec("cierre_esperas", "libera", DosReleaseMutexSem(h));
    DosSleep(100);
    s0_dec("cierre_esperas", "espera_rc", W[0].rc);
    s0_dec("cierre_esperas", "espera_fin", W[0].fin);
    cosechar("cierre_esperas", 0);
    s0_dec("cierre_esperas", "cierra2", DosCloseMutexSem(h));
}

/* Who owns the mutex according to Query, among the waiters 0 and 1 (1-based;
 * 0 = none of them). */
static ULONG quien(ULONG h, ULONG a, ULONG b)
{
    ULONG pid = 0, tid = 0, cnt = 0;

    if (DosQueryMutexSem(h, &pid, &tid, &cnt) != 0)
        return 0xFFFFFFFFu;
    return tid == a ? 1 : tid == b ? 2 : 0;
}

static void c_muerto(void)
{
    ULONG h, ta, tb;

    /* sin: the owner ends and nobody waits. */
    h = nuevo("muerto_sin", "m", 0, 0);
    lanzar(0, OP_DUENO, h, SEM_IMMEDIATE_RETURN);
    W[0].retorno = 1;
    W[0].go = 1;
    cosechar("muerto_sin", 0);
    s0_dec("muerto_sin", "dueno_rc", W[0].rc);
    consulta("muerto_sin", "q_antes", h);
    s0_dec("muerto_sin", "pide", DosRequestMutexSem(h, SEM_IMMEDIATE_RETURN));
    consulta("muerto_sin", "q_despues", h);
    s0_dec("muerto_sin", "dueno_soy_yo", quien(h, mi_tid(), 0));
    s0_dec("muerto_sin", "libera", DosReleaseMutexSem(h));
    consulta("muerto_sin", "q_libre", h);
    s0_dec("muerto_sin", "pide2", DosRequestMutexSem(h, SEM_IMMEDIATE_RETURN));
    DosReleaseMutexSem(h);
    s0_dec("muerto_sin", "cierra", DosCloseMutexSem(h));

    /* dos: the owner ends with two waiters, a then b. */
    h = nuevo("muerto_dos", "m", 0, 0);
    lanzar(0, OP_DUENO, h, SEM_IMMEDIATE_RETURN);
    W[0].retorno = 1;
    DosSleep(100);
    ta = lanzar(1, OP_DUENO, h, SEM_INDEFINITE_WAIT);
    DosSleep(50);
    tb = lanzar(2, OP_DUENO, h, SEM_INDEFINITE_WAIT);
    DosSleep(50);
    W[0].go = 1;
    DosSleep(300);
    s0_dec("muerto_dos", "a_rc", W[1].rc);
    s0_dec("muerto_dos", "b_rc", W[2].rc);
    s0_dec("muerto_dos", "a_orden", W[1].ord);
    s0_dec("muerto_dos", "b_orden", W[2].ord);
    s0_dec("muerto_dos", "dueno", quien(h, ta, tb));
    consulta("muerto_dos", "q", h);
    W[1].go = 1;
    DosSleep(200);
    s0_dec("muerto_dos", "a_libera", W[1].rc2);
    s0_dec("muerto_dos", "b_rc_tras_a", W[2].rc);
    s0_dec("muerto_dos", "dueno_tras_a", quien(h, ta, tb));
    consulta("muerto_dos", "q_tras_a", h);
    W[2].go = 1;
    DosSleep(100);
    s0_dec("muerto_dos", "b_libera", W[2].rc2);
    consulta("muerto_dos", "q_fin", h);
    cosechar("muerto_dos", 0);
    cosechar("muerto_dos", 1);
    cosechar("muerto_dos", 2);
    s0_dec("muerto_dos", "cierra", DosCloseMutexSem(h));
}

static void c_orden(void)
{
    ULONG h = nuevo("orden", "m", 0, 1), k;
    char campo[8];

    for (k = 0; k < 3; k++) {
        lanzar(k, OP_PEDIR, h, SEM_INDEFINITE_WAIT);
        W[k].soltar = 1;
        DosSleep(50);
    }
    DosReleaseMutexSem(h);
    DosSleep(300);
    for (k = 0; k < 3; k++) {
        cat(campo, "orden_", "x");
        campo[6] = (char)('a' + k);
        s0_dec("orden", campo, W[k].ord);
        cat(campo, "rc_", "x");
        campo[3] = (char)('a' + k);
        s0_dec("orden", campo, W[k].rc);
    }
    for (k = 0; k < 3; k++)
        cosechar("orden", k);
    DosCloseMutexSem(h);
}


static void c_plazos(void)
{
    static const ULONG ms[] = {0, 1, 10, 31, 32, 100};
    static const char *const nombres[] = {"plazo_0", "plazo_1", "plazo_10", "plazo_31", "plazo_32",
                                          "plazo_100"};
    ULONG i, h, antes, despues;

    s0_dec("plazo", "intervalo", leer(QSV_TIMER_INTERVAL));
    for (i = 0; i < 6; i++) {
        h = nuevo(nombres[i], "m", 0, 1);
        lanzar(0, OP_PLAZO, h, ms[i]);
        cosechar(nombres[i], 0);
        s0_dec(nombres[i], "pedido", ms[i]);
        s0_dec(nombres[i], "apiret", W[0].rc);
        s0_dec(nombres[i], "dif", W[0].despues - W[0].antes);
        antes = leer(QSV_MS_COUNT);
        DosSleep(ms[i]);
        despues = leer(QSV_MS_COUNT);
        s0_dec(nombres[i], "dif_sleep", despues - antes);
        DosReleaseMutexSem(h);
        DosCloseMutexSem(h);
    }
}

/* Thread 1 releases about when the deadline of the waiter expires. */
static void c_carrera(void)
{
    ULONG i, h = nuevo("carrera", "m", 0, 0), t0, d;
    ULONG n0 = 0, n640 = 0, otro = 0, mal = 0, colgado = 0, ocupado = 0;
    ULONG j;

    for (i = 0; i < CARRERAS; i++) {
        d = (i * 7) % 81;
        if (DosRequestMutexSem(h, SEM_IMMEDIATE_RETURN) != 0)
            ocupado++;
        lanzar(0, OP_CARRERA, h, 40);
        t0 = leer(QSV_MS_COUNT);
        while (leer(QSV_MS_COUNT) - t0 < d)
            ;
        for (j = 0; j < (i * 37) % 300; j++)
            leer(QSV_MS_COUNT);
        DosReleaseMutexSem(h);
        if (!fin_de(0, 3000)) {
            colgado++;
            break;
        }
        if (W[0].rc == 0) {
            n0++;
            if (W[0].q_rc != 0 || W[0].q_tid != W[0].propio || W[0].rc2 != 0)
                mal++;
        } else if (W[0].rc == 640) {
            n640++;
            if (W[0].q_tid == W[0].propio)
                mal++;
        } else {
            otro++;
        }
        cosechar("carrera", 0);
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

static void c_tid_plazo(void)
{
    ULONG h = nuevo("tid_plazo", "m", 0, 1), ta, tb;

    ta = lanzar(0, OP_PEDIR, h, 50);
    cosechar("tid_plazo", 0);
    s0_dec("tid_plazo", "espera_rc", W[0].rc);
    tb = lanzar(1, OP_NADA, h, 0);
    s0_dec("tid_plazo", "mismo_tid", ta == tb);
    DosSleep(100);
    s0_dec("tid_plazo", "libera", DosReleaseMutexSem(h));
    consulta("tid_plazo", "q", h);
    s0_dec("tid_plazo", "nuevo_es_dueno", quien(h, tb, 0));
    cosechar("tid_plazo", 1);
    s0_dec("tid_plazo", "pide", DosRequestMutexSem(h, SEM_IMMEDIATE_RETURN));
    DosReleaseMutexSem(h);
    DosCloseMutexSem(h);
}

static void c_tid_dueno(void)
{
    ULONG h = nuevo("tid_dueno", "m", 0, 0), ta, tb;

    ta = lanzar(0, OP_DUENO, h, SEM_IMMEDIATE_RETURN);
    W[0].retorno = 1;
    W[0].go = 1;
    cosechar("tid_dueno", 0);
    tb = lanzar(1, OP_LIBERAR, h, 0);
    cosechar("tid_dueno", 1);
    s0_dec("tid_dueno", "mismo_tid", ta == tb);
    s0_dec("tid_dueno", "dueno_rc", W[0].rc);
    s0_dec("tid_dueno", "libera_nuevo", W[1].rc);
    consulta("tid_dueno", "q", h);
    DosCloseMutexSem(h);
}

static void c_nombre(void)
{
    ULONG h = 0xEEEEEEEEu;
    APIRET rc = DosCreateMutexSem("\\SEM32\\SEMMTX1", &h, 0, 0);

    s0_dec("nombre", "con_nombre", rc);
    s0_hex("nombre", "con_nombre_hmtx", h);
    if (rc == 0)
        DosCloseMutexSem(h);
    h = 0xEEEEEEEEu;
    rc = DosCreateMutexSem(0, &h, DC_SEM_SHARED, 0);
    s0_dec("nombre", "compartido", rc);
    s0_hex("nombre", "compartido_hmtx", h);
    if (rc == 0)
        DosCloseMutexSem(h);
}

#endif /* SEMMTX_PRIO */

#ifdef SEMMTX_PRIO
/* Same as c_orden, but each waiter has another priority: a 0, b +30, c +15
 * (all PRTYC_REGULAR). Informative: the wake-up order is not a guarantee
 * (D-217). */
static void c_orden_prio(void)
{
    static const long delta[3] = {0, 30, 15};
    ULONG h = nuevo("orden_prio", "m", 0, 1), k;
    char campo[12];

    for (k = 0; k < 3; k++) {
        lanzar(k, OP_PEDIR, h, SEM_INDEFINITE_WAIT);
        W[k].soltar = 1;
        cat(campo, "prio_rc_", "x");
        campo[8] = (char)('a' + k);
        s0_dec("orden_prio", campo, DosSetPriority(PRTYS_THREAD, PRTYC_REGULAR, delta[k], W[k].tid));
        DosSleep(50);
    }
    DosReleaseMutexSem(h);
    DosSleep(300);
    for (k = 0; k < 3; k++) {
        cat(campo, "orden_", "x");
        campo[6] = (char)('a' + k);
        s0_dec("orden_prio", campo, W[k].ord);
        cat(campo, "rc_", "x");
        campo[3] = (char)('a' + k);
        s0_dec("orden_prio", campo, W[k].rc);
    }
    for (k = 0; k < 3; k++)
        cosechar("orden_prio", k);
    DosCloseMutexSem(h);
}
#endif

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    (void)e;
    s0_ini("SEMMTX");
#ifdef SEMMTX_PRIO
    c_orden_prio();
#else
    c_hmtx();
    c_estado();
    c_anidar();
    c_no_dueno();
    c_cierre();
    c_muerto();
    c_orden();
    c_plazos();
    c_carrera();
    c_tid_plazo();
    c_tid_dueno();
    c_nombre();
#endif
    return 0;
}

#elif defined(SEMMTX_PNULO)

/*
 * Null output pointers (D-51, D-160), a process per case under the handler of
 * lib/xcpt.c: the argument is CREATE (DosCreateMutexSem with phmtx = NULL) or
 * QUERY (DosQueryMutexSem of a mutex owned by thread 1 with ppid = NULL). The
 * handler writes the exception and ends the process; without one, the APIRET
 * is written. In QUERY, tid and count are written after the call, to see
 * whether the API wrote them before failing.
 */
ULONG __syscall sonda(const S0_ENTRADA *e)
{
    EXCEPTIONREGISTRATIONRECORD reg;
    const char *arg = s0_args(e->linea);
    ULONG h = 0xEEEEEEEEu, tid = 0xEEEEEEEEu, cnt = 0xEEEEEEEEu;
    int crear = s0_es(arg, "CREATE");
    APIRET rc;

    s0_ini("SEMMTX");
    if (!crear && !s0_es(arg, "QUERY")) {
        s0_texto("uso", "argumento", arg, 32);
        return 1;
    }
    if (!crear) {
        s0_dec("pnulo_query", "m_crear", DosCreateMutexSem(0, &h, 0, 1));
        s0_hex("pnulo_query", "m_hmtx", h);
        s0_hex("pnulo_query", "tid_propio", mi_tid());
    }
    s0_xcpt_caso(crear ? "pnulo_create" : "pnulo_query");
    reg.prev_structure = 0;
    reg.ExceptionHandler = s0_xcpt_manejador;
    s0_dec("manejador", "apiret", DosSetExceptionHandler(&reg));
    if (crear) {
        rc = DosCreateMutexSem(0, 0, 0, 0);
        s0_dec("pnulo_create", "apiret", rc);
    } else {
        rc = DosQueryMutexSem(h, 0, &tid, &cnt);
        s0_dec("pnulo_query", "apiret", rc);
        s0_hex("pnulo_query", "tid", tid);
        s0_hex("pnulo_query", "count", cnt);
    }
    DosUnsetExceptionHandler(&reg);
    return 0;
}

#else /* SEMMTX_UNO */

static ULONG uno_h;

/* The second thread: requests the mutex that thread 1 owns and writes what
 * it gets after thread 1 has ended. */
static ULONG __syscall segundo(ULONG arg)
{
    ULONG pid = 0, tid = 0, cnt = 0, rc;

    (void)arg;
    rc = DosRequestMutexSem(uno_h, SEM_INDEFINITE_WAIT);
    DosSleep(300);
    s0_dec("uno", "espera_rc", rc);
    s0_dec("uno", "q_apiret", DosQueryMutexSem(uno_h, &pid, &tid, &cnt));
    s0_dec("uno", "q_dueno_soy_yo", tid == mi_tid());
    s0_hex("uno", "q_count", cnt);
    DosExit(EXIT_THREAD, 55);
    return 0;
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG tid = 0;

    (void)e;
    s0_ini("SEMMTX");
    s0_dec("uno", "crear", DosCreateMutexSem(0, &uno_h, 0, 1));
    s0_dec("uno", "hilo", DosCreateThread(&tid, (PFN)segundo, 0, FLAGS, PILA));
    DosSleep(100);
    DosExit(EXIT_THREAD, 33);
    return 0;
}

#endif
