/*
 * H10KID.EXE: the child of the H10 R1 probes (Spec H10, R1, item 3). The
 * first argument is the mode, the second the case label of its lines
 * («S0 H10KID.<case> …», on handle 1 unless the mode says otherwise):
 *   dir <case>                   the current drive and directories (probe a)
 *   cd <case> <path> <disk>      DosSetCurrentDir(path), DosSetDefaultDisk(disk),
 *                                then as dir (probe a)
 *   exe <case>                   its module name and current drive and
 *                                directories (probe f)
 *   sig <case> <mode> <cfg>      Ctrl+C (probe e): mode bucle, dormir or leer;
 *                                cfg nada, manejador or foco
 *   w <case> <n>                 writes n bytes on handle 1, report on handle 2
 *                                (probe i)
 *   r <case>                     reads handle 0 to the end of the data (probe i)
 *   env <case> <name>            the value of an environment variable
 *                                (the session of H10SH.EXE)
 * Exit code: 7, or 99 when the S0 handler ends it.
 */

#include "h10.h"

static char mode[16], caso[40], arg1[200], arg2[40];
static unsigned char buf[4096];
static volatile ULONG got_signal, signal_count;
static const char *sig_case;

static ULONG __syscall on_signal(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx,
                                 void *disp)
{
    (void)reg;
    (void)ctx;
    (void)disp;
    if (r->fHandlerFlags & (EH_UNWINDING | EH_EXIT_UNWIND))
        return XCPT_CONTINUE_SEARCH;
    s0_hex(sig_case, "kid_xcpt", r->ExceptionNum);
    if (r->ExceptionNum != XCPT_SIGNAL)
        return XCPT_CONTINUE_SEARCH;
    s0_dec(sig_case, "kid_signal", r->ExceptionInfo[0]);
    s0_dec(sig_case, "kid_ack", DosAcknowledgeSignalException(r->ExceptionInfo[0]));
    signal_count++;
    got_signal = r->ExceptionInfo[0];
    return XCPT_CONTINUE_EXECUTION;
}

static void kid_sig(const char *m, const char *cfg)
{
    EXCEPTIONREGISTRATIONRECORD reg;
    ULONG times = NADA, t0, got = NADA;
    APIRET rc = 0;
    sig_case = caso;
    if (!s0_es(cfg, "nada")) {
        reg.prev_structure = 0;
        reg.ExceptionHandler = on_signal;
        s0_dec(caso, "kid_handler", DosSetExceptionHandler(&reg));
    }
    if (s0_es(cfg, "foco")) {
        s0_dec(caso, "kid_focus", DosSetSignalExceptionFocus(SIG_SETFOCUS, &times));
        s0_hex(caso, "kid_times", times);
    }
    h10_screen("ESPERANDO: pulse Ctrl+C una vez");
    t0 = h10_ms();
    if (s0_es(m, "bucle")) {
        while (!got_signal && h10_ms() - t0 < 20000u)
            ;
    } else if (s0_es(m, "dormir")) {
        rc = DosSleep(20000u);
        s0_dec(caso, "kid_sleep_rc", rc);
    } else {
        rc = DosRead(0, buf, 128, &got);
        s0_dec(caso, "kid_read_rc", rc);
        s0_hex(caso, "kid_read_pcb", got);
        if (rc == 0 && got != NADA && got <= 128)
            s0_bytes(caso, "kid_read", buf, got);
    }
    s0_dec(caso, "kid_ms", h10_ms() - t0);
    s0_dec(caso, "kid_signals", signal_count);
    s0_dec(caso, "kid_end", 7);
    if (!s0_es(cfg, "nada"))
        DosUnsetExceptionHandler(&reg);
}

static void kid_write(ULONG n)
{
    ULONG done = 0, w, calls = 0;
    APIRET rc = 0;
    s0_llenar(buf, 'x', sizeof buf);
    while (done < n) {
        ULONG k = n - done < 1000u ? n - done : 1000u;
        w = NADA;
        rc = DosWrite(1, buf, k, &w);
        calls++;
        if (rc != 0 || w != k)
            break;
        done += k;
    }
    s0_salida(2);
    s0_dec(caso, "writer_calls", calls);
    s0_dec(caso, "writer_bytes", done);
    s0_dec(caso, "writer_rc", rc);
}

static void kid_read(void)
{
    ULONG total = 0, reads = 0, got, max = 0;
    APIRET rc;
    for (;;) {
        got = NADA;
        rc = DosRead(0, buf, sizeof buf, &got);
        reads++;
        if (rc != 0 || got == 0 || got == NADA)
            break;
        total += got;
        if (got > max)
            max = got;
    }
    s0_dec(caso, "reader_reads", reads);
    s0_dec(caso, "reader_bytes", total);
    s0_dec(caso, "reader_max", max);
    s0_dec(caso, "reader_last_rc", rc);
    s0_hex(caso, "reader_last_pcb", got);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    const char *p = s0_args(e->linea);
    s0_nombre("H10KID");
    h10_word(&p, mode, sizeof mode);
    h10_word(&p, caso, sizeof caso);
    if (s0_es(mode, "dir")) {
        h10_dirs(caso);
    } else if (s0_es(mode, "cd")) {
        h10_word(&p, arg1, sizeof arg1);
        h10_word(&p, arg2, sizeof arg2);
        s0_dec(caso, "kid_cd_rc", DosSetCurrentDir(arg1));
        s0_dec(caso, "kid_disk_rc", DosSetDefaultDisk(h10_num(arg2)));
        h10_dirs(caso);
    } else if (s0_es(mode, "exe")) {
        char name[300];
        name[0] = 0;
        s0_dec(caso, "kid_module_rc", DosQueryModuleName(e->hmod, sizeof name, name));
        s0_texto(caso, "kid_module", name, sizeof name);
        h10_dirs(caso);
    } else if (s0_es(mode, "sig")) {
        h10_word(&p, arg1, sizeof arg1);
        h10_word(&p, arg2, sizeof arg2);
        kid_sig(arg1, arg2);
    } else if (s0_es(mode, "w")) {
        h10_word(&p, arg1, sizeof arg1);
        kid_write(h10_num(arg1));
    } else if (s0_es(mode, "env")) {
        const char *v;
        h10_word(&p, arg1, sizeof arg1);
        v = s0_entorno(e->entorno, arg1);
        s0_texto(caso, "kid_env", v != 0 ? v : "-", 300);
    } else if (s0_es(mode, "r")) {
        kid_read();
    } else {
        s0_texto("kid", "unknown_mode", mode, sizeof mode);
    }
    return 7;
}
