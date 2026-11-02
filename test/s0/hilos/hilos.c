/*
 * HILOS.EXE (Spec S0, group G, added by Spec S10, R0; D-208 to D-210). Dual:
 * imports DosWrite, DosQuerySysInfo, DosExit, DosSleep, DosCreateThread,
 * DosWaitThread, DosResumeThread and DosQueryMem. Only thread 1 writes;
 * the other threads store what they see. Threads wait with DosSleep(1),
 * never spinning.
 *   ulpri        tib2_ulpri of thread 1
 *   secuencia    TIDs of three threads (a, b, c); b ends and is waited for;
 *                TID of the next one (d); all end; TID of one more (e)
 *   entrada      a thread whose first instruction is hilent.asm: EAX to EDI,
 *                EBP, ESP (as the distance to tib_pstacklimit), EFLAGS,
 *                segment registers, [ESP+0], [ESP+4] (the parameter,
 *                0x12345678), FPU control and status words, tib2_ultid and
 *                tib2_ulpri of the new thread, stack size from its TIB
 *   pila_sparse, pila_commit
 *                DosQueryMem over the 64 KB stack of a thread created with
 *                STACK_SPARSE or STACK_COMMITTED, region by region, from the
 *                thread itself
 *   pmin_<s|c><0|1|4095|4|4097|8>
 *                (Spec S10, R7; corrected on 1 and 2 November 2026) the
 *                minimum stack: cbStack = 0, 1, 4095, 4096, 4097 and 8192,
 *                each with STACK_SPARSE (s) and STACK_COMMITTED (c); every
 *                case starts empty. DosQueryMem walks the stack object from
 *                its base (tib_pstack), without a 64 KB bound, to its end:
 *                the first free region, the first page of another object or
 *                the first query that fails, none of them written. Writes the
 *                size asked, the regions and, apart, the size from the TIB,
 *                the committed pages (PAG_COMMIT without PAG_GUARD), the
 *                guard pages (PAG_GUARD) and the limits of the object
 *                (whether its first page is the base, and its end from
 *                tib_pstack)
 *   espera_opcion
 *                (Spec S10, R8) DosWaitThread with option = 2 on a thread
 *                that ends 100 ms later: the APIRET and *ptid
 *   resume       DosResumeThread on a thread created with CREATE_SUSPENDED
 *                (whether it ran before, APIRET, whether it ran after), on
 *                the same thread once ended, on a running thread, on thread
 *                1 from itself and on TID 999
 *   propio       DosWaitThread with DCWW_NOWAIT on thread 1 from thread 1
 *                and from another thread, and on itself from that thread
 *   cero_uno     DosWaitThread with ptid = 0 while one thread ends
 *   cero_esc     the same, three times, with three threads ending 100 ms
 *                apart (which one each wait returns)
 *   cero_sim     three threads ending at the same time: one wait with
 *                ptid = 0, and 300 ms later another with DCWW_NOWAIT
 *   mismo_tid    two threads wait for the same TID while it ends
 *   cero_esperan two threads wait with ptid = 0 while a third ends, and
 *                again after they are told to end
 *   cero_solo    (last, only if no thread is left) ptid = 0 with no other
 *                thread: DCWW_NOWAIT and then DCWW_WAIT
 * Variants, each a process of its own (D-160), built from this file:
 *   HILOSU.EXE   (-DHILOS_UNO) thread 1 ends with DosExit(EXIT_THREAD, 33)
 *                while another thread lives; that one writes 300 ms later
 *                and ends with DosExit(EXIT_THREAD, 55): the ERRORLEVEL of
 *                S0.CMD says whether the process went on and with which code
 *   HILOSR.EXE   (-DHILOS_RETORNO) the same, but the last thread returns 77
 *                from pfn
 *   HILOSN.EXE   (-DHILOS_NPTID) DosCreateThread with ptid = NULL, under
 *                the exception handler of lib/xcpt.c
 *   HILOSF.EXE   (-DHILOS_NPFN) DosCreateThread with pfn = NULL
 *   HILOSW.EXE   (-DHILOS_WPTID; Spec S10, R8) DosWaitThread(DCWW_WAIT)
 *                with a ptid that is not NULL but invalid (a page freed
 *                with DosFreeMem), while another thread lives, under the
 *                exception handler of lib/xcpt.c
 *   HILOSP.EXE   (-DHILOS_PADRE; ArcaOS only: DosExecPgm is outside the
 *                map) runs HILOSU, HILOSR and HILOSF with EXEC_SYNC and
 *                writes their RESULTCODES
 */

