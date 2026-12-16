#include <setjmp.h>
#include <stdio.h>

/* The host models the TIB and DOSCALLS stubs. The dispatcher is unmodified. */
#define __syscall
#include "../../guest/doscalls/xcpt.c"

static jmp_buf terminado;
static ULONG tib[4], tid = 1, causa_final, numero_final, eip_final;
static const ULONG numero_original = 0xE0011234ul;

ULONG fs_leer(ULONG off) { return tib[off / 4]; }
void fs_escribir(ULONG off, ULONG v) { tib[off / 4] = v; }
void dos_exit_envoltorio(ULONG action, ULONG result) { DosExit(action, result); }
void DosExit(ULONG action, ULONG result)
{
    (void)action;
    (void)result;
    longjmp(terminado, 2);
}

ULONG DOS_XCPT_CONTEXT(ULONG pctx) { (void)pctx; return 87; }

ULONG DOS_XCPT_END(ULONG cause, ULONG number, ULONG eip)
{
    causa_final = cause;
    numero_final = number;
    eip_final = eip;
    longjmp(terminado, 1);
}

ULONG xcpt_llamar(MANEJADOR fn, REP *rep, REG *reg, ULONG *ctx, void *disp, ULONG df)
{
    (void)df;
    return fn(rep, reg, ctx, disp);
}

static ULONG manejador(REP *rep, REG *reg, ULONG *ctx, void *disp)
{
    (void)reg;
    (void)disp;
    if (rep->num == XCPT_PROCESS_TERMINATE) {
        REP anidada = { .num = 0xE0015678ul };
        ULONG contexto_anidado[CTX_PALABRAS] = { 0 };

        contexto_anidado[CTX_EIP] = ctx[CTX_EIP] + 4;
        fs_escribir(TIB_PEXCHAIN, 0); /* The dispatcher rejects this chain. */
        xcpt_raise_c(&anidada, contexto_anidado);
    }
    return 0;
}

int main(void)
{
    REG registro = { 0, manejador };
    REP original = { .num = numero_original };
    ULONG ctx[CTX_PALABRAS] = { 0 };
    int salida;

    ctx[CTX_EIP] = 0x1000;
    fs_escribir(TIB_PTIB2, (ULONG)&tid);
    fs_escribir(TIB_PSTACK, (ULONG)&registro);
    fs_escribir(TIB_PSTACKLIMIT, (ULONG)(&registro + 1));
    xcpt_inicio_hilo();
    dos_set_exception_handler(&registro);
    salida = setjmp(terminado);
    if (salida == 0)
        xcpt_raise_c(&original, ctx);
    printf("salida=%d causa=%lu numero=%#lx eip=%#lx\n", salida, causa_final, numero_final, eip_final);
    return salida != 1 || causa_final != FIN_SIN_RESOLVER || numero_final != numero_original || eip_final != 0x1000;
}
