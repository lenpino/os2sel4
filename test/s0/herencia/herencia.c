/*
 * HERENCIA.EXE (Spec H7, R0; S0 group L; D-124, D-254, D-287): handle
 * inheritance, DosSetFHState and DosDupHandle. Dual. Handle numbers are
 * written relative to the first file the parent opens (A), since the
 * handles the probe receives at start depend on who runs it. Expected
 * values come from the constants of bsedos.h (OPEN_*) and of cp1.inf
 * (DosSetFHState, DosDupHandle), never from timing: every child is
 * EXEC_SYNC.
 *
 * Without arguments it is the parent. «HERENCIA.EXE H <case> <h>...» is a
 * child: for each handle h (decimal) it writes DosQueryFHState, the position
 * (DosSetFilePtr FILE_CURRENT) and one byte read; it writes into the output
 * of the parent with s0_nombre, so the lines go after the parent's own.
 * «HERENCIA.EXE H eco» reads at most 16 bytes from handle 0 and writes
 * «ECO:» and those bytes to handle 1.
 *
 * Files (in %TMP% or C:\, s0_temporal): A (read/write, deny none), B (the
 * same with OPEN_FLAGS_NOINHERIT), C (deny write), F (write-through and
 * fail-on-error, 0x6042), D and E for the redirection. Cases:
 *   abrir      deltas of B, C and F from A; DosQueryFHState of each
 *   hijo1      child on A, B, C and F, the handles 0 to 2 and the count of
 *              valid handles from A to A + 16; the child also opens the file
 *              of C (which the parent holds with deny write) and the file of
 *              A; then the position of A in the parent
 *   setfh      DosSetFHState on A with 0x80, with the queried mode | 0x80,
 *              with 0x8000 and with 0x100; on B with 0; DosQueryFHState
 *              after each; child on A and B
 *   dup        DosDupHandle(A, 0xFFFFFFFF): delta, state, shared position,
 *              DosClose of the copy and A after it
 *   dup_exacto DosDupHandle(B, C): the target, its state and its position;
 *              to A + 10 (not open); to 0x10000; from 0x7FFF
 *   redir      handles 0 and 1 to E and D with DosDupHandle (saved before),
 *              child «eco», the handles restored; DosQueryFHState of 1
 *              while redirected; the bytes of D
 *   dup_limite (R3) DosDupHandle(B, t) with t not open: the table size of
 *              DosSetRelMaxFH(0) before and after each copy and after closing
 *              it, for the targets M - 1, M and M + 1 (M = the size at the
 *              start of the case) and fixed ones from 0xFF to 0xFFFFFFFE;
 *              then a bisection between the highest accepted target and the
 *              lowest rejected one above it. A target that is already open is
 *              never used (DosDupHandle would close it).
 *
 * Variant CONSOLA (R3; decision of 29 November 2026): «HERENCIA.EXE CONSOLA»,
 * run from the CMD.EXE prompt without redirection, writes into
 * OUT\HERENCIA-CONSOLA.TXT (not to the handles 0 to 2) DosQueryFHState and
 * DosQueryHType of the standard handles, and its own «fin» line.
 *
 * Handle map (R3, s0mapa.h): the parent takes a snapshot of handles 0 to 63
 * before and after each DosOpen of A, B, C and F, and of D and E, and writes
 * A to A + 16 of each one («mapa_<stage>»). The child takes one at its start,
 * after its failed open of C and after its open of A («mapa_<case>_h_...»).
 */

#include "s0.h"
#include "s0mapa.h"

/* DosSetRelMaxFH (DOSCALLS.382; cp1.inf, toc:1735): declared here and not in
 * s0.h, so that the other probes are built exactly as before. */
APIRET __syscall DosSetRelMaxFH(long *pcbReqCount, ULONG *pcbCurMaxFH);

#define NADA 0xEEEEEEEEu

static char objeto[64];
static char args[96];

static ULONG ha;   /* handle A: the base of the relative numbers */

/* --- Helpers --------------------------------------------------------------- */

