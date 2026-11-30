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
 * Cases of R4 (Spec H7, R4; D-295, 5), after the cases of R0 so that those
 * keep their order:
 *   atomica_<k> five times: a pipe of 10 bytes holds 6; a thread writes 6
 *              more; once two 300 ms checks went by, one read of 100 bytes
 *              classifies the write: «parcial» (10 bytes: 4 went in) or
 *              «atomica» (6 bytes: none went in). No timing is written.
 *   cap_<n>    also n = 2, 511, 65535 and 65537 (the low 16 bits of cb)
 *   lector_cierra  a thread writes 4096 + 100 bytes on a pipe of 4096; the
 *              read end is closed while it waits: its APIRET and count, or
 *              «termino=0» if it did not return within 6 s
 *   extremo_errado DosRead on the write end and DosWrite on the read end
 *   grande     20000 bytes written on a pipe of 65535; one read of 65535
 *   tabla_llena the table filled with DosDupHandle until it fails; with one
 *              free index and with none, DosCreatePipe; then whether the
 *              free index is still free (DosDupHandle to a new handle)
 *   cap_65512, cap_65513 and cap_65534  the capacity around the 65512 that
 *              cb 65535 gave in ArcaOS (last, so the earlier lines keep
 *              their order)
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

static volatile ULONG escritos, parar, w_rc, w_n, w_fin;
static ULONG w_h, w_cb, w_espera;
static char grande[4096 + 100];
static char enorme[65535];
static char enorme2[65535];
static ULONG copias[300];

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
        n = NADA;
        w_rc = DosWrite(w_h, grande, w_cb, &n);
        w_n = n;
        w_fin = 1;
    }
    DosExit(EXIT_THREAD, 0);
}

static ULONG hilo(ULONG modo)
{
    ULONG tid = 0;

    DosCreateThread(&tid, escritor, modo, CREATE_READY | STACK_COMMITTED, 16384);
    return tid;
}

