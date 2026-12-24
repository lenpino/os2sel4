/*
 * Host test of BUG-014 (maintenance after H9; Spec H7b, R3; D-303, 3): once
 * a termination by an unresolved exception has started, fin of
 * guest/doscalls/xcpt.c sends the first cause saved (its number and its EIP)
 * to DOS_XCPT_END, not the diagnosis of a nested failure; a normal exit keeps
 * its behaviour (DosExit with the accion and codigo of the first cause), and
 * outside a termination a failure is still reported as it is.
 *
 * The dispatcher is the real C of xcpt.c, compiled for the host. The TIB, the
 * DOSCALLS stubs it calls and the call of a handler are modelled here.
 */

#include <setjmp.h>
#include <stdio.h>

#include "prueba.h"

#define __syscall
#include "../../guest/doscalls/xcpt.c"

int prueba_fallas;
int prueba_checks;

enum { ENDED_BY_XCPT_END = 1, ENDED_BY_DOSEXIT = 2 };

static jmp_buf ended;
static ULONG tib[4], thread_id = 1;
static ULONG end_cause, end_number, end_eip, exit_action, exit_result;

ULONG fs_leer(ULONG off) { return tib[off / 4]; }
void fs_escribir(ULONG off, ULONG v) { tib[off / 4] = v; }

void DosExit(ULONG action, ULONG result)
{
    exit_action = action;
    exit_result = result;
    longjmp(ended, ENDED_BY_DOSEXIT);
}

void dos_exit_envoltorio(ULONG action, ULONG result) { DosExit(action, result); }

ULONG DOS_XCPT_CONTEXT(ULONG pctx)
{
    (void)pctx;
    return 87;
}

/* The signal entry of xcpt.c (Spec H10, H10d, d2, part 2 c): not run here. */
ULONG DOS_SIGNAL_RETURN(ULONG pctx, ULONG signal)
{
    (void)pctx;
    (void)signal;
    return 87;
}

void fpu_save(void *p) { (void)p; }
void fpu_restore(void *p) { (void)p; }

ULONG DOS_XCPT_END(ULONG cause, ULONG number, ULONG eip)
{
    end_cause = cause;
    end_number = number;
    end_eip = eip;
    longjmp(ended, ENDED_BY_XCPT_END);
}

ULONG xcpt_llamar(MANEJADOR fn, REP *rep, REG *reg, ULONG *ctx, void *disp, ULONG df)
{
    (void)df;
    return fn(rep, reg, ctx, disp);
}

#define NESTED_NUMBER 0xE0015678ul

/* On the termination notice, raises a nested exception with an exception
 * chain that the dispatcher rejects: the scenario of the card of BUG-014. */
static ULONG __syscall nested_on_notice(REP *rep, REG *reg, ULONG *ctx, void *disp)
{
    (void)reg;
    (void)disp;
    if (rep->num == XCPT_PROCESS_TERMINATE) {
        REP nested = { .num = NESTED_NUMBER };
        ULONG nested_ctx[CTX_PALABRAS] = { 0 };

        nested_ctx[CTX_EIP] = ctx[CTX_EIP] + 4;
        fs_escribir(TIB_PEXCHAIN, 0);
        xcpt_raise_c(&nested, nested_ctx);
    }
    return 0;   /* XCPT_CONTINUE_SEARCH */
}

static REG record = { 0, nested_on_notice };

static void start_thread(void)
{
    fs_escribir(TIB_PTIB2, (ULONG)&thread_id);
    fs_escribir(TIB_PSTACK, (ULONG)&record);
    fs_escribir(TIB_PSTACKLIMIT, (ULONG)(&record + 1));
    xcpt_inicio_hilo();
    end_cause = end_number = end_eip = exit_action = exit_result = 0xEEEEEEEEul;
}

/* The card: an unresolved exception, then a nested failure in the notice. */
static void first_cause_is_sent(void)
{
    REP original = { .num = 0xE0011234ul };
    ULONG ctx[CTX_PALABRAS] = { 0 };
    int how;

    start_thread();
    dos_set_exception_handler(&record);
    ctx[CTX_EIP] = 0x1000;
    how = setjmp(ended);
    if (how == 0)
        xcpt_raise_c(&original, ctx);
    CHECK_EQ(how, ENDED_BY_XCPT_END);
    CHECK_EQ(end_cause, FIN_SIN_RESOLVER);
    CHECK_EQ(end_number, 0xE0011234ul);
    CHECK_EQ(end_eip, 0x1000);
}

/* A normal exit: the nested failure in its notice still ends with DosExit and
 * the accion and codigo of the exit (unchanged by the fix). */
static void normal_exit_unchanged(void)
{
    ULONG ctx[CTX_PALABRAS] = { 0 };
    int how;

    start_thread();
    dos_set_exception_handler(&record);
    ctx[CTX_EIP] = 0x2000;
    how = setjmp(ended);
    if (how == 0)
        xcpt_salida_c(1, 7, ctx);
    CHECK_EQ(how, ENDED_BY_DOSEXIT);
    CHECK_EQ(exit_action, 1);
    CHECK_EQ(exit_result, 7);
}

/* Outside a termination, a rejected chain is reported as it is. */
static void without_termination_unchanged(void)
{
    REP raised = { .num = NESTED_NUMBER };
    ULONG ctx[CTX_PALABRAS] = { 0 };
    int how;

    start_thread();
    fs_escribir(TIB_PEXCHAIN, 0);   /* a chain the dispatcher rejects */
    ctx[CTX_EIP] = 0x3000;
    how = setjmp(ended);
    if (how == 0)
        xcpt_raise_c(&raised, ctx);
    CHECK_EQ(how, ENDED_BY_XCPT_END);
    CHECK(end_cause != FIN_SIN_RESOLVER);
}

int main(void)
{
    first_cause_is_sent();
    normal_exit_unchanged();
    without_termination_unchanged();
    return PRUEBA_FIN();
}
