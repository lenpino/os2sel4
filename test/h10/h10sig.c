/*
 * H10SIG.EXE (Spec H10, R1, item 3e; D-327; U1): Ctrl+C while a child runs in
 * the foreground, in ArcaOS. It needs the keyboard. The argument is the
 * configuration of the parent:
 *   foco       exception handler on thread 1 and DosSetSignalExceptionFocus
 *   manejador  exception handler only
 *   nada       neither
 * For each case the parent runs H10KID.EXE «sig» with EXEC_SYNC; the child
 * writes «ESPERANDO» on the screen, and then one Ctrl+C is pressed. The child
 * waits at most 20 s in a busy loop («bucle») or in DosSleep («dormir»), or
 * reads the console («leer»: if Ctrl+C does not end the read, press Enter).
 * Its configuration: «nada», «manejador» (a handler that acknowledges the
 * signal and continues) or «foco» (also DosSetSignalExceptionFocus). Lines of
 * the parent: «exec_rc», «code_terminate», «code_result», and «parent_signal»
 * when its handler sees a signal. Lines of the child: «kid_…» (h10kid.c).
 * Run from C:\H10R1 with handle 1 redirected; the instructions and
 * «ESPERANDO» go to handle 2, the screen:
 *   H10SIG foco > C:\H10R1\SIGF.TXT
 */

#include "h10.h"

#define KID "C:\\H10R1\\H10KID.EXE"

static const char *parent_case = "e.padre";
static volatile ULONG parent_signals;

static ULONG __syscall on_signal(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx,
                                 void *disp)
{
    (void)reg;
    (void)ctx;
    (void)disp;
    if (r->fHandlerFlags & (EH_UNWINDING | EH_EXIT_UNWIND))
        return XCPT_CONTINUE_SEARCH;
    s0_hex(parent_case, "parent_xcpt", r->ExceptionNum);
    if (r->ExceptionNum != XCPT_SIGNAL)
        return XCPT_CONTINUE_SEARCH;
    s0_dec(parent_case, "parent_signal", r->ExceptionInfo[0]);
    s0_dec(parent_case, "parent_ack", DosAcknowledgeSignalException(r->ExceptionInfo[0]));
    parent_signals++;
    return XCPT_CONTINUE_EXECUTION;
}

static void run(const char *caso, const char *mode, const char *cfg)
{
    char args[120];
    char fail[100];
    RESULTCODES r;
    ULONG i = 0, j;
    APIRET rc;
    const char *parts[5];
    parent_case = caso;
    parts[0] = "sig ";
    parts[1] = caso;
    parts[2] = " ";
    parts[3] = mode;
    parts[4] = cfg;
    /* pArg: "H10KID\0sig <case> <mode> <cfg>\0\0" */
    for (j = 0; "H10KID"[j]; j++)
        args[i++] = "H10KID"[j];
    args[i++] = 0;
    for (j = 0; j < 5; j++) {
        const char *s = parts[j];
        while (*s)
            args[i++] = *s++;
        if (j == 3)
            args[i++] = ' ';
    }
    args[i++] = 0;
    args[i] = 0;
    s0_texto(caso, "kid_mode", mode, 20);
    s0_texto(caso, "kid_cfg", cfg, 20);
    h10_screen(caso);
    r.codeTerminate = r.codeResult = NADA;
    parent_signals = 0;
    rc = DosExecPgm(fail, sizeof fail, EXEC_SYNC, args, 0, &r, KID);
    s0_dec(caso, "exec_rc", rc);
    s0_hex(caso, "code_terminate", r.codeTerminate);
    s0_hex(caso, "code_result", r.codeResult);
    s0_dec(caso, "parent_signals", parent_signals);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    EXCEPTIONREGISTRATIONRECORD reg;
    ULONG times = NADA;
    const char *cfg = s0_args(e->linea);
    static const char *modes[3] = {"bucle", "dormir", "leer"};
    static const char *kid_cfgs[3] = {"nada", "manejador", "foco"};
    ULONG m, k, nk;
    s0_ini("H10SIG");
    s0_texto("e.padre", "cfg", cfg, 20);
    if (!s0_es(cfg, "nada")) {
        reg.prev_structure = 0;
        reg.ExceptionHandler = on_signal;
        s0_dec("e.padre", "handler_rc", DosSetExceptionHandler(&reg));
    }
    if (s0_es(cfg, "foco")) {
        s0_dec("e.padre", "focus_rc", DosSetSignalExceptionFocus(SIG_SETFOCUS, &times));
        s0_hex("e.padre", "times", times);
    }
    /* With the parent in «foco», every configuration of the child; otherwise
     * only the child without handler. */
    nk = s0_es(cfg, "foco") ? 3 : 1;
    for (k = 0; k < nk; k++)
        for (m = 0; m < 3; m++) {
            static char caso[40];
            const char *c = h10_cat(h10_cat("e.", modes[m]), h10_cat(".", kid_cfgs[k]));
            ULONG i = 0;
            while (c[i] && i < sizeof caso - 1) {
                caso[i] = c[i];
                i++;
            }
            caso[i] = 0;
            run(caso, modes[m], kid_cfgs[k]);
        }
    h10_screen("H10SIG: fin");
    s0_dec("fin", "ok", 1);
    if (!s0_es(cfg, "nada"))
        DosUnsetExceptionHandler(&reg);
    return 0;
}
