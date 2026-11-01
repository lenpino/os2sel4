/*
 * REUSO.EXE: the end of a thread and the reuse of its slot in the S10 image
 * (Spec S10, R9; D-208 and D-210; case 6 of test/s10/README.md), on the
 * output library of S0. Only thread 1 writes.
 *   despues_exit  a thread calls DosExit(EXIT_THREAD) and then, on a test
 *                 path, the API: DosWaitThread on it gives 0 with its TID,
 *                 the code after DosExit never runs, and a new thread gets
 *                 the same TID and the same slot and runs (the monitor
 *                 requires its epoch slot at 0 when it starts)
 *   ciclos        100 threads, one after the other, on the same slot: each
 *                 one checks its entry state (EAX to EDI and EBP in 0,
 *                 EFLAGS = 0x202, FPU control word 0x037F), its thread-local
 *                 DWORD in 0 and a DosSleep(1), then dirties the FPU control
 *                 word and its thread-local DWORD and returns from pfn;
 *                 thread 1 waits for each one (one reply per thread) and
 *                 reads the frames in use of memory (DosQuerySysInfo 17 -
 *                 19), which must be the same from the first cycle
 *   espera_reuso  a thread W waits for thread T; T ends and W gets 0 with
 *                 the TID of T once; a new thread T2 gets the TID of T;
 *                 DosWaitThread(DCWW_NOWAIT) on that TID gives 294 (T2 is
 *                 alive); W waits again for that TID and only returns when
 *                 T2 ends, after T2 set a flag
 */

#include "s0.h"

#define FLAGS (CREATE_READY | STACK_COMMITTED)
#define PILA 0x4000u
#define CICLOS 100u
#define PASOS 300u   /* waits of 10 ms: 3 s at most */

typedef void (__syscall *PFN)(ULONG);

static ULONG *tlm;

/* Waits with DosSleep(10) until *f == v; returns 1, or 0 after PASOS waits. */
static ULONG esperar(volatile ULONG *f, ULONG v)
{
    ULONG i;

    for (i = 0; i < PASOS && *f != v; i++)
        DosSleep(10);
    return *f == v;
}

/* Frames in use of memory, in pages (QSV_TOTPHYSMEM - QSV_TOTAVAILMEM). */
static ULONG usados(void)
{
    ULONG q[3] = { 0, 0, 0 };

    DosQuerySysInfo(17, 19, q, sizeof q);
    return (q[0] - q[2]) / 0x1000u;
}

/* --- despues_exit ------------------------------------------------------------------------ */

static volatile ULONG despues, corrio;

static ULONG __syscall sale(ULONG k)
{
    DosExit(EXIT_THREAD, 5);
    /* Test path: never runs, the monitor does not return to the guest after DosExit. */
    despues = 1;
    DosSleep(1);
    despues = 2;
    return k;
}

static ULONG __syscall marca(ULONG k)
{
    corrio = 1;
    return k;
}

static void despues_exit(void)
{
    ULONG t = 0, t2 = 0, w;

    s0_dec("despues_exit", "crear", DosCreateThread(&t, (PFN)sale, 0, FLAGS, PILA));
    w = t;
    s0_dec("despues_exit", "espera", DosWaitThread(&w, DCWW_WAIT));
    s0_dec("despues_exit", "espera_tid", w == t);
    DosSleep(100);
    s0_dec("despues_exit", "despues", despues);
    s0_dec("despues_exit", "crear_nuevo", DosCreateThread(&t2, (PFN)marca, 0, FLAGS, PILA));
    s0_dec("despues_exit", "mismo_tid", t2 == t);
    w = t2;
    s0_dec("despues_exit", "espera_nuevo", DosWaitThread(&w, DCWW_WAIT));
    s0_dec("despues_exit", "corrio", corrio);
}

/* --- ciclos ------------------------------------------------------------------------------- */

void __syscall re_entrada(ULONG param);   /* reusoe.asm */
const ULONG * __syscall re_regs(void);    /* reusoe.asm */
void __syscall re_ensuciar(void);         /* reusoe.asm */