#include "s0.h"

typedef void (__syscall *PFN)(ULONG);

#define FLAGS (CREATE_READY | STACK_COMMITTED)
#define PILA 0x4000u

#if !defined(HILOS_UNO) && !defined(HILOS_RETORNO) && !defined(HILOS_NPTID) && \
    !defined(HILOS_NPFN) && !defined(HILOS_PADRE) && !defined(HILOS_WPTID)
#define HILOS_BASE
#endif

/* Each variant compiles only the helpers it uses (-we). */
#ifdef HILOS_BASE
static volatile ULONG salir[8];

/* Ends when salir[k] is set; returns k. */
static ULONG __syscall bloqueado(ULONG k)
{
    while (!salir[k])
        DosSleep(1);
    return k;
}
#endif

#if defined(HILOS_BASE) || defined(HILOS_NPTID) || defined(HILOS_WPTID)
/* Ends after ms milliseconds. */
static ULONG __syscall dormido(ULONG ms)
{
    DosSleep(ms);
    return 0;
}
#endif

#if !defined(HILOS_NPTID) && !defined(HILOS_PADRE)
/* DosCreateThread; writes crear_<x> and tid_<x>; returns the TID or 0. */
static ULONG nuevo(const char *caso, char x, void *fn, ULONG arg, ULONG flags, ULONG cb)
{
    static char c1[] = "crear_x", c2[] = "tid_x";
    ULONG tid = 0;
    APIRET rc = DosCreateThread(&tid, (PFN)fn, arg, flags, cb);

    c1[6] = x;
    c2[4] = x;
    s0_dec(caso, c1, rc);
    s0_dec(caso, c2, tid);
    return rc == 0 ? tid : 0;
}
#endif

#if defined(HILOS_BASE) || defined(HILOS_NPFN)
/* DosWaitThread(DCWW_WAIT) on tid; writes espera_<x>. tid = 0 is skipped:
 * it would wait for any thread. */
static void esperar(const char *caso, char x, ULONG tid)
{
    static char c[] = "espera_x";
    ULONG t = tid;

    if (tid == 0)
        return;
    c[7] = x;
    s0_dec(caso, c, DosWaitThread(&t, DCWW_WAIT));
}
#endif

#ifdef HILOS_BASE

#define TRAMOS 16

/* A DosQueryMem scan of a range, region by region (as in TLM). */
typedef struct {
    ULONG n, tam;
    ULONG off[TRAMOS], cb[TRAMOS], flag[TRAMOS], rc[TRAMOS];
} ESCANEO;

static void escanear(ESCANEO *s, ULONG base, ULONG tam)
{
    ULONG off = 0;

    s->n = 0;
    s->tam = tam;
    while (off < tam && s->n < TRAMOS) {
        ULONG cb = tam - off, fl = 0;
        APIRET rc = DosQueryMem((void *)(base + off), &cb, &fl);

        s->off[s->n] = off;
        s->cb[s->n] = cb;
        s->flag[s->n] = fl;
        s->rc[s->n] = rc;
        s->n++;
        if (rc != 0 || cb == 0)
            break;
        off += cb;
    }
}

static const char HEX[] = "0123456789abcdef";

/* Field «t<i>_<sufijo>» of region i (one hexadecimal digit). */
static const char *campo_tramo(ULONG i, const char *sufijo)
{
    static char campo[16];
    ULONG k = 0;

    campo[0] = 't';
    campo[1] = HEX[i];
    campo[2] = '_';
    while (sufijo[k] != 0 && k < 12) {
        campo[3 + k] = sufijo[k];
        k++;
    }
    campo[3 + k] = 0;
    return campo;
}