static char *poner_num(char *d, ULONG n)
{
    char t[12];
    int i = 0;

    do
        t[i++] = (char)('0' + n % 10);
    while ((n /= 10) != 0);
    while (i > 0)
        *d++ = t[--i];
    return d;
}

static const char *leer_num(const char *s, ULONG *n)
{
    *n = 0;
    while (*s == ' ')
        s++;
    while (*s >= '0' && *s <= '9')
        *n = *n * 10 + (ULONG)(*s++ - '0');
    return s;
}

static ULONG abrir(const char *entorno, const char *nombre, ULONG modo, APIRET *rc)
{
    ULONG h = NADA, accion;

    *rc = DosOpen(s0_temporal(entorno, nombre), &h, &accion, 0, FILE_NORMAL,
                  OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS, modo, 0);
    return h;
}

static void estado(const char *c, const char *campo, ULONG h)
{
    ULONG m = NADA;
    APIRET rc = DosQueryFHState(h, &m);

    s0_dec(c, campo, rc);
    if (rc == 0)
        s0_hex(c, "modo", m);
}

static ULONG posicion(ULONG h, APIRET *rc)
{
    ULONG p = NADA;

    *rc = DosSetFilePtr(h, 0, FILE_CURRENT, &p);
    return p;
}

/* Runs «HERENCIA.EXE H <c> <relative handles>» with EXEC_SYNC. */
static void hijo_de(const char *c, const ULONG *h, ULONG n)
{
    RESULTCODES r;
    char *d = args;
    const char *p = "HERENCIA.EXE";
    ULONG i;
    APIRET rc;

    while ((*d++ = *p++) != 0)
        ;
    *d++ = 'H';
    *d++ = ' ';
    for (p = c; *p; )
        *d++ = *p++;
    for (i = 0; i < n; i++) {
        *d++ = ' ';
        d = poner_num(d, h[i]);
    }
    *d++ = 0;
    *d = 0;
    s0_llenar(objeto, 0, sizeof objeto);
    r.codeTerminate = r.codeResult = NADA;
    rc = DosExecPgm(objeto, sizeof objeto, EXEC_SYNC, args, 0, &r, "HERENCIA.EXE");
    s0_dec(c, "exec", rc);
    s0_dec(c, "terminate", r.codeTerminate);
    s0_dec(c, "result", r.codeResult);
}

/* --- Child ----------------------------------------------------------------- */

static char caso_h[32];
static char m_ini[20], m_tras_c[20], m_tras_a[20];

/* caso_h followed by sufijo, into d (a snapshot name of the child). */
static void nombre_mapa(char *d, const char *sufijo)
{
    const char *s = caso_h;

    while (*s)
        *d++ = *s++;
    while ((*d++ = *sufijo++) != 0)
        ;
}