static volatile ULONG buenos;

/* Body of each cycle, reached by a jump from re_entrada; it returns to the exit point of DOSCALLS. */
ULONG __syscall re_cuerpo(ULONG k)
{
    const ULONG *r = re_regs();
    ULONG i, ok = r[7] == 0x202u && (r[8] & 0xFFFFu) == 0x037Fu && *tlm == 0;

    for (i = 0; i < 7; i++)
        ok &= r[i] == 0;
    ok &= DosSleep(1) == 0;
    buenos += ok;
    *tlm = 0xDEAD0000u | k;
    re_ensuciar();
    return k;
}

static void ciclos(void)
{
    ULONG i, t, w, t0 = 0, u0 = 0, crear = 0, mismo_tid = 1, esperas = 0, constante = 1;

    for (i = 0; i < CICLOS; i++) {
        t = 0;
        crear += DosCreateThread(&t, (PFN)re_entrada, i, FLAGS, PILA) == 0;
        if (i == 0)
            t0 = t;
        mismo_tid &= t == t0;
        w = t;
        esperas += DosWaitThread(&w, DCWW_WAIT) == 0 && w == t;
        if (i == 0)
            u0 = usados();
        constante &= usados() == u0;
    }
    s0_dec("ciclos", "crear", crear);
    s0_dec("ciclos", "mismo_tid", mismo_tid);
    s0_dec("ciclos", "esperas", esperas);
    s0_dec("ciclos", "entrada_ok", buenos);
    s0_dec("ciclos", "usados_constante", constante);
}

/* --- espera_reuso -------------------------------------------------------------------------- */

static volatile ULONG objetivo, fase, rc1, tid1, rc2, tid2, bandera, bandera_vista;

static ULONG __syscall esperador(ULONG k)
{
    ULONG x = objetivo;

    rc1 = DosWaitThread(&x, DCWW_WAIT);
    tid1 = x;
    fase = 1;
    while (fase != 2)
        DosSleep(1);
    x = objetivo;
    rc2 = DosWaitThread(&x, DCWW_WAIT);
    tid2 = x;
    bandera_vista = bandera;
    fase = 3;
    DosSleep(200);   /* alive while thread 1 starts waiting for it */
    return k;
}

static ULONG __syscall breve(ULONG ms)
{
    DosSleep(ms);
    return 0;
}

static ULONG __syscall tardio(ULONG ms)
{
    DosSleep(ms);
    bandera = 1;
    return 0;
}

static void espera_reuso(void)
{
    ULONG t = 0, t2 = 0, w = 0, x;

    s0_dec("espera_reuso", "crear_t", DosCreateThread(&t, (PFN)breve, 100, FLAGS, PILA));
    objetivo = t;
    s0_dec("espera_reuso", "crear_w", DosCreateThread(&w, (PFN)esperador, 0, FLAGS, PILA));
    s0_dec("espera_reuso", "primera", esperar(&fase, 1));
    s0_dec("espera_reuso", "primera_apiret", rc1);
    s0_dec("espera_reuso", "primera_tid", tid1 == t);
    s0_dec("espera_reuso", "crear_t2", DosCreateThread(&t2, (PFN)tardio, 200, FLAGS, PILA));
    s0_dec("espera_reuso", "mismo_tid", t2 == t);
    x = t2;
    s0_dec("espera_reuso", "nuevo_nowait", DosWaitThread(&x, DCWW_NOWAIT));
    fase = 2;
    s0_dec("espera_reuso", "segunda", esperar(&fase, 3));
    s0_dec("espera_reuso", "segunda_apiret", rc2);
    s0_dec("espera_reuso", "segunda_tid", tid2 == t2);
    s0_dec("espera_reuso", "bandera_vista", bandera_vista);
    x = w;
    s0_dec("espera_reuso", "espera_w", DosWaitThread(&x, DCWW_WAIT));
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    (void)e;
    s0_ini("REUSO");
    s0_dec("tlm", "alloc", DosAllocThreadLocalMemory(1, &tlm));
    despues_exit();
    ciclos();
    espera_reuso();
    return 0;
}
