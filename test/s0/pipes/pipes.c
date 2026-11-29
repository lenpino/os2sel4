/*
 * PIPES.EXE (Spec H7, R0; S0 group L; D-285): anonymous pipes. Dual. Handle
 * numbers are written only as the difference between the two ends. The
 * expectations come from bsedos.h, bseerr.h and cp1.inf; no value depends
 * on timing: a blocked operation is measured only once it can no longer
 * advance (the capacity is the count of 1-byte writes that stays the same
 * for two consecutive 300 ms checks), and the waits of the main thread are
 * answered by a second thread whose result is known.
 *
 * Without arguments it is the parent. «PIPES.EXE H eco» is the child of the
 * case redir: it reads handle 0 until the end of data and writes «O:» and
 * the bytes to handle 1, then «E:» and the count to handle 2.
 * Cases:
 *   crear      DosCreatePipe(4096): APIRET, delta of the write handle,
 *              DosQueryFHState and DosQueryHType of both ends
 *   parcial    10 bytes written; reads of 4 and of 100 bytes
 *   cero       DosWrite and DosRead of 0 bytes (with 3 bytes in the pipe)
 *   cap_<n>    capacity for DosCreatePipe(n), n = 0, 1, 4096 and 65536
 *   lleno      one DosWrite of 4096 + 100 bytes from a thread on a pipe
 *              of 4096: its APIRET and count once the main thread read all
 *   bloquea    DosRead of 100 bytes on an empty pipe; a thread writes 5
 *              bytes 300 ms later
 *   eof        a copy of the write end (DosDupHandle); reads after closing
 *              each copy
 *   sin_lector DosWrite after closing the read end
 *   redir      handles 0 to 2 of a child (EXEC_ASYNCRESULT) to two pipes;
 *              the parent's own ends are marked NOINHERIT
 *
 * Handle map (Spec H7, R3; s0mapa.h): a snapshot of handles 0 to 63 before
 * and after the DosCreatePipe of crear, written from the read end to the
 * read end + 16 («mapa_antes_pipe» and «mapa_tras_pipe»), to see what the
 * handle between the two ends is.
 */

#include "s0.h"
#include "s0mapa.h"

#define NADA 0xEEEEEEEEu

/* --- Writer thread --------------------------------------------------------- */

static volatile ULONG escritos, parar, w_rc, w_n;
static ULONG w_h, w_cb, w_espera;
static char grande[4096 + 100];

static void __syscall escritor(ULONG modo)
{
    ULONG n;

    if (modo == 0) {
        /* one byte at a time until parar */
        while (!parar) {
            if (DosWrite(w_h, "x", 1, &n) != 0 || n != 1)
                break;
            escritos++;
        }
    } else {
        if (w_espera)
            DosSleep(w_espera);
        w_n = 0;
        w_rc = DosWrite(w_h, grande, w_cb, &n);
        w_n = n;
    }
    DosExit(EXIT_THREAD, 0);
}

static ULONG hilo(ULONG modo)
{
    ULONG tid = 0;

    DosCreateThread(&tid, escritor, modo, CREATE_READY | STACK_COMMITTED, 16384);
    return tid;
}

static void caso_capacidad(const char *c, ULONG cb)
{
    ULONG r, w, tid, antes, n;
    char b[512];
    APIRET rc;

    rc = DosCreatePipe(&r, &w, cb);
    s0_dec(c, "apiret", rc);
    if (rc != 0)
        return;
    escritos = 0;
    parar = 0;
    w_h = w;
    tid = hilo(0);
    do {
        antes = escritos;
        DosSleep(300);
    } while (escritos != antes || (DosSleep(300), escritos != antes));
    s0_dec(c, "capacidad", escritos);
    parar = 1;
    /* Unblocks the writer: it sees parar after its pending write. */
    do
        rc = DosRead(r, b, sizeof b, &n);
    while (rc == 0 && n == sizeof b);
    DosWaitThread(&tid, DCWW_WAIT);
    DosClose(w);
    DosClose(r);
}

/* --- Child ----------------------------------------------------------------- */

