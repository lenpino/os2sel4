/*
 * HILOSB.EXE: threads of the S10 image in B (Spec S10, R7; D-208; case 4 of
 * test/s10/README.md), on the output library of S0. No secondary thread ends
 * or returns from pfn (DosExit(EXIT_THREAD) and the reuse of slots are R9):
 * every thread stays alive, waiting with DosSleep, until thread 1 ends the
 * process. Only thread 1 writes. scripts/s10_comprobar.py checks the lines.
 *   entrada     a thread whose first instruction is hilosbe.asm: EAX to EDI,
 *               EBP, ESP (as the distance to tib_pstacklimit), EFLAGS, the
 *               segment registers, [ESP+4] (the parameter, 0x12345678), the
 *               FPU control and status words, tib2_ultid, tib2_ulpri and the
 *               size of its stack (0x8000)
 *   suspendido  a thread created with CREATE_SUSPENDED: whether it ran
 *               before DosResumeThread, DosResumeThread on it (0), whether
 *               it ran after, DosResumeThread on it again, on the thread of
 *               «entrada», on thread 1 (90 each), on TID 999 and on a TID
 *               without a thread (309 each)
 *   hilos       twelve more threads: 14 secondary threads alive, TIDs 2 to
 *               15 in order; cbStack = 0 gives 87; the 16th thread gives 164
 *   tlm         the thread-local DWORD at the same address in every thread:
 *               zero when each thread starts, each one keeps its own value
 *   usados      frames in use of memory (DosQuerySysInfo 17 - 19, in pages)
 *               before and after the twelve threads of «hilos», all with
 *               cbStack = 0x4000
 *   espera      (Spec S10, R8; D-209) DosWaitThread that does not block:
 *               with thread 1 alone, ptid = 0 (DCWW_WAIT and DCWW_NOWAIT),
 *               on itself and on TID 999 give 309; from the thread of
 *               «entrada», while it is the only other thread, ptid = 0, on
 *               itself and on thread 1 give 309; later, from thread 1,
 *               DCWW_NOWAIT on a live thread and with ptid = 0 give 294 and
 *               *ptid keeps its value
 * Variant HILOSBN.EXE (-DHILOSB_NPTID): DosCreateThread with ptid = NULL,
 * which raises the exception before the thread is created (D-208, own
 * decision of os2sel4); the process ends with motivo=excepcion.
 * Variant HILOSBW.EXE (-DHILOSB_WPTID): DosWaitThread(DCWW_WAIT) with a ptid
 * that is not NULL but invalid (a page freed with DosFreeMem), while another
 * thread lives, as HILOSW.EXE of HILOS: the exception, with no APIRET
 * (precision of D-209 of 2 November 2026); the process ends with
 * motivo=excepcion.
 */

#include "s0.h"

#define PILA 0x4000u
#define FLAGS (CREATE_READY | STACK_COMMITTED)
#define VIVOS 12u            /* threads of «hilos»: TIDs 4 to 15 */
#define PASOS 300u           /* waits of 10 ms: 3 s at most */

typedef void (__syscall *PFN)(ULONG);

/* Never set: the threads wait on it until the process ends. */
static volatile ULONG nunca;

#if defined(HILOSB_NPTID) || defined(HILOSB_WPTID)

static ULONG __syscall dormido(ULONG k)
{
    while (!nunca)
        DosSleep(10);
    return k;
}

#ifdef HILOSB_NPTID

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    (void)e;
    s0_ini("HILOSBN");
    s0_dec("nulo_ptid", "antes", 1);
    s0_dec("nulo_ptid", "apiret", DosCreateThread(0, (PFN)dormido, 0, FLAGS, PILA));
    return 0;
}

#else

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG t = 0;
    void *pagina = 0;

    (void)e;
    s0_ini("HILOSBW");
    s0_dec("espera_ptid", "crear", DosCreateThread(&t, (PFN)dormido, 0, FLAGS, PILA));
    s0_dec("espera_ptid", "alloc", DosAllocMem(&pagina, 0x1000, PAG_READ | PAG_WRITE | PAG_COMMIT));
    s0_dec("espera_ptid", "free", DosFreeMem(pagina));
    s0_dec("espera_ptid", "apiret", DosWaitThread((ULONG *)pagina, DCWW_WAIT));
    return 0;
}

#endif

#else

static volatile ULONG listo[16], hecho[16], inicial[16], visto[16], seguir, corrio;
static ULONG *tlm;

/* Waits with DosSleep(10) until *f; returns 1, or 0 after PASOS waits. */
static ULONG esperar(volatile ULONG *f)
{
    ULONG i;

    for (i = 0; i < PASOS && !*f; i++)
        DosSleep(10);
    return *f != 0;
}

