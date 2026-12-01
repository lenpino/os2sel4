/*
 * SENALES.EXE and SENALESP.EXE (Spec H7b, R0; D-301). The synchronous
 * behaviour of DosSetSignalExceptionFocus (378) and
 * DosAcknowledgeSignalException (418): cp1.inf toc:1755 to toc:1760 and
 * toc:36 to toc:41; constants of bsedos.h and bsexcpt.h. No signal is ever
 * produced: every acknowledgement is made without a pending signal.
 *
 * SENALES.EXE (dual: it imports only DosWrite, DosQuerySysInfo, DosExit, 378
 * and 418), one process, in this order:
 *   foco0      SIG_UNSETFOCUS with the count at 0
 *   foco1..4   SIG_SETFOCUS, SIG_SETFOCUS, SIG_UNSETFOCUS, SIG_UNSETFOCUS
 *   foco5      SIG_UNSETFOCUS again at 0
 *   flag2      flag 2, then SIG_UNSETFOCUS (flag2_deshacer) only if the
 *              count changed
 *   ack_sin_foco_<n>   DosAcknowledgeSignalException of 1, 3, 4, 0, 2, 5
 *              and 0xFFFFFFFF with the count at 0
 *   ack_foco_<n>       the same seven after one SIG_SETFOCUS (ack_foco_set)
 *   anidar     SIG_SETFOCUS repeated until the first error, at most TOPE
 *              calls; then SIG_UNSETFOCUS repeated until the count is 0 or
 *              an error (desanidar)
 * Before each call of 378 the output ULONG is filled with NADA, so a count
 * that was not written shows as 0xEEEEEEEE.
 *
 * SENALESP.EXE (SENALES_PUNTERO; ArcaOS only, it imports 354 and 355):
 * pulTimes NULL, one process per variant under the exception handler of
 * lib/xcpt.c: PNULO1 (SIG_SETFOCUS) and PNULO0 (SIG_UNSETFOCUS with the
 * count at 0). If 378 returns, a SIG_SETFOCUS with a valid pointer shows
 * the count.
 */

#include "s0.h"

/* Row «Excepciones y señales (Spec H7b, R0)»: ordinals 378 and 418 of
 * os2386.lib (D-301, 1), signatures and SIG_* of bsedos.h, XCPT_SIGNAL_* of
 * bsexcpt.h, cp1.inf toc:1755 to toc:1760 and toc:36 to toc:41. They are
 * declared here and not in lib/s0.h: a longer s0.h changes the order of the
 * static data that Open Watcom gives other probes, and their binaries would
 * no longer be the ones that ran in ArcaOS (D-293). */
#define SIG_UNSETFOCUS 0u
#define SIG_SETFOCUS 1u
#define XCPT_SIGNAL_INTR 1u
#define XCPT_SIGNAL_KILLPROC 3u
#define XCPT_SIGNAL_BREAK 4u
APIRET __syscall DosSetSignalExceptionFocus(ULONG flag, ULONG *pulTimes);
APIRET __syscall DosAcknowledgeSignalException(ULONG ulSignalNum);

#define NADA 0xEEEEEEEEu
#define TOPE 200000u

static ULONG veces;

static APIRET foco(const char *c, ULONG flag)
{
    APIRET rc;

    veces = NADA;
    rc = DosSetSignalExceptionFocus(flag, &veces);
    s0_hex(c, "flag", flag);
    s0_dec(c, "apiret", rc);
    s0_hex(c, "veces", veces);
    return rc;
}

#ifndef SENALES_PUNTERO
static const ULONG senales[7] = { XCPT_SIGNAL_INTR, XCPT_SIGNAL_KILLPROC, XCPT_SIGNAL_BREAK, 0, 2, 5, 0xFFFFFFFFu };
static const char *const nombres_sin[7] = { "ack_sin_foco_1", "ack_sin_foco_3", "ack_sin_foco_4", "ack_sin_foco_0",
                                            "ack_sin_foco_2", "ack_sin_foco_5", "ack_sin_foco_ffffffff" };
static const char *const nombres_con[7] = { "ack_foco_1", "ack_foco_3", "ack_foco_4", "ack_foco_0",
                                            "ack_foco_2", "ack_foco_5", "ack_foco_ffffffff" };

static void confirmar(const char *const *nombres)
{
    ULONG i;

    for (i = 0; i < 7; i++)
        s0_dec(nombres[i], "apiret", DosAcknowledgeSignalException(senales[i]));
}

static void anidar(void)
{
    ULONG n = 0, ultimo = NADA, v;
    APIRET rc = 0;

    while (n < TOPE) {
        v = NADA;
        rc = DosSetSignalExceptionFocus(SIG_SETFOCUS, &v);
        n++;
        if (rc != 0) {
            veces = v;
            break;
        }
        ultimo = v;
    }
    s0_dec("anidar", "llamadas", n);
    s0_dec("anidar", "tope_alcanzado", rc == 0);
    s0_dec("anidar", "apiret", rc);
    s0_hex("anidar", "veces_error", rc != 0 ? veces : NADA);
    s0_hex("anidar", "veces_ultimo_ok", ultimo);

    n = 0;
    ultimo = NADA;
    rc = 0;
    while (n < TOPE + 2) {
        v = NADA;
        rc = DosSetSignalExceptionFocus(SIG_UNSETFOCUS, &v);
        n++;
        ultimo = v;
        if (rc != 0 || v == 0)
            break;
    }
    s0_dec("desanidar", "llamadas", n);
    s0_dec("desanidar", "apiret", rc);
    s0_hex("desanidar", "veces", ultimo);
}
#endif

ULONG __syscall sonda(const S0_ENTRADA *e)
{
#ifdef SENALES_PUNTERO
    EXCEPTIONREGISTRATIONRECORD reg;
    const char *v = s0_args(e->linea);
    ULONG flag = s0_es(v, "PNULO1") ? SIG_SETFOCUS : SIG_UNSETFOCUS;

    s0_ini("SENALES");
    s0_texto("ctx", "variante", v, 8);
    s0_xcpt_caso("pnulo");
    reg.prev_structure = 0;
    reg.ExceptionHandler = s0_xcpt_manejador;
    s0_dec("manejador", "apiret", DosSetExceptionHandler(&reg));
    s0_dec("pnulo", "apiret", DosSetSignalExceptionFocus(flag, 0));
    foco("pnulo_despues", SIG_SETFOCUS);
    DosUnsetExceptionHandler(&reg);
#else
    ULONG antes;

    (void)e;
    s0_ini("SENALES");
    foco("foco0", SIG_UNSETFOCUS);
    foco("foco1", SIG_SETFOCUS);
    foco("foco2", SIG_SETFOCUS);
    foco("foco3", SIG_UNSETFOCUS);
    foco("foco4", SIG_UNSETFOCUS);
    foco("foco5", SIG_UNSETFOCUS);
    antes = 0;
    if (foco("flag2", 2) == 0 && veces != antes)
        foco("flag2_deshacer", SIG_UNSETFOCUS);
    confirmar(nombres_sin);
    foco("ack_foco_set", SIG_SETFOCUS);
    confirmar(nombres_con);
    foco("ack_foco_unset", SIG_UNSETFOCUS);
    anidar();
#endif
    s0_dec("fin", "ok", 1);
    return 0;
}