static ULONG hijo(const char *a, const char *entorno)
{
    ULONG h, base, i, p, n, validos = 0, m;
    char b[20];
    APIRET rc;
    char *d = caso_h;

    if (a[0] == 'e' && a[1] == 'c' && a[2] == 'o') {
        n = 0;
        DosRead(0, b + 4, 16, &n);
        b[0] = 'E';
        b[1] = 'C';
        b[2] = 'O';
        b[3] = ':';
        DosWrite(1, b, 4 + n, &p);
        return 0;
    }
    s0_nombre("HERENCIA");
    while (*a && *a != ' ')
        *d++ = *a++;
    *d++ = '_';
    *d++ = 'h';
    *d = 0;
    nombre_mapa(m_ini, "_ini");
    nombre_mapa(m_tras_c, "_tras_c");
    nombre_mapa(m_tras_a, "_tras_a");
    mapa_tomar(m_ini);
    a = leer_num(a, &base);   /* the first handle is A in the parent: the base */
    h = base;
    for (i = 0; ; i++) {
        caso_h[d - caso_h] = (char)('0' + i);
        caso_h[d - caso_h + 1] = 0;
        estado(caso_h, "estado", h);
        p = posicion(h, &rc);
        s0_dec(caso_h, "pos_apiret", rc);
        if (rc == 0)
            s0_dec(caso_h, "pos", p);
        n = 0;
        rc = DosRead(h, b, 1, &n);
        s0_dec(caso_h, "leer_apiret", rc);
        if (rc == 0 && n == 1)
            s0_texto(caso_h, "byte", b, 1);
        while (*a == ' ')
            a++;
        if (*a < '0' || *a > '9')
            break;
        a = leer_num(a, &h);
    }
    caso_h[d - caso_h] = 0;
    for (i = 0; i < 3; i++) {
        b[0] = 'h';
        b[1] = 's';
        b[2] = (char)('0' + i);
        b[3] = 0;
        m = NADA;
        rc = DosQueryFHState(i, &m);
        s0_dec(caso_h, b, rc);
    }
    for (i = 0; i <= 16; i++)
        validos += DosQueryFHState(base + i, &m) == 0;
    s0_dec(caso_h, "validos_desde_a", validos);
    h = NADA;
    rc = DosOpen(s0_temporal(entorno, "HERENC.TMP"), &h, &n, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0);
    s0_dec(caso_h, "abrir_c", rc);
    mapa_tomar(m_tras_c);
    if (rc == 0)
        DosClose(h);
    h = NADA;
    rc = DosOpen(s0_temporal(entorno, "HERENA.TMP"), &h, &n, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0);
    s0_dec(caso_h, "abrir_a", rc);
    mapa_tomar(m_tras_a);
    if (rc == 0)
        DosClose(h);
    mapa_escribir(base);
    return 0;
}

/* --- Limits of DosDupHandle with a target not open (R3) -------------------- */

/* The table size of DosSetRelMaxFH with a delta of 0, or NADA. */
static ULONG max_fh(void)
{
    long d = 0;
    ULONG m = NADA;

    if (DosSetRelMaxFH(&d, &m) != 0)
        return NADA;
    return m;
}

/* DosDupHandle(h, t) with t not open; the copy is closed again. Returns the
 * APIRET, or NADA when t is open (not tried). With c != 0 it writes the
 * lines of the case c: APIRET, whether t came back unchanged, the value left
 * in t by a rejection with 114, the state of t, the table size after the copy
 * and after closing it. */
static APIRET dup_a(const char *c, ULONG h, ULONG t)
{
    ULONG m, pedido = t;
    APIRET rc;

    if (DosQueryFHState(t, &m) == 0) {
        if (c)
            s0_dec(c, "abierto", 1);
        return NADA;
    }
    rc = DosDupHandle(h, &t);
    if (c) {
        s0_dec(c, "apiret", rc);
        s0_dec(c, "destino_igual", t == pedido);
        /* What a rejection leaves in *pHfile (for the deviation of D-128). */
        if (rc == 114)
            s0_hex(c, "destino_tras_114", t);
    }
    if (rc != 0)
        return rc;
    if (c) {
        estado(c, "estado", t);
        s0_dec(c, "max_tras_dup", max_fh());
    }
    rc = DosClose(t);
    if (c) {
        s0_dec(c, "cerrar", rc);
        s0_dec(c, "max_tras_cerrar", max_fh());
    }
    return 0;
}

static const struct {
    const char *caso;
    ULONG t;
} fijos[] = {
    { "dup_limite_ff", 0xFFu },
    { "dup_limite_100", 0x100u },
    { "dup_limite_7fff", 0x7FFFu },
    { "dup_limite_8000", 0x8000u },
    { "dup_limite_fffe", 0xFFFEu },
    { "dup_limite_ffff", 0xFFFFu },
    { "dup_limite_10000", 0x10000u },
    { "dup_limite_10001", 0x10001u },
    { "dup_limite_7fffffff", 0x7FFFFFFFu },
    { "dup_limite_fffffffe", 0xFFFFFFFEu },
};