static void escribir_escaneo(const char *caso, const ESCANEO *s)
{
    ULONG i;

    s0_hex(caso, "tam", s->tam);
    s0_dec(caso, "tramos", s->n);
    for (i = 0; i < s->n; i++) {
        s0_hex(caso, campo_tramo(i, "off"), s->off[i]);
        s0_hex(caso, campo_tramo(i, "cb"), s->cb[i]);
        s0_hex(caso, campo_tramo(i, "flag"), s->flag[i]);
        s0_dec(caso, campo_tramo(i, "apiret"), s->rc[i]);
    }
}

static ULONG tib2(ULONG i)
{
    ULONG p = s0_fs(0x0C);

    return p ? ((const ULONG *)p)[i] : 0;
}

/* --- entrada ---------------------------------------------------------------- */

void __syscall entrada_hilo(ULONG param);   /* hilent.asm */
const ULONG * __syscall hilo_regs(void);    /* hilent.asm */

static ULONG ent_ultid, ent_ulpri, ent_base, ent_limite;

/* Body of the thread of «entrada», reached by a jump from entrada_hilo. */
ULONG __syscall entrada_c(ULONG param)
{
    (void)param;
    ent_ultid = tib2(0);
    ent_ulpri = tib2(1);
    ent_base = s0_fs(0x04);
    ent_limite = s0_fs(0x08);
    return 0x99;
}

static void entrada(void)
{
    static const char *const gen[7] = { "eax", "ebx", "ecx", "edx", "esi", "edi", "ebp" };
    static const char *const seg[6] = { "cs", "ds", "es", "ss", "fs", "gs" };
    const ULONG *r;
    ULONG t, i;

    t = nuevo("entrada", 'e', entrada_hilo, 0x12345678u, FLAGS, 0x8000);
    esperar("entrada", 'e', t);
    r = hilo_regs();
    for (i = 0; i < 7; i++)
        s0_hex("entrada", gen[i], r[i]);
    s0_hex("entrada", "esp_tope", ent_limite - r[7]);
    s0_hex("entrada", "eflags", r[8]);
    for (i = 0; i < 6; i++)
        s0_hex4("entrada", seg[i], r[9 + i]);
    s0_hex("entrada", "pila0", r[15]);
    s0_hex("entrada", "pila4", r[16]);
    s0_hex4("entrada", "fpu_cw", r[17] & 0xFFFFu);
    s0_hex4("entrada", "fpu_sw", r[18] & 0xFFFFu);
    s0_dec("entrada", "ultid", ent_ultid);
    s0_dec("entrada", "ultid_es_tid", ent_ultid == t);
    s0_hex("entrada", "ulpri", ent_ulpri);
    s0_hex("entrada", "tam_pila", ent_limite - ent_base);
}

/* --- pila --------------------------------------------------------------------- */

static ESCANEO esc_pila;

static ULONG __syscall pila_hilo(ULONG k)
{
    ULONG base = s0_fs(0x04);

    escanear(&esc_pila, base, s0_fs(0x08) - base);
    return k;
}

static void pila(const char *caso, ULONG flags)
{
    ULONG t = nuevo(caso, 'p', pila_hilo, 0, flags, 0x10000);

    esperar(caso, 'p', t);
    escribir_escaneo(caso, &esc_pila);
}

/* --- pmin (Spec S10, R7; corrected on 1 November 2026) -------------------------------------- */

#define PMIN_MAX 0x01000000u   /* 16 MB: bound of the walk, far beyond any stack here */

static ESCANEO esc_pmin;
static ULONG pmin_tam;

/*
 * The stack object from tib_pstack, region by region, without a 64 KB
 * bound: until the first free region, the first page of another object or
 * the first query that fails (corrected on 2 November 2026: os2sel4 answers
 * 487 outside every object, D-237; that query is not a region of the stack).
 */