static ULONG tib2(ULONG i)
{
    ULONG p = s0_fs(0x0C);

    return p ? ((const ULONG *)p)[i] : 0;
}

/* Frames in use of memory, in pages (QSV_TOTPHYSMEM - QSV_TOTAVAILMEM). */
static ULONG usados(void)
{
    ULONG q[3] = { 0, 0, 0 };

    DosQuerySysInfo(17, 19, q, sizeof q);
    return (q[0] - q[2]) / 0x1000u;
}

/* DosCreateThread; writes crear_<x> and tid_<x>; returns the TID or 0. */
static ULONG nuevo(const char *caso, const char *x, void *fn, ULONG arg, ULONG flags, ULONG cb)
{
    static char c1[] = "crear_xx", c2[] = "tid_xx";
    ULONG tid = 0;
    APIRET rc = DosCreateThread(&tid, (PFN)fn, arg, flags, cb);

    c1[6] = c2[4] = x[0];
    c1[7] = c2[5] = x[1];
    s0_dec(caso, c1, rc);
    s0_dec(caso, c2, tid);
    return rc == 0 ? tid : 0;
}

/* --- entrada -------------------------------------------------------------------------- */

void __syscall hb_entrada(ULONG param);    /* hilosbe.asm */
const ULONG * __syscall hb_regs(void);     /* hilosbe.asm */

static volatile ULONG ent_ultid, ent_ulpri, ent_base, ent_limite, ent_listo;
static volatile ULONG esp_cero, esp_cero_t, esp_propio, esp_uno;   /* DosWaitThread from that thread */

/* Body of the thread of «entrada», reached by a jump from hb_entrada; it never returns. */
ULONG __syscall hb_cuerpo(ULONG param)
{
    ULONG t = 0;

    (void)param;
    esp_cero = DosWaitThread(&t, DCWW_WAIT);   /* only thread 1 besides itself: 309 at once */
    esp_cero_t = t;
    t = tib2(0);
    esp_propio = DosWaitThread(&t, DCWW_WAIT);
    t = 1;
    esp_uno = DosWaitThread(&t, DCWW_WAIT);
    ent_ultid = tib2(0);
    ent_ulpri = tib2(1);
    ent_base = s0_fs(0x04);
    ent_limite = s0_fs(0x08);
    ent_listo = 1;
    while (!nunca)
        DosSleep(10);
    return 0;
}

static ULONG entrada(void)
{
    static const char *const gen[7] = { "eax", "ebx", "ecx", "edx", "esi", "edi", "ebp" };
    static const char *const seg[6] = { "cs", "ds", "es", "ss", "fs", "gs" };
    const ULONG *r;
    ULONG t, i;

    t = nuevo("entrada", "e_", hb_entrada, 0x12345678u, FLAGS, 0x8000);
    s0_dec("entrada", "listo", esperar(&ent_listo));
    r = hb_regs();
    for (i = 0; i < 7; i++)
        s0_hex("entrada", gen[i], r[i]);
    s0_hex("entrada", "esp_tope", ent_limite - r[7]);
    s0_hex("entrada", "eflags", r[8]);
    for (i = 0; i < 6; i++)
        s0_hex4("entrada", seg[i], r[9 + i]);
    s0_hex("entrada", "pila4", r[16]);
    s0_hex4("entrada", "fpu_cw", r[17] & 0xFFFFu);
    s0_hex4("entrada", "fpu_sw", r[18] & 0xFFFFu);
    s0_dec("entrada", "ultid", ent_ultid);
    s0_dec("entrada", "ultid_es_tid", ent_ultid == t);
    s0_hex("entrada", "ulpri", ent_ulpri);
    s0_hex("entrada", "tam_pila", ent_limite - ent_base);
    s0_dec("espera", "hilo_cero", esp_cero);
    s0_dec("espera", "hilo_cero_ptid", esp_cero_t);
    s0_dec("espera", "hilo_propio", esp_propio);
    s0_dec("espera", "hilo_uno", esp_uno);
    return t;
}

/* --- espera (R8) ------------------------------------------------------------------------ */

static void espera_sola(void)
{
    ULONG t = 0;

    s0_dec("espera", "solo_cero", DosWaitThread(&t, DCWW_WAIT));
    s0_dec("espera", "solo_cero_ptid", t);
    t = 0;
    s0_dec("espera", "solo_cero_nowait", DosWaitThread(&t, DCWW_NOWAIT));
    t = 1;
    s0_dec("espera", "solo_propio", DosWaitThread(&t, DCWW_WAIT));
    t = 999;
    s0_dec("espera", "solo_inexistente", DosWaitThread(&t, DCWW_WAIT));
    s0_dec("espera", "solo_inexistente_ptid", t);
}