static ULONG hijo(void)
{
    char b[80];
    ULONG n, total = 0, x;

    b[0] = 'O';
    b[1] = ':';
    while (total < sizeof b - 2 && DosRead(0, b + 2 + total, sizeof b - 2 - total, &n) == 0 && n != 0)
        total += n;
    DosWrite(1, b, 2 + total, &x);
    b[0] = 'E';
    b[1] = ':';
    b[2] = (char)('0' + total / 10 % 10);
    b[3] = (char)('0' + total % 10);
    DosWrite(2, b, 4, &x);
    return 0;
}

/* --- Parent ---------------------------------------------------------------- */

static void extremo(const char *c, const char *campo, ULONG h)
{
    ULONG m = NADA, tipo = NADA, attr = NADA;
    APIRET rc;
    char k[24];
    char *d = k;
    const char *s;

    for (s = campo; *s; )
        *d++ = *s++;
    *d = 0;
    rc = DosQueryFHState(h, &m);
    s0_dec(c, k, rc);
    for (s = "_modo"; (*d++ = *s++) != 0; )
        ;
    s0_hex(c, k, m);
    rc = DosQueryHType(h, &tipo, &attr);
    d = k;
    for (s = campo; *s; )
        *d++ = *s++;
    for (s = "_htype"; (*d++ = *s++) != 0; )
        ;
    s0_dec(c, k, rc);
    d = k;
    for (s = campo; *s; )
        *d++ = *s++;
    for (s = "_tipo"; (*d++ = *s++) != 0; )
        ;
    s0_hex(c, k, tipo);
    d = k;
    for (s = campo; *s; )
        *d++ = *s++;
    for (s = "_attr"; (*d++ = *s++) != 0; )
        ;
    s0_hex(c, k, attr);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    const char *a = s0_args(e->linea);
    ULONG r, w, w2, n, tid, r0, w0, r1, w1, g[3], t, i;
    char b[100];
    APIRET rc, rd[3];
    RESULTCODES res;
    static char objeto[64];

    if (a[0] == 'H' && a[1] == ' ')
        return hijo();
    s0_ini("PIPES");

    mapa_tomar("antes_pipe");
    rc = DosCreatePipe(&r, &w, 4096);
    mapa_tomar("tras_pipe");
    s0_dec("crear", "apiret", rc);
    s0_dec("crear", "w_menos_r", w - r);
    extremo("crear", "r", r);
    extremo("crear", "w", w);
    mapa_escribir(r);

    rc = DosWrite(w, "0123456789", 10, &n);
    s0_dec("parcial", "escribir", rc);
    s0_dec("parcial", "escritos", n);
    rc = DosRead(r, b, 4, &n);
    s0_dec("parcial", "leer4", rc);
    s0_dec("parcial", "leidos4", n);
    s0_texto("parcial", "datos4", b, n);
    rc = DosRead(r, b, 100, &n);
    s0_dec("parcial", "leer100", rc);
    s0_dec("parcial", "leidos100", n);
    s0_texto("parcial", "datos100", b, n);

    DosWrite(w, "abc", 3, &n);
    n = NADA;
    s0_dec("cero", "escribir", DosWrite(w, "z", 0, &n));
    s0_hex("cero", "escritos", n);
    n = NADA;
    s0_dec("cero", "leer", DosRead(r, b, 0, &n));
    s0_hex("cero", "leidos", n);
    rc = DosRead(r, b, 100, &n);
    s0_dec("cero", "resto", n);
    DosClose(r);
    DosClose(w);

    caso_capacidad("cap_0", 0);
    caso_capacidad("cap_1", 1);
    caso_capacidad("cap_4096", 4096);
    caso_capacidad("cap_65536", 65536);

    rc = DosCreatePipe(&r, &w, 4096);
    s0_llenar(grande, 'g', sizeof grande);
    w_h = w;
    w_cb = sizeof grande;
    w_espera = 0;
    w_rc = NADA;
    tid = hilo(1);
    t = 0;
    while (t < sizeof grande && DosRead(r, b, sizeof b, &n) == 0 && n != 0)
        t += n;
    DosWaitThread(&tid, DCWW_WAIT);
    s0_dec("lleno", "leidos", t);
    s0_dec("lleno", "escribir", w_rc);
    s0_dec("lleno", "escritos", w_n);
    DosClose(r);
    DosClose(w);

    DosCreatePipe(&r, &w, 4096);
    s0_llenar(grande, 'b', 5);
    w_h = w;
    w_cb = 5;
    w_espera = 300;
    tid = hilo(1);
    rc = DosRead(r, b, 100, &n);
    DosWaitThread(&tid, DCWW_WAIT);
    s0_dec("bloquea", "leer", rc);
    s0_dec("bloquea", "leidos", n);
    s0_dec("bloquea", "escribir", w_rc);
    DosClose(r);
    DosClose(w);

    DosCreatePipe(&r, &w, 4096);
    w2 = 0xFFFFFFFFu;
    s0_dec("eof", "dup", DosDupHandle(w, &w2));
    DosWrite(w, "abc", 3, &n);
    s0_dec("eof", "cerrar_w", DosClose(w));
    rc = DosRead(r, b, 100, &n);
    s0_dec("eof", "leer1", rc);
    s0_dec("eof", "leidos1", n);
    DosWrite(w2, "de", 2, &n);
    rc = DosRead(r, b, 100, &n);
    s0_dec("eof", "leer2", rc);
    s0_dec("eof", "leidos2", n);
    s0_dec("eof", "cerrar_w2", DosClose(w2));
    n = NADA;
    rc = DosRead(r, b, 100, &n);
    s0_dec("eof", "leer3", rc);
    s0_hex("eof", "leidos3", n);
    DosClose(r);

    DosCreatePipe(&r, &w, 4096);
    s0_dec("sin_lector", "cerrar_r", DosClose(r));
    n = NADA;
    rc = DosWrite(w, "abcd", 4, &n);
    s0_dec("sin_lector", "escribir", rc);
    s0_hex("sin_lector", "escritos", n);
    DosClose(w);

    /* redir: child's 0 from pipe (r0, w0) and 1, 2 to pipe (r1, w1). */
    DosCreatePipe(&r0, &w0, 4096);
    DosCreatePipe(&r1, &w1, 4096);
    rd[0] = DosSetFHState(w0, OPEN_FLAGS_NOINHERIT);
    rd[1] = DosSetFHState(r1, OPEN_FLAGS_NOINHERIT);
    for (i = 0; i < 3; i++) {
        g[i] = 0xFFFFFFFFu;
        DosDupHandle(i, &g[i]);
    }
    t = 0;
    DosDupHandle(r0, &t);
    t = 1;
    DosDupHandle(w1, &t);
    t = 2;
    DosDupHandle(w1, &t);
    s0_llenar(objeto, 0, sizeof objeto);
    res.codeTerminate = res.codeResult = NADA;
    rd[2] = DosExecPgm(objeto, sizeof objeto, EXEC_ASYNCRESULT, "PIPES.EXE\0H eco\0", 0, &res, "PIPES.EXE");
    for (i = 0; i < 3; i++) {
        t = i;
        DosDupHandle(g[i], &t);
        DosClose(g[i]);
    }
    DosClose(r0);
    DosClose(w1);
    s0_dec("redir", "noinherit_w0", rd[0]);
    s0_dec("redir", "noinherit_r1", rd[1]);
    s0_dec("redir", "exec", rd[2]);
    DosWrite(w0, "ENTRADA", 7, &n);
    DosClose(w0);
    t = 0;
    while (t < sizeof b && DosRead(r1, b + t, sizeof b - t, &n) == 0 && n != 0)
        t += n;
    s0_dec("redir", "bytes", t);
    s0_texto("redir", "contenido", b, t);
    if (rd[2] == 0) {
        rc = DosWaitChild(DCWA_PROCESS, DCWW_WAIT, &res, &n, res.codeTerminate);
        s0_dec("redir", "espera", rc);
        s0_dec("redir", "terminate", res.codeTerminate);
        s0_dec("redir", "result", res.codeResult);
    }
    DosClose(r1);
    return 0;
}