static ULONG __syscall pmin_hilo(ULONG k)
{
    ULONG base = s0_fs(0x04), off = 0;

    pmin_tam = s0_fs(0x08) - base;
    esc_pmin.tam = 0;
    while (off < PMIN_MAX && esc_pmin.n < TRAMOS) {
        ULONG cb = PMIN_MAX - off, fl = 0, i = esc_pmin.n;
        APIRET rc = DosQueryMem((void *)(base + off), &cb, &fl);

        if (rc != 0 || (fl & PAG_FREE) != 0 || (off > 0 && (fl & PAG_BASE) != 0))
            break;
        esc_pmin.off[i] = off;
        esc_pmin.cb[i] = cb;
        esc_pmin.flag[i] = fl;
        esc_pmin.rc[i] = rc;
        esc_pmin.n++;
        if (cb == 0)
            break;
        off += cb;
    }
    esc_pmin.tam = off;
    return k;
}

static void pmin(const char *caso, ULONG flags, ULONG cb)
{
    ULONG t, i, comprometidas = 0, guarda = 0;

    /* Every case starts empty: a failed creation leaves nothing of the previous one. */
    s0_llenar(&esc_pmin, 0, sizeof esc_pmin);
    pmin_tam = 0;
    s0_dec(caso, "pedido", cb);
    t = nuevo(caso, 'p', pmin_hilo, 0, flags, cb);
    if (t == 0)
        return;
    esperar(caso, 'p', t);
    s0_dec(caso, "tramos", esc_pmin.n);
    for (i = 0; i < esc_pmin.n; i++) {
        s0_hex(caso, campo_tramo(i, "off"), esc_pmin.off[i]);
        s0_hex(caso, campo_tramo(i, "cb"), esc_pmin.cb[i]);
        s0_hex(caso, campo_tramo(i, "flag"), esc_pmin.flag[i]);
        s0_dec(caso, campo_tramo(i, "apiret"), esc_pmin.rc[i]);
        if (esc_pmin.rc[i] != 0)
            continue;
        if ((esc_pmin.flag[i] & PAG_GUARD) != 0)
            guarda += esc_pmin.cb[i] / 0x1000u;
        else if ((esc_pmin.flag[i] & PAG_COMMIT) != 0)
            comprometidas += esc_pmin.cb[i] / 0x1000u;
    }
    s0_hex(caso, "tam_tib", pmin_tam);
    s0_dec(caso, "paginas_comprometidas", comprometidas);
    s0_dec(caso, "paginas_guarda", guarda);
    /* Limits of the object, from tib_pstack: its first page is the base, and where it ends. */
    s0_dec(caso, "objeto_base", esc_pmin.n > 0 && esc_pmin.rc[0] == 0 && (esc_pmin.flag[0] & PAG_BASE) != 0);
    s0_hex(caso, "objeto_fin", esc_pmin.tam);
}

/* --- espera_opcion (Spec S10, R8) ----------------------------------------------------- */

static void espera_opcion(void)
{
    ULONG t = nuevo("espera_opcion", 'x', dormido, 100, FLAGS, PILA), x = t;

    if (t == 0)
        return;
    s0_dec("espera_opcion", "apiret", DosWaitThread(&x, 2));
    s0_dec("espera_opcion", "ptid_igual", x == t);
    DosSleep(300);
}

/* --- resume --------------------------------------------------------------------- */

static volatile ULONG corrio;

static ULONG __syscall marca(ULONG k)
{
    corrio = 1;
    return k;
}

static void resume(void)
{
    ULONG s, v;

    s = nuevo("resume", 's', marca, 0, CREATE_SUSPENDED | STACK_COMMITTED, PILA);
    DosSleep(100);
    s0_dec("resume", "corrio_antes", corrio);
    if (s != 0) {
        s0_dec("resume", "suspendido", DosResumeThread(s));
        esperar("resume", 's', s);
        s0_dec("resume", "corrio", corrio);
        s0_dec("resume", "terminado", DosResumeThread(s));
    }
    salir[4] = 0;
    v = nuevo("resume", 'v', bloqueado, 4, FLAGS, PILA);
    if (v != 0)
        s0_dec("resume", "vivo", DosResumeThread(v));
    s0_dec("resume", "propio", DosResumeThread(1));
    salir[4] = 1;
    esperar("resume", 'v', v);
    s0_dec("resume", "inexistente", DosResumeThread(999));
}