static void dup_limite(ULONG h)
{
    ULONG m0, i, lo = 0, hi = 0, mid, pasos = 0, hay_lo = 0, hay_hi = 0, mono = 1;
    ULONG t[3 + sizeof fijos / sizeof fijos[0]];
    APIRET rc[3 + sizeof fijos / sizeof fijos[0]], rc_hi = 0, r;
    ULONG n = 0;

    m0 = max_fh();
    s0_dec("dup_limite", "max_inicio", m0);
    if (m0 == NADA || m0 == 0)
        return;
    t[n] = m0 - 1;
    rc[n++] = dup_a("dup_limite_m_menos1", h, m0 - 1);
    t[n] = m0;
    rc[n++] = dup_a("dup_limite_m", h, m0);
    t[n] = m0 + 1;
    rc[n++] = dup_a("dup_limite_m_mas1", h, m0 + 1);
    for (i = 0; i < sizeof fijos / sizeof fijos[0]; i++) {
        t[n] = fijos[i].t;
        rc[n++] = dup_a(fijos[i].caso, h, fijos[i].t);
    }
    /* highest accepted and lowest rejected target above it */
    for (i = 0; i < n; i++)
        if (rc[i] == 0 && (!hay_lo || t[i] > lo)) {
            lo = t[i];
            hay_lo = 1;
        }
    for (i = 0; i < n; i++)
        if (rc[i] != 0 && rc[i] != NADA && (!hay_lo || t[i] > lo) && (!hay_hi || t[i] < hi)) {
            hi = t[i];
            rc_hi = rc[i];
            hay_hi = 1;
        }
    for (i = 0; i < n; i++)
        if (rc[i] != 0 && rc[i] != NADA && hay_lo && t[i] < lo)
            mono = 0;
    s0_dec("dup_limite", "monotona", mono);
    s0_dec("dup_limite", "hay_admitido", hay_lo);
    s0_dec("dup_limite", "hay_rechazo", hay_hi);
    if (hay_lo && hay_hi) {
        while (hi - lo > 1 && pasos < 40) {
            mid = lo + (hi - lo) / 2;
            r = dup_a(0, h, mid);
            pasos++;
            if (r == NADA)
                break;
            if (r == 0)
                lo = mid;
            else {
                hi = mid;
                rc_hi = r;
            }
        }
        s0_dec("dup_limite", "pasos", pasos);
        s0_hex("dup_limite", "max_admitido", lo);
        s0_hex("dup_limite", "primer_rechazo", hi);
        s0_dec("dup_limite", "rechazo_apiret", rc_hi);
    } else if (hay_hi) {
        s0_hex("dup_limite", "primer_rechazo_probado", hi);
        s0_dec("dup_limite", "rechazo_apiret", rc_hi);
    }
    s0_dec("dup_limite", "max_final", max_fh());
}

/* --- Variant CONSOLA (R3) --------------------------------------------------- */

static ULONG consola(void)
{
    static const char *const caso[3] = { "consola_h0", "consola_h1", "consola_h2" };
    ULONG h = NADA, accion, i, tipo, attr;
    APIRET rc;

    rc = DosOpen("OUT\\HERENCIA-CONSOLA.TXT", &h, &accion, 0, FILE_NORMAL,
                 OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                 OPEN_SHARE_DENYWRITE | OPEN_ACCESS_WRITEONLY, 0);
    if (rc != 0)
        return rc;
    s0_salida(h);
    s0_ini("HERENCIA");
    for (i = 0; i < 3; i++) {
        estado(caso[i], "estado", i);
        tipo = attr = NADA;
        rc = DosQueryHType(i, &tipo, &attr);
        s0_dec(caso[i], "htype", rc);
        if (rc == 0) {
            s0_hex(caso[i], "tipo", tipo);
            s0_hex(caso[i], "attr", attr);
        }
    }
    s0_dec("fin", "errorlevel", 0);
    DosClose(h);
    return 0;
}

