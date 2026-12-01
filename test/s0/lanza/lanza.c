/*
 * LANZA.EXE (Spec H7, R5; S0 group L; decision of 30 November 2026): the
 * three programs of N4 (WDUMP, EXE2BIN and WTOUCH of Open Watcom), each run as
 * a child whose handle 1 goes to an anonymous pipe. Dual: the same binary in
 * ArcaOS and in os2sel4. The children are found by name only, through the
 * PATH of the parent (in ArcaOS, the folder SUB that S0.CMD adds; in os2sel4,
 * D:\ of the image h7), and get the arguments of the N4 run of ArcaOS: none
 * but argv0 (N4.CMD runs them without arguments).
 *
 * Every case:
 *   1. DosCreatePipe(cb); the read end NOINHERIT.
 *   2. Handle 1 saved with DosDupHandle, the write end duplicated onto 1,
 *      DosExecPgm(EXEC_ASYNCRESULT), handle 1 restored.
 *   3. The parent closes its copy of the write end (cerrar_w; w_cerrado is
 *      DosQueryHType on it: 6 once it is closed).
 *   4. Only with vivo: DosWaitChild(NOWAIT) before reading gives 129, the
 *      child is alive (its output is larger than the pipe, so it waits for
 *      the parent).
 *   5. DosRead of 512 bytes up to the end of data, then DosWaitChild(WAIT):
 *      bytes, the RESULTCODES and the output itself, 64 bytes per
 *      line (d000, d001, ...), escaped by s0_texto.
 * wdump writes 1798 bytes in ArcaOS, more than the 512 of DosCreatePipe(0):
 * the pipe fills. No value depends on timing.
 */

#include "s0.h"

#define NADA 0xEEEEEEEEu

static char salida[8192];

static void campo_n(char *k, const char *pre, ULONG n)
{
    while (*pre)
        *k++ = *pre++;
    *k++ = (char)('0' + n / 100 % 10);
    *k++ = (char)('0' + n / 10 % 10);
    *k++ = (char)('0' + n % 10);
    *k = 0;
}

static void caso(const char *c, const char *exe, const char *args, ULONG cb, int vivo)
{
    ULONG r = NADA, w = NADA, g, t, n, total = 0, pid = 0, tipo, attr, i;
    RESULTCODES res, fin;
    static char objeto[64];
    APIRET rc, rd, rx;
    char k[8];

    rc = DosCreatePipe(&r, &w, cb);
    s0_dec(c, "crear", rc);
    if (rc != 0)
        return;
    s0_dec(c, "noinherit_r", DosSetFHState(r, OPEN_FLAGS_NOINHERIT));
    g = 0xFFFFFFFFu;
    DosDupHandle(1, &g);
    t = 1;
    rd = DosDupHandle(w, &t);
    s0_llenar(objeto, 0, sizeof objeto);
    res.codeTerminate = res.codeResult = NADA;
    rx = DosExecPgm(objeto, sizeof objeto, EXEC_ASYNCRESULT, args, 0, &res, exe);
    t = 1;
    DosDupHandle(g, &t);
    DosClose(g);
    s0_dec(c, "redirigir", rd);
    s0_dec(c, "exec", rx);
    s0_dec(c, "cerrar_w", DosClose(w));
    s0_dec(c, "w_cerrado", DosQueryHType(w, &tipo, &attr));
    if (rx != 0) {
        DosClose(r);
        return;
    }
    if (vivo) {
        pid = 0;
        s0_dec(c, "vivo_antes", DosWaitChild(DCWA_PROCESS, DCWW_NOWAIT, &fin, &pid, res.codeTerminate));
    }
    while (total < sizeof salida &&
           DosRead(r, salida + total, sizeof salida - total < 512 ? sizeof salida - total : 512, &n) == 0 && n != 0)
        total += n;
    fin.codeTerminate = fin.codeResult = NADA;
    s0_dec(c, "espera", DosWaitChild(DCWA_PROCESS, DCWW_WAIT, &fin, &pid, res.codeTerminate));
    s0_dec(c, "terminate", fin.codeTerminate);
    s0_dec(c, "result", fin.codeResult);
    s0_dec(c, "bytes", total);
    s0_dec(c, "lleno", total > (cb == 0 ? 512u : cb));
    for (i = 0; i * 64 < total; i++) {
        campo_n(k, "d", i);
        s0_texto(c, k, salida + i * 64, total - i * 64 < 64 ? total - i * 64 : 64);
    }
    s0_dec(c, "cerrar_r", DosClose(r));
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    (void)e;
    s0_ini("LANZA");
    caso("wdump", "WDUMP.EXE", "WDUMP.EXE\0", 0, 1);
    caso("exe2bin", "EXE2BIN.EXE", "EXE2BIN.EXE\0", 4096, 0);
    caso("wtouch", "WTOUCH.EXE", "WTOUCH.EXE\0", 4096, 0);
    return 0;
}