/* --- waits ---------------------------------------------------------------------- */

static volatile ULONG objetivo, salir_w;
static volatile ULONG hecho[2], rcw[2], tidw[2];

static ULONG __syscall propio_hilo(ULONG k)
{
    ULONG t = 1;

    rcw[0] = DosWaitThread(&t, DCWW_NOWAIT);
    t = tib2(0);
    rcw[1] = DosWaitThread(&t, DCWW_NOWAIT);
    return k;
}

/* Waits for objetivo (0 = any thread), notes the result and stays until
 * salir_w. */
static ULONG __syscall esperador(ULONG k)
{
    ULONG t = objetivo;

    rcw[k] = DosWaitThread(&t, DCWW_WAIT);
    tidw[k] = t;
    hecho[k] = 1;
    while (!salir_w)
        DosSleep(1);
    return k;
}

/* Index (1 to n) of tid in ts, or 0. */
static ULONG cual(ULONG tid, const ULONG *ts, ULONG n)
{
    ULONG i;

    for (i = 0; i < n; i++)
        if (ts[i] != 0 && ts[i] == tid)
            return i + 1;
    return 0;
}

static void propio(void)
{
    ULONG t = 1, p;

    s0_dec("propio", "hilo1_nowait", DosWaitThread(&t, DCWW_NOWAIT));
    p = nuevo("propio", 'p', propio_hilo, 0, FLAGS, PILA);
    esperar("propio", 'p', p);
    s0_dec("propio", "hilo1_desde_otro", rcw[0]);
    s0_dec("propio", "si_mismo", rcw[1]);
}

static void cero_uno(void)
{
    ULONG x, t = 0;

    x = nuevo("cero_uno", 'x', dormido, 100, FLAGS, PILA);
    s0_dec("cero_uno", "apiret", DosWaitThread(&t, DCWW_WAIT));
    s0_dec("cero_uno", "es_x", x != 0 && t == x);
}

static void cero_esc(void)
{
    static char c1[] = "apiret_0", c2[] = "cual_0";
    ULONG x[3], t, i;

    x[0] = nuevo("cero_esc", '1', dormido, 100, FLAGS, PILA);
    x[1] = nuevo("cero_esc", '2', dormido, 200, FLAGS, PILA);
    x[2] = nuevo("cero_esc", '3', dormido, 300, FLAGS, PILA);
    for (i = 0; i < 3; i++) {
        t = 0;
        c1[7] = c2[5] = (char)('0' + i);
        s0_dec("cero_esc", c1, DosWaitThread(&t, DCWW_WAIT));
        s0_dec("cero_esc", c2, cual(t, x, 3));
    }
}

static ULONG sim[3];

static void cero_sim(void)
{
    ULONG t = 0;

    sim[0] = nuevo("cero_sim", '1', dormido, 100, FLAGS, PILA);
    sim[1] = nuevo("cero_sim", '2', dormido, 100, FLAGS, PILA);
    sim[2] = nuevo("cero_sim", '3', dormido, 100, FLAGS, PILA);
    s0_dec("cero_sim", "apiret_0", DosWaitThread(&t, DCWW_WAIT));
    s0_dec("cero_sim", "cual_0", cual(t, sim, 3));
    DosSleep(300);
    t = 0;
    s0_dec("cero_sim", "apiret_1", DosWaitThread(&t, DCWW_NOWAIT));
    s0_dec("cero_sim", "ptid_1", t);
}

/* Two esperador threads wait (for the TID of x if al_objetivo, else with
 * ptid = 0) while thread x (bloqueado, slot k) ends; then they are told to
 * end. Returns how many are still waiting. */
