/*
 * DLLs of the S13 image (Spec S13, R3; test/s13/README.md): S13A, S13B, S13C
 * and S13F, built from this file with S13_LETRA (the letter, as a number).
 * S13A imports S13C; S13F imports S13A and its initialization returns 0.
 * The entry routine is the one of DLLTERM (test/s0/dllterm/dtent.asm), which
 * saves the registers and EFLAGS as the loader left them and calls
 * DtEntrada.
 *
 * Initialization: writes «S0 S13<L>.init tid=<n>» (S13C is in every program,
 * so its line splits COM1 by program). Termination: writes the context it
 * got (tid, distance from the top of the stack, EFLAGS, EAX and the OR of
 * the other registers) and, only S13A, the action of the case that the EXE
 * gave it with S13Poner: the mutex of a stopped thread, DosWaitThread and
 * DosResumeThread on stopped threads (case 4), or a write to address 0 (case
 * 5). Everything goes out with DosWrite, which works inside a termination
 * routine (DLLTERM, case 10).
 */

#include "s13sal.h"

#ifndef S13_LETRA
#error "S13_LETRA is required"
#endif

/* Block that dtent.asm builds on the stack. */
typedef struct {
    ULONG fs, eax, ebx, ecx, edx, esi, edi, ebp, efl;
    ULONG ret, hmod, flag;
} S13_ENTRADA;

static const char nombre[] = { 'S', '1', '3', S13_LETRA, 0 };

/* TIB (D-151): +8 tib_pstacklimit, +0x0C tib_ptib2; TIB2 +0 tib2_ultid. */
#define TIB_PSTACKLIMIT 0x08u
#define TIB_PTIB2 0x0Cu

#if S13_LETRA == 'A'
ULONG __syscall S13CFun(void);

ULONG __syscall S13AFun(void)
{
    return S13CFun() + 1;
}

static ULONG caso, hmtx, t_dueno, t_suspendido;

/* The case of the EXE, before it ends (case 4: the mutex and the two stopped threads). */
void __syscall S13Poner(ULONG c, ULONG h, ULONG t2, ULONG t3)
{
    caso = c;
    hmtx = h;
    t_dueno = t2;
    t_suspendido = t3;
}

/* Case 4 (D-250, 5; Spec S13, R2 and R3): from a routine, with the other threads stopped. */
static void detenidos(void)
{
    ULONG pid = 0xEEEEEEEEu, tid = 0xEEEEEEEEu, cnt = 0xEEEEEEEEu, t;

    s13_dec("mutex", "pedir", DosRequestMutexSem(hmtx, SEM_IMMEDIATE_RETURN));
    s13_dec("mutex", "query", DosQueryMutexSem(hmtx, &pid, &tid, &cnt));
    s13_dec("mutex", "pid_no_cero", pid != 0 && pid != 0xEEEEEEEEu);
    s13_dec("mutex", "tid", tid);
    s13_dec("mutex", "cuenta", cnt);
    s13_dec("mutex", "liberar1", DosReleaseMutexSem(hmtx));
    s13_dec("mutex", "liberar2", DosReleaseMutexSem(hmtx));
    s13_dec("mutex", "liberar3", DosReleaseMutexSem(hmtx));
    t = t_dueno;
    s13_dec("espera", "tid", DosWaitThread(&t, DCWW_WAIT));
    s13_dec("espera", "tid_sin_cambio", t == t_dueno);
    t = 0;
    s13_dec("espera", "cualquiera", DosWaitThread(&t, DCWW_WAIT));
    t = t_suspendido;
    s13_dec("espera", "nowait", DosWaitThread(&t, DCWW_NOWAIT));
    s13_dec("reanudar", "dueno", DosResumeThread(t_dueno));
    s13_dec("reanudar", "suspendido", DosResumeThread(t_suspendido));
}
#elif S13_LETRA == 'F'
ULONG __syscall S13AFun(void);

ULONG __syscall S13FFun(void)
{
    return S13AFun() + 1;
}
#elif S13_LETRA == 'B'
ULONG __syscall S13BFun(void)
{
    return 2;
}
#else
ULONG __syscall S13CFun(void)
{
    return 3;
}
#endif

ULONG __syscall DtEntrada(S13_ENTRADA *e)
{
    ULONG tid = *(ULONG *)s0_fs(TIB_PTIB2);

    s13_nombre(nombre);
    if (e->flag == 0) {
        s13_dec("init", "tid", tid);
#if S13_LETRA == 'F'
        return 0;   /* the failure in chain of D-250 (7) */
#else
        return 1;
#endif
    }
    s13_dec("term", "tid", tid);
    s13_dec("term", "a8", e->flag);
    s13_dec("term", "esp_tope", s0_fs(TIB_PSTACKLIMIT) - (ULONG)&e->ret);
    s13_hex("term", "efl", e->efl);
    s13_dec("term", "eax", e->eax);
    s13_dec("term", "otros", e->ebx | e->ecx | e->edx | e->esi | e->edi | e->ebp);
#if S13_LETRA == 'A'
    if (caso == 4)
        detenidos();
    if (caso == 5) {
        s13_dec("term", "excepcion", 1);
        *(volatile ULONG *)0 = 1;   /* D-250 (6): the next routine follows */
    }
#endif
    return 1;
}
