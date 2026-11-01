/*
 * ESPERAS.EXE: the bank of DosWaitThread of the S10W image (Spec S10, R8;
 * D-209; test/s10w/README.md), on the output library of S0. Thread 1 creates
 * 14 threads; once all exist, each one blocks in DosWaitThread(DCWW_WAIT):
 * the even ones for the TID of the next thread, the odd ones for any thread
 * (ptid = 0). No thread ends before R9, so no wait returns. Thread 1 waits
 * until every thread is about to wait, sleeps ESPERA ms so that every process
 * of the image reaches the same point, writes its lines and ends the process
 * with DosExit(EXIT_PROCESS, 0): the OS/2 server drops the 14 tokens.
 *   esperas creados   threads created (14)
 *   esperas listos    threads about to wait (14)
 *   esperas volvieron waits that returned before the end (0)
 */

#include "s0.h"

#define HILOS 14u
#define PILA 0x4000u
#define FLAGS (CREATE_READY | STACK_COMMITTED)
#define ESPERA 3000u   /* ms: every process of the image has its threads blocked */
#define PASOS 300u     /* waits of 10 ms: 3 s at most */

typedef void (__syscall *PFN)(ULONG);

static volatile ULONG listo[HILOS], volvio[HILOS], todos;
static ULONG tids[HILOS];

static ULONG __syscall esperador(ULONG k)
{
    ULONG t;

    while (!todos)
        DosSleep(1);
    t = k % 2 == 0 ? tids[(k + 1) % HILOS] : 0;
    listo[k] = 1;
    DosWaitThread(&t, DCWW_WAIT);
    volvio[k] = 1;
    return k;
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG k, i, creados = 0, listos = 0, volvieron = 0;

    (void)e;
    s0_ini("ESPERAS");
    for (k = 0; k < HILOS; k++)
        creados += DosCreateThread(&tids[k], (PFN)esperador, k, FLAGS, PILA) == 0;
    todos = 1;
    for (k = 0; k < HILOS; k++) {
        for (i = 0; i < PASOS && !listo[k]; i++)
            DosSleep(10);
        listos += listo[k] != 0;
    }
    DosSleep(ESPERA);
    for (k = 0; k < HILOS; k++)
        volvieron += volvio[k] != 0;
    s0_dec("esperas", "creados", creados);
    s0_dec("esperas", "listos", listos);
    s0_dec("esperas", "volvieron", volvieron);
    return 0;
}