/* --- Parent ---------------------------------------------------------------- */

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    const char *a = s0_args(e->linea);
    ULONG hb, hc, hf, hd, he, n, m, t, g0, g1, lista[4];
    char b[24];
    APIRET rc;

    if (a[0] == 'H' && a[1] == ' ')
        return hijo(a + 2, e->entorno);
    if (a[0] == 'C' && a[1] == 'O' && a[2] == 'N' && a[3] == 'S' && a[4] == 'O' && a[5] == 'L' && a[6] == 'A')
        return consola();
    s0_ini("HERENCIA");

    mapa_tomar("antes_a");
    ha = abrir(e->entorno, "HERENA.TMP", OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, &rc);
    s0_dec("abrir", "a", rc);
    mapa_tomar("tras_a");
    hb = abrir(e->entorno, "HERENB.TMP", OPEN_FLAGS_NOINHERIT | OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, &rc);
    s0_dec("abrir", "b", rc);
    mapa_tomar("tras_b");
    hc = abrir(e->entorno, "HERENC.TMP", OPEN_SHARE_DENYWRITE | OPEN_ACCESS_READWRITE, &rc);
    s0_dec("abrir", "c", rc);
    mapa_tomar("tras_c");
    hf = abrir(e->entorno, "HERENF.TMP", 0x6000u | OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, &rc);
    s0_dec("abrir", "f", rc);
    mapa_tomar("tras_f");
    s0_dec("abrir", "b_menos_a", hb - ha);
    s0_dec("abrir", "c_menos_a", hc - ha);
    s0_dec("abrir", "f_menos_a", hf - ha);
    mapa_escribir(ha);
    estado("abrir_a", "estado", ha);
    estado("abrir_b", "estado", hb);
    estado("abrir_c", "estado", hc);
    estado("abrir_f", "estado", hf);
    DosWrite(ha, "0123456789", 10, &n);
    DosWrite(hb, "abcdefghij", 10, &n);
    DosWrite(hc, "ABCDEFGHIJ", 10, &n);
    DosWrite(hf, "klmnopqrst", 10, &n);
    DosSetFilePtr(ha, 3, FILE_BEGIN, &n);
    DosSetFilePtr(hb, 3, FILE_BEGIN, &n);
    DosSetFilePtr(hc, 3, FILE_BEGIN, &n);
    DosSetFilePtr(hf, 3, FILE_BEGIN, &n);

    lista[0] = ha;
    lista[1] = hb;
    lista[2] = hc;
    lista[3] = hf;
    hijo_de("hijo1", lista, 4);
    s0_dec("hijo1", "pos_a_padre", posicion(ha, &rc));
    s0_dec("hijo1", "pos_b_padre", posicion(hb, &rc));

    s0_dec("setfh", "a_80", DosSetFHState(ha, OPEN_FLAGS_NOINHERIT));
    estado("setfh", "a_80_estado", ha);
    m = 0;
    DosQueryFHState(ha, &m);
    s0_dec("setfh", "a_modo_80", DosSetFHState(ha, m | OPEN_FLAGS_NOINHERIT));
    estado("setfh", "a_modo_80_estado", ha);
    s0_dec("setfh", "a_8000", DosSetFHState(ha, 0x8000u));
    estado("setfh", "a_8000_estado", ha);
    s0_dec("setfh", "a_100", DosSetFHState(ha, 0x100u));
    estado("setfh", "a_100_estado", ha);
    s0_dec("setfh", "a_80_otra", DosSetFHState(ha, OPEN_FLAGS_NOINHERIT));
    s0_dec("setfh", "b_0", DosSetFHState(hb, 0));
    estado("setfh", "b_0_estado", hb);
    s0_dec("setfh", "invalido", DosSetFHState(0x7FFF, 0));
    lista[1] = hb;
    hijo_de("setfh", lista, 2);

    t = 0xFFFFFFFFu;
    rc = DosDupHandle(ha, &t);
    s0_dec("dup", "apiret", rc);
    s0_dec("dup", "nuevo_menos_a", t - ha);
    estado("dup", "estado", t);
    DosSetFilePtr(t, 7, FILE_BEGIN, &n);
    s0_dec("dup", "pos_a", posicion(ha, &rc));
    s0_dec("dup", "cerrar", DosClose(t));
    estado("dup", "a_tras_cerrar", ha);

    t = hc;
    rc = DosDupHandle(hb, &t);
    s0_dec("dup_exacto", "apiret", rc);
    s0_dec("dup_exacto", "destino_igual", t == hc);
    estado("dup_exacto", "estado", hc);
    s0_dec("dup_exacto", "pos", posicion(hc, &rc));
    t = ha + 10;
    rc = DosDupHandle(hb, &t);
    s0_dec("dup_exacto", "libre_apiret", rc);
    s0_dec("dup_exacto", "libre_destino_menos_a", t - ha);
    if (rc == 0)
        DosClose(t);
    t = 0x10000u;
    s0_dec("dup_exacto", "grande_apiret", DosDupHandle(hb, &t));
    t = 0xFFFFFFFFu;
    s0_dec("dup_exacto", "origen_invalido", DosDupHandle(0x7FFF, &t));

    mapa_tomar("antes_d");
    hd = abrir(e->entorno, "HEREND.TMP", OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, &rc);
    s0_dec("abrir", "d_menos_a", hd - ha);
    mapa_tomar("tras_d");
    he = abrir(e->entorno, "HERENE.TMP", OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, &rc);
    s0_dec("abrir", "e_menos_a", he - ha);
    mapa_tomar("tras_e");
    mapa_escribir(ha);
    DosWrite(he, "ENTRADA", 7, &n);
    DosSetFilePtr(he, 0, FILE_BEGIN, &n);
    g0 = g1 = 0xFFFFFFFFu;
    DosDupHandle(0, &g0);
    DosDupHandle(1, &g1);
    t = 0;
    rc = DosDupHandle(he, &t);
    n = 1;
    m = DosDupHandle(hd, &n);
    t = NADA;
    lista[0] = DosQueryFHState(1, &t);
    lista[1] = t;
    {
        RESULTCODES r;

        s0_llenar(objeto, 0, sizeof objeto);
        r.codeTerminate = r.codeResult = NADA;
        lista[2] = DosExecPgm(objeto, sizeof objeto, EXEC_SYNC, "HERENCIA.EXE\0H eco\0", 0, &r, "HERENCIA.EXE");
        lista[3] = r.codeTerminate;
        t = 0;
        DosDupHandle(g0, &t);
        t = 1;
        DosDupHandle(g1, &t);
        DosClose(g0);
        DosClose(g1);
        s0_dec("redir", "dup0", rc);
        s0_dec("redir", "dup1", m);
        s0_dec("redir", "h1_estado", lista[0]);
        s0_hex("redir", "h1_modo", lista[1]);
        s0_dec("redir", "exec", lista[2]);
        s0_dec("redir", "terminate", lista[3]);
        s0_dec("redir", "result", r.codeResult);
    }
    DosSetFilePtr(hd, 0, FILE_BEGIN, &n);
    n = 0;
    s0_llenar(b, 0, sizeof b);
    rc = DosRead(hd, b, sizeof b, &n);
    s0_dec("redir", "leer", rc);
    s0_dec("redir", "bytes", n);
    s0_texto("redir", "contenido", b, n);
    estado("redir", "h1_restaurado", 1);

    dup_limite(hb);

    DosClose(ha);
    DosClose(hb);
    DosClose(hc);
    DosClose(hf);
    DosClose(hd);
    DosClose(he);
    DosDelete(s0_temporal(e->entorno, "HERENA.TMP"));
    DosDelete(s0_temporal(e->entorno, "HERENB.TMP"));
    DosDelete(s0_temporal(e->entorno, "HERENC.TMP"));
    DosDelete(s0_temporal(e->entorno, "HERENF.TMP"));
    DosDelete(s0_temporal(e->entorno, "HEREND.TMP"));
    DosDelete(s0_temporal(e->entorno, "HERENE.TMP"));
    return 0;
}