static ULONG dos_esperan(const char *caso, ULONG k, int al_objetivo)
{
    ULONG x, w[2], ts[3], i, quedan = 0;

    hecho[0] = hecho[1] = 0;
    rcw[0] = rcw[1] = tidw[0] = tidw[1] = 0;
    salir_w = 0;
    salir[k] = 0;
    x = nuevo(caso, 'x', bloqueado, k, FLAGS, PILA);
    objetivo = al_objetivo ? x : 0;
    w[0] = nuevo(caso, '1', esperador, 0, FLAGS, PILA);
    w[1] = nuevo(caso, '2', esperador, 1, FLAGS, PILA);
    ts[0] = x;
    ts[1] = w[0];
    ts[2] = w[1];
    DosSleep(100);
    salir[k] = 1;
    DosSleep(300);
    for (i = 0; i < 2; i++) {
        static char c1[] = "hecho_0", c2[] = "apiret_0", c3[] = "cual_0";

        c1[6] = c2[7] = c3[5] = (char)('1' + i);
        s0_dec(caso, c1, hecho[i]);
        s0_dec(caso, c2, rcw[i]);
        s0_dec(caso, c3, cual(tidw[i], ts, 3));
    }
    salir_w = 1;
    DosSleep(300);
    for (i = 0; i < 2; i++) {
        static char c1[] = "tras_hecho_0", c2[] = "tras_apiret_0", c3[] = "tras_cual_0";

        c1[11] = c2[12] = c3[10] = (char)('1' + i);
        s0_dec(caso, c1, hecho[i]);
        s0_dec(caso, c2, rcw[i]);
        s0_dec(caso, c3, cual(tidw[i], ts, 3));
        if (hecho[i])
            esperar(caso, (char)('1' + i), w[i]);
        else
            quedan++;
    }
    return quedan;
}

static void cero_solo(void)
{
    ULONG t = 0;

    s0_dec("cero_solo", "nowait", DosWaitThread(&t, DCWW_NOWAIT));
    s0_dec("cero_solo", "nowait_ptid", t);
    t = 0;
    s0_dec("cero_solo", "wait", DosWaitThread(&t, DCWW_WAIT));
    s0_dec("cero_solo", "wait_ptid", t);
}

static void secuencia(void)
{
    ULONG a, b, c, d, e;

    a = nuevo("secuencia", 'a', bloqueado, 0, FLAGS, PILA);
    b = nuevo("secuencia", 'b', bloqueado, 1, FLAGS, PILA);
    c = nuevo("secuencia", 'c', bloqueado, 2, FLAGS, PILA);
    salir[1] = 1;
    esperar("secuencia", 'b', b);
    d = nuevo("secuencia", 'd', bloqueado, 3, FLAGS, PILA);
    salir[0] = salir[2] = salir[3] = 1;
    esperar("secuencia", 'a', a);
    esperar("secuencia", 'c', c);
    esperar("secuencia", 'd', d);
    e = nuevo("secuencia", 'e', dormido, 0, FLAGS, PILA);
    esperar("secuencia", 'e', e);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG quedan;

    (void)e;
    s0_ini("HILOS");
    s0_hex("ulpri", "hilo1", tib2(1));
    secuencia();
    entrada();
    pila("pila_sparse", CREATE_READY | STACK_SPARSE);
    pila("pila_commit", CREATE_READY | STACK_COMMITTED);
    pmin("pmin_s0", CREATE_READY | STACK_SPARSE, 0);
    pmin("pmin_s1", CREATE_READY | STACK_SPARSE, 1);
    pmin("pmin_s4095", CREATE_READY | STACK_SPARSE, 0xFFF);
    pmin("pmin_s4", CREATE_READY | STACK_SPARSE, 0x1000);
    pmin("pmin_s4097", CREATE_READY | STACK_SPARSE, 0x1001);
    pmin("pmin_s8", CREATE_READY | STACK_SPARSE, 0x2000);
    pmin("pmin_c0", CREATE_READY | STACK_COMMITTED, 0);
    pmin("pmin_c1", CREATE_READY | STACK_COMMITTED, 1);
    pmin("pmin_c4095", CREATE_READY | STACK_COMMITTED, 0xFFF);
    pmin("pmin_c4", CREATE_READY | STACK_COMMITTED, 0x1000);
    pmin("pmin_c4097", CREATE_READY | STACK_COMMITTED, 0x1001);
    pmin("pmin_c8", CREATE_READY | STACK_COMMITTED, 0x2000);
    espera_opcion();
    resume();
    propio();
    cero_uno();
    cero_esc();
    cero_sim();
    quedan = dos_esperan("mismo_tid", 5, 1);
    quedan += dos_esperan("cero_esperan", 6, 0);
    s0_dec("cero_solo", "quedan", quedan);
    if (quedan == 0)
        cero_solo();
    return 0;
}

