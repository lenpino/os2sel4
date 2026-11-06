/*
 * Programs of the S13 image (Spec S13, R3; test/s13/README.md), built from
 * this file with one S13_<CASE> each. They import S13A (which imports S13C)
 * and S13B; S13CAD imports S13F (whose initialization returns 0) and S13A.
 *   S13UNO   EXIT_PROCESS from thread 1, no other thread (code 41)
 *   S13OTRO  EXIT_PROCESS from thread 2 while thread 1 sleeps (code 42)
 *   S13HIL1  EXIT_THREAD of thread 1 while thread 2 sleeps (code 43, D-210)
 *   S13MTX   thread 2 owns a mutex and thread 3 is CREATE_SUSPENDED when
 *            thread 1 calls EXIT_PROCESS; the routine of S13A uses the mutex
 *            and the two threads (code 44)
 *   S13XCP   the routine of S13A writes to address 0 (code 45)
 *   S13CAD   the initialization of S13F fails: sonda() never runs
 */

#include "s13sal.h"

void __syscall S13Poner(ULONG caso, ULONG hmtx, ULONG t2, ULONG t3);
#ifdef S13_CAD
ULONG __syscall S13FFun(void);
#else
ULONG __syscall S13BFun(void);
#endif

#if defined(S13_OTRO) || defined(S13_HIL1) || defined(S13_MTX)
#define S13_HILOS
#endif

#ifdef S13_MTX
static ULONG hmtx;
static volatile ULONG es_dueno;

static void __syscall t_dueno(ULONG arg);
#endif

#ifdef S13_HILOS
/*
 * A long deadline (one hour, D-252, 4): the threads that phase 1 stops while
 * they sleep must not see their deadline expire between task.stop_thread and
 * time.drop, so the absence of the warning of the kernel is not intermittent.
 */
static void dormir(void)
{
    for (;;)
        DosSleep(3600000u);
}

static ULONG crear(void (__syscall *pfn)(ULONG), ULONG flag)
{
    ULONG tid = 0;
    APIRET rc = DosCreateThread(&tid, pfn, 0, flag | STACK_COMMITTED, 16384);

    s13_dec("hilo", "apiret", rc);
    return tid;
}
#endif

#if defined(S13_HIL1) || defined(S13_MTX)
static void __syscall t_dormir(ULONG arg)
{
    (void)arg;
    dormir();
}
#endif

#ifdef S13_OTRO
static void __syscall t_salir(ULONG arg)
{
    (void)arg;
    DosSleep(50);
    DosExit(EXIT_PROCESS, 42);
}
#endif

#ifdef S13_MTX
static void __syscall t_dueno(ULONG arg)
{
    (void)arg;
    if (DosRequestMutexSem(hmtx, SEM_INDEFINITE_WAIT) == 0)
        es_dueno = 1;
    dormir();
}
#endif

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    (void)e;
    s13_nombre("S13X");
#if defined(S13_CAD)
    s13_dec("cad", "inesperado", S13FFun());
    return 46;
#else
    S13BFun();
#if defined(S13_UNO)
    S13Poner(1, 0, 0, 0);
    DosExit(EXIT_PROCESS, 41);
#elif defined(S13_OTRO)
    S13Poner(2, 0, 0, 0);
    crear(t_salir, CREATE_READY);
    dormir();
#elif defined(S13_HIL1)
    S13Poner(3, 0, 0, 0);
    crear(t_dormir, CREATE_READY);
    DosSleep(50);
    DosExit(EXIT_THREAD, 43);
#elif defined(S13_MTX)
    {
        ULONG t2, t3, i;

        s13_dec("mutex", "crear", DosCreateMutexSem(0, &hmtx, 0, 0));
        t2 = crear(t_dueno, CREATE_READY);
        t3 = crear(t_dormir, CREATE_SUSPENDED);
        for (i = 0; i < 100 && !es_dueno; i++)
            DosSleep(10);
        s13_dec("mutex", "dueno", es_dueno);
        S13Poner(4, hmtx, t2, t3);
        DosExit(EXIT_PROCESS, 44);
    }
#elif defined(S13_XCP)
    S13Poner(5, 0, 0, 0);
#else
#error "S13_UNO, S13_OTRO, S13_HIL1, S13_MTX, S13_XCP or S13_CAD is required"
#endif
    return 45;   /* S13XCP returns from its entry: DosExit(EXIT_PROCESS, 45) of D-37 */
#endif
}