/* From thread 1, with live threads: DCWW_NOWAIT gives 294 and *ptid keeps its value. */
static void espera_vivos(ULONG e)
{
    ULONG t = e;

    s0_dec("espera", "vivo_nowait", DosWaitThread(&t, DCWW_NOWAIT));
    s0_dec("espera", "vivo_nowait_ptid_igual", t == e);
    t = 0;
    s0_dec("espera", "cero_nowait", DosWaitThread(&t, DCWW_NOWAIT));
    s0_dec("espera", "cero_nowait_ptid", t);
}

/* --- suspendido ------------------------------------------------------------------------- */

static ULONG __syscall marca(ULONG k)
{
    corrio = 1;
    while (!nunca)
        DosSleep(10);
    return k;
}

static void suspendido(ULONG e)
{
    ULONG s = nuevo("suspendido", "s_", marca, 0, CREATE_SUSPENDED | STACK_COMMITTED, PILA);

    DosSleep(100);
    s0_dec("suspendido", "corrio_antes", corrio);
    s0_dec("suspendido", "reanudar", DosResumeThread(s));
    s0_dec("suspendido", "corrio", esperar(&corrio));
    s0_dec("suspendido", "otra_vez", DosResumeThread(s));
    s0_dec("suspendido", "vivo", DosResumeThread(e));
    s0_dec("suspendido", "propio", DosResumeThread(1));
    s0_dec("suspendido", "inexistente", DosResumeThread(999));
    s0_dec("suspendido", "sin_hilo", DosResumeThread(15));
}

/* --- hilos, tlm and usados ----------------------------------------------------------- */

/* Thread k of «hilos»: its thread-local DWORD, zero at the start, then its own value. */
static ULONG __syscall vivo(ULONG k)
{
    inicial[k] = *tlm;
    *tlm = 0xA5000000u | k;
    listo[k] = 1;
    while (!seguir)
        DosSleep(10);
    visto[k] = *tlm;
    hecho[k] = 1;
    while (!nunca)
        DosSleep(10);
    return k;
}

static void hilos(void)
{
    static char x[3] = "00";
    ULONG k, t, u0, ok_tid = 1, ok_listo = 1, ok_hecho = 1, ok_inicial = 1, ok_visto = 1;

    /*
     * cbStack = 0 gives 87 (precision of D-208 of 1 November 2026, as in
     * ArcaOS), here with free slots: with 15 threads alive the limit (164)
     * comes first, and ArcaOS was not observed in that case.
     */
    s0_dec("hilos", "crear_pila_0", DosCreateThread(&t, (PFN)vivo, 0, FLAGS, 0));
    u0 = usados();
    for (k = 4; k < 4 + VIVOS; k++) {
        x[0] = (char)('0' + k / 10);
        x[1] = (char)('0' + k % 10);
        t = nuevo("hilos", x, vivo, k, FLAGS, PILA);
        ok_tid &= t == k;
        ok_listo &= esperar(&listo[k]);
    }
    s0_dec("usados", "antes", u0);
    s0_dec("usados", "despues", usados());
    s0_dec("usados", "por_hilo", (usados() - u0) / VIVOS);
    s0_dec("usados", "resto", (usados() - u0) % VIVOS);
    s0_dec("hilos", "tids_en_orden", ok_tid);
    s0_dec("hilos", "listos", ok_listo);
    t = 0x77777777u;
    s0_dec("hilos", "crear_16", DosCreateThread(&t, (PFN)vivo, 0, FLAGS, PILA));
    s0_hex("hilos", "tid_16", t);
    seguir = 1;
    for (k = 4; k < 4 + VIVOS; k++) {
        ok_hecho &= esperar(&hecho[k]);
        ok_inicial &= inicial[k] == 0;
        ok_visto &= visto[k] == (0xA5000000u | k);
    }
    s0_dec("tlm", "hechos", ok_hecho);
    s0_dec("tlm", "en_cero", ok_inicial);
    s0_dec("tlm", "propios", ok_visto);
    s0_hex("tlm", "hilo1", *tlm);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG t;

    (void)e;
    s0_ini("HILOSB");
    s0_dec("tlm", "alloc", DosAllocThreadLocalMemory(1, &tlm));
    s0_hex("tlm", "dir", (ULONG)tlm);
    *tlm = 0x11111111u;
    espera_sola();
    t = entrada();
    suspendido(t);
    espera_vivos(t);
    hilos();
    return 0;
}

#endif