/* «parcial» if the 4 bytes that fit went in, «atomica» if none did. */
static void clase(const char *c, ULONG n)
{
    s0_texto(c, "clase", n == 10 ? "parcial" : n == 6 ? "atomica" : "otra", 8);
    if (n != 10 && n != 6)
        s0_dec(c, "primera", n);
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
    /* One read unblocks the writer: it sees parar after its pending write and
     * ends. Then the write end is closed and the rest is read up to the end
     * of data (R4: reading until a short read hung when capacity + 1 is a
     * multiple of 512, as with cb 65535). */
    DosRead(r, b, sizeof b, &n);
    DosWaitThread(&tid, DCWW_WAIT);
    DosClose(w);
    do
        rc = DosRead(r, b, sizeof b, &n);
    while (rc == 0 && n != 0);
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

/* --- Cases of R4 ----------------------------------------------------------- */

/* Waits up to 6 s (20 checks of 300 ms) for the writer thread to return. */
static ULONG esperar_fin(void)
{
    ULONG i;

    for (i = 0; i < 20 && !w_fin; i++)
        DosSleep(300);
    return w_fin;
}

static void caso_atomica(const char *c)
{
    ULONG r, w, tid, n, t;
    char b[100];
    APIRET rc;

    rc = DosCreatePipe(&r, &w, 10);
    if (rc != 0) {
        s0_dec(c, "apiret", rc);
        return;
    }
    DosWrite(w, "AAAAAA", 6, &n);
    s0_llenar(grande, 'B', 6);
    w_h = w;
    w_cb = 6;
    w_espera = 0;
    w_fin = 0;
    w_rc = NADA;
    tid = hilo(1);
    DosSleep(300);
    DosSleep(300);
    n = 0;
    DosRead(r, b, sizeof b, &n);
    clase(c, n);
    t = n;
    while (t < 12 && DosRead(r, b, sizeof b, &n) == 0 && n != 0)
        t += n;
    DosWaitThread(&tid, DCWW_WAIT);
    s0_dec(c, "total", t);
    s0_dec(c, "escribir", w_rc);
    s0_dec(c, "escritos", w_n);
    DosClose(r);
    DosClose(w);
}

static void casos_r4(void)
{
    ULONG r, w, tid, n, i, k, x, r2, w2;
    APIRET rc;
    static const char *const atom[] = { "atomica_1", "atomica_2", "atomica_3", "atomica_4", "atomica_5" };

    for (i = 0; i < 5; i++)
        caso_atomica(atom[i]);

    caso_capacidad("cap_2", 2);
    caso_capacidad("cap_511", 511);
    caso_capacidad("cap_65535", 65535);
    caso_capacidad("cap_65537", 65537);

    rc = DosCreatePipe(&r, &w, 4096);
    s0_llenar(grande, 'c', sizeof grande);
    w_h = w;
    w_cb = sizeof grande;
    w_espera = 0;
    w_fin = 0;
    w_rc = NADA;
    tid = hilo(1);
    DosSleep(300);
    DosSleep(300);
    s0_dec("lector_cierra", "cerrar_r", DosClose(r));
    s0_dec("lector_cierra", "termino", esperar_fin());
    if (w_fin) {
        DosWaitThread(&tid, DCWW_WAIT);
        s0_dec("lector_cierra", "escribir", w_rc);
        s0_hex("lector_cierra", "escritos", w_n);
    }
    DosClose(w);

    DosCreatePipe(&r, &w, 4096);
    DosWrite(w, "xyz", 3, &n);
    n = NADA;
    s0_dec("extremo_errado", "leer_w", DosRead(w, enorme, 10, &n));
    s0_hex("extremo_errado", "leidos_w", n);
    n = NADA;
    s0_dec("extremo_errado", "escribir_r", DosWrite(r, "abc", 3, &n));
    s0_hex("extremo_errado", "escritos_r", n);
    n = NADA;
    s0_dec("extremo_errado", "leer_r", DosRead(r, enorme, 10, &n));
    s0_dec("extremo_errado", "leidos_r", n);
    DosClose(r);
    DosClose(w);

    rc = DosCreatePipe(&r, &w, 65535);
    s0_dec("grande", "crear", rc);
    for (i = 0; i < 20000; i++)
        enorme[i] = (char)('a' + i % 23);
    n = NADA;
    s0_dec("grande", "escribir", DosWrite(w, enorme, 20000, &n));
    s0_dec("grande", "escritos", n);
    s0_llenar(enorme2, 0, sizeof enorme2);
    n = NADA;
    s0_dec("grande", "leer", DosRead(r, enorme2, sizeof enorme2, &n));
    s0_dec("grande", "leidos", n);
    for (i = 0; i < 20000 && enorme[i] == enorme2[i]; i++)
        ;
    s0_dec("grande", "iguales", i);
    DosClose(r);
    DosClose(w);

    DosCreatePipe(&r, &w, 4096);
    k = 0;
    do {
        x = 0xFFFFFFFFu;
        rc = DosDupHandle(r, &x);
        if (rc == 0)
            copias[k++] = x;
    } while (rc == 0 && k < sizeof copias / sizeof copias[0]);
    s0_dec("tabla_llena", "llenar", rc);
    r2 = w2 = NADA;
    s0_dec("tabla_llena", "ninguno_libre", DosCreatePipe(&r2, &w2, 4096));
    if (k > 0)
        DosClose(copias[--k]);
    r2 = w2 = NADA;
    rc = DosCreatePipe(&r2, &w2, 4096);
    s0_dec("tabla_llena", "uno_libre", rc);
    if (rc == 0) {
        DosClose(r2);
        DosClose(w2);
    }
    x = 0xFFFFFFFFu;
    rc = DosDupHandle(r, &x);
    s0_dec("tabla_llena", "libre_tras", rc);
    if (rc == 0)
        DosClose(x);
    while (k > 0)
        DosClose(copias[--k]);
    DosClose(r);
    DosClose(w);
    /* Spec H7, R4 (decision of 30 November 2026): the limit of 65512 seen with
     * cb 65535, at the values around it. After every earlier case. */
    caso_capacidad("cap_65512", 65512);
    caso_capacidad("cap_65513", 65513);
    caso_capacidad("cap_65534", 65534);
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

    casos_r4();
    return 0;
}
