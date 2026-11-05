/*
 * DTEXE.EXE (Spec S13, R0): the child of DLLTERM.EXE, one process per case,
 * the case as its argument. It imports DTA (which imports DTC) and DTB.
 * Built with DT_EXE_CADENA it is DTFEXE.EXE (case 14), which imports DTF
 * (initialization returns 0; it imports DTA) and DTA, and never reaches
 * sonda() if the loader honours the failure.
 *
 * Case 17 divides by zero without handling it.
 *
 * The EXE writes its own events in the shared memory (DT_EXE records) and
 * ends in the way its case asks; the exit code is 40 + case.
 */

#include "dtcomun.h"

ULONG __syscall DtaFun(void);
#ifdef DT_EXE_CADENA
ULONG __syscall DtfFun(void);
#else
ULONG __syscall DtbFun(void);
#endif

/* Events of the DT_EXE records (x[0]). */
#define EV_INICIO 1u
#define EV_SALE 2u
#define EV_HILO 3u      /* a secondary thread starts; x[1] = what it does */
#define EV_ESPERA 4u    /* case 6: DosWaitThread returned; x[1] APIRET, x[2] tid, x[3] records */
#define EV_CREAR 5u     /* DosCreateThread; x[1] APIRET, x[2] tid */
#define EV_MUTEX 6u     /* DosCreateMutexSem; x[1] APIRET, x[2] hmtx */
#define EV_EXITLIST 7u  /* DosExitList(EXLST_ADD); x[1] APIRET */
#define EV_HANDLER 8u   /* DosSetExceptionHandler; x[1] APIRET */
#define EV_DUENO 9u     /* case 8: the secondary thread owns the mutex; x[1] APIRET */
#define EV_PEDIDO 10u   /* case 7: the request of the waiting thread returned; x[1] APIRET */
#define EV_DIVISION 11u /* case 17: the division by zero raised no exception; x[1] quotient */

static DT_MEM *mem;
static volatile ULONG dueno;
static volatile ULONG cero;

static DT_REG *evento(ULONG ev)
{
    DT_REG *r = dt_nuevo(mem, DT_EXE, 'E');

    if (r)
        r->x[0] = ev;
    return r;
}

static void evento1(ULONG ev, ULONG a)
{
    DT_REG *r = evento(ev);

    if (r)
        r->x[1] = a;
}

static void evento2(ULONG ev, ULONG a, ULONG b)
{
    DT_REG *r = evento(ev);

    if (r) {
        r->x[1] = a;
        r->x[2] = b;
    }
}

static void dormir_siempre(void)
{
    for (;;)
        DosSleep(1000);
}

static void __syscall t_exit_proceso(ULONG arg)
{
    evento1(EV_HILO, arg);
    DosExit(EXIT_PROCESS, DT_SALIDA(mem->caso));
}

static void __syscall t_dormir(ULONG arg)
{
    evento1(EV_HILO, arg);
    dormir_siempre();
}

static void __syscall t_exit_hilo(ULONG arg)
{
    evento1(EV_HILO, arg);
    DosExit(EXIT_THREAD, 0);
}

static void __syscall t_contar(ULONG arg)
{
    evento1(EV_HILO, arg);
    for (;;)
        mem->contador++;
}

static void __syscall t_mutex_espera(ULONG arg)
{
    APIRET rc;

    evento1(EV_HILO, arg);
    rc = DosRequestMutexSem(mem->hmtx, SEM_INDEFINITE_WAIT);
    evento1(EV_PEDIDO, rc);
    dormir_siempre();
}

static void __syscall t_mutex_dueno(ULONG arg)
{
    APIRET rc;

    evento1(EV_HILO, arg);
    rc = DosRequestMutexSem(mem->hmtx, SEM_INDEFINITE_WAIT);
    evento1(EV_DUENO, rc);
    dueno = 1;
    dormir_siempre();
}

static ULONG crear(void (__syscall *pfn)(ULONG), ULONG arg)
{
    ULONG tid = 0;
    APIRET rc = DosCreateThread(&tid, pfn, arg, CREATE_READY | STACK_COMMITTED, 16384);

    evento2(EV_CREAR, rc, tid);
    return tid;
}

static void mutex(ULONG propio)
{
    ULONG h = 0;
    APIRET rc = DosCreateMutexSem(0, &h, 0, propio);

    mem->hmtx = h;
    evento2(EV_MUTEX, rc, h);
}

static void __syscall salida(ULONG tc)
{
    DT_REG *r = dt_nuevo(mem, DT_XL, 'E');

    if (r) {
        r->esp = (ULONG)&tc - 4;
        r->x[0] = tc;
    }
    DosExitList(EXLST_EXIT, 0);
}