#elif defined(HILOS_UNO) || defined(HILOS_RETORNO)

/* Ends 300 ms after thread 1: DosExit(EXIT_THREAD, 55) or return 77. */
static ULONG __syscall tardio(ULONG codigo)
{
    DosSleep(300);
    s0_dec("uno", "hilo2_sigue", 1);
    if (codigo == 55)
        DosExit(EXIT_THREAD, codigo);
    return codigo;
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    (void)e;
    s0_ini("HILOS");
#ifdef HILOS_UNO
    nuevo("uno", 't', tardio, 55, FLAGS, PILA);
#else
    nuevo("uno", 't', tardio, 77, FLAGS, PILA);
#endif
    s0_dec("uno", "hilo1_sale", 1);
    DosExit(EXIT_THREAD, 33);
    return 0;
}

#elif defined(HILOS_NPTID)

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    EXCEPTIONREGISTRATIONRECORD reg;
    APIRET rc;

    (void)e;
    s0_ini("HILOS");
    s0_xcpt_caso("nulo_ptid");
    reg.prev_structure = 0;
    reg.ExceptionHandler = s0_xcpt_manejador;
    s0_dec("manejador", "apiret", DosSetExceptionHandler(&reg));
    rc = DosCreateThread(0, (PFN)dormido, 10, FLAGS, PILA);
    DosUnsetExceptionHandler(&reg);
    s0_dec("nulo_ptid", "apiret", rc);
    DosSleep(100);
    return 0;
}

#elif defined(HILOS_WPTID)

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    EXCEPTIONREGISTRATIONRECORD reg;
    void *pagina = 0;
    APIRET rc;

    (void)e;
    s0_ini("HILOS");
    nuevo("espera_ptid", 'x', dormido, 300, FLAGS, PILA);
    s0_dec("espera_ptid", "alloc", DosAllocMem(&pagina, 0x1000, PAG_READ | PAG_WRITE | PAG_COMMIT));
    s0_dec("espera_ptid", "free", DosFreeMem(pagina));
    s0_xcpt_caso("espera_ptid");
    reg.prev_structure = 0;
    reg.ExceptionHandler = s0_xcpt_manejador;
    s0_dec("manejador", "apiret", DosSetExceptionHandler(&reg));
    rc = DosWaitThread((ULONG *)pagina, DCWW_WAIT);
    DosUnsetExceptionHandler(&reg);
    s0_dec("espera_ptid", "apiret", rc);
    DosSleep(400);
    return 0;
}

#elif defined(HILOS_NPFN)

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG t;

    (void)e;
    s0_ini("HILOS");
    t = nuevo("nulo_pfn", 'n', 0, 0, FLAGS, PILA);
    DosSleep(300);
    s0_dec("nulo_pfn", "sigue", 1);
    esperar("nulo_pfn", 'n', t);
    return 0;
}

#else /* HILOS_PADRE */

static void hijo(const char *caso, const char *exe, const char *args)
{
    static char objeto[64];
    RESULTCODES res;
    APIRET rc;

    s0_llenar(objeto, 0, sizeof objeto);
    res.codeTerminate = res.codeResult = 0xEEEEEEEEu;
    rc = DosExecPgm(objeto, sizeof objeto, EXEC_SYNC, args, 0, &res, exe);
    s0_dec(caso, "apiret", rc);
    s0_hex(caso, "terminate", res.codeTerminate);
    s0_hex(caso, "result", res.codeResult);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    (void)e;
    s0_ini("HILOS");
    hijo("padre_uno", "HILOSU.EXE", "HILOSU.EXE\0");
    hijo("padre_retorno", "HILOSR.EXE", "HILOSR.EXE\0");
    hijo("padre_nulo_pfn", "HILOSF.EXE", "HILOSF.EXE\0");
    return 0;
}

#endif