static ULONG atendidas;

/* Records every call (cases 12 and 13) and never handles the exception. */
static ULONG __syscall manejador(EXCEPTIONREPORTRECORD *x, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx, void *disp)
{
    DT_REG *r;

    (void)reg;
    (void)ctx;
    (void)disp;
    if (atendidas++ < 6) {
        r = dt_nuevo(mem, DT_XCPT, 'E');
        if (r) {
            r->x[0] = x->ExceptionNum;
            r->x[1] = x->fHandlerFlags;
            r->x[2] = x->ExceptionAddress;
        }
    }
    return 0; /* XCPT_CONTINUE_SEARCH */
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    EXCEPTIONREGISTRATIONRECORD reg;
    const char *v = s0_args(e->linea);
    ULONG caso = 0, tid, i;
    DT_REG *r;
    APIRET rc;

    if (DosGetNamedSharedMem((void **)&mem, DT_NOMBRE, PAG_READ | PAG_WRITE) != 0 || mem->magia != DT_MAGIA) {
        s0_ini("DLLTERM");
        s0_texto("hijo", "sin_memoria", v, 8);
        return 200;
    }
    while (*v >= '0' && *v <= '9')
        caso = caso * 10 + (ULONG)(*v++ - '0');
    r = evento(EV_INICIO);
    if (r) {
        r->esp = (ULONG)e;
        r->x[1] = caso;
        r->x[2] = DtaFun();
#ifdef DT_EXE_CADENA
        r->x[3] = DtfFun();
#else
        r->x[3] = DtbFun();
#endif
    }

    if (caso == DT_XCPT_RUTINA || caso == DT_XCPT_EXE || caso == DT_DIVISION) {
        reg.prev_structure = 0;
        reg.ExceptionHandler = manejador;
        evento1(EV_HANDLER, DosSetExceptionHandler(&reg));
    }

    switch (caso) {
    case DT_EXIT_UNO:
        evento(EV_SALE);
        DosExit(EXIT_PROCESS, DT_SALIDA(caso));
        break;
    case DT_EXIT_OTRO:
        crear(t_exit_proceso, 1);
        dormir_siempre();
        break;
    case DT_HILO1_THREAD:
        crear(t_dormir, 2);
        DosSleep(100);
        evento(EV_SALE);
        DosExit(EXIT_THREAD, DT_SALIDA(caso));
        break;
    case DT_THREAD_NO_ULTIMO:
        tid = crear(t_exit_hilo, 3);
        rc = DosWaitThread(&tid, DCWW_WAIT);
        r = evento(EV_ESPERA);
        if (r) {
            r->x[1] = rc;
            r->x[2] = tid;
            r->x[3] = mem->n;
        }
        break;
    case DT_VIVOS:
        mutex(1);
        crear(t_contar, 4);
        crear(t_dormir, 5);
        crear(t_mutex_espera, 6);
        DosSleep(200);
        evento1(EV_SALE, mem->contador);
        DosExit(EXIT_PROCESS, DT_SALIDA(caso));
        break;
    case DT_MUTEX_OTRO:
        mutex(0);
        crear(t_mutex_dueno, 7);
        for (i = 0; i < 500 && !dueno; i++)
            DosSleep(10);
        evento1(EV_SALE, dueno);
        DosExit(EXIT_PROCESS, DT_SALIDA(caso));
        break;
    case DT_MUTEX_PROPIO:
        mutex(1);
        evento(EV_SALE);
        DosExit(EXIT_PROCESS, DT_SALIDA(caso));
        break;
    case DT_XCPT_RUTINA:
        /* The handler is registered in this frame: the process ends here,
         * not after returning to inicio.asm. */
        evento(EV_SALE);
        DosExit(EXIT_PROCESS, DT_SALIDA(caso));
        break;
    case DT_XCPT_EXE:
        evento(EV_SALE);
        *(volatile ULONG *)0 = 1;
        break;
    case DT_DIVISION:
        /* XCPT_INTEGER_DIVIDE_BY_ZERO (0xC000009B), not handled: does
         * «result» take the low part of the code, as 5 after 0xC0000005? */
        evento(EV_SALE);
        i = 1u / cero;
        evento1(EV_DIVISION, i);
        break;
    case DT_EXITLIST:
        evento1(EV_EXITLIST, DosExitList(EXLST_ADD, salida));
        break;
    }
    evento(EV_SALE);
    return DT_SALIDA(caso);
}
