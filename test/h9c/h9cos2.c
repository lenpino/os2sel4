/*
 * H9COS2.EXE (Spec H9, «H9c», R1; D-333, 4 and 9): the OS/2 client of D-101
 * for writing on the FAT16 volume. The same binary runs in ArcaOS on copies
 * of the H9 template (the oracle, R1) and in os2sel4 B (R3). Built like
 * H9BOS2.EXE by scripts/s0-build.sh: it links lib/inicio.asm, this file and
 * test/h9b/h9bsha.c, not lib/s0.c, so that it imports only DosOpen (273),
 * DosWrite (282), DosSetFilePtr (256), DosResetBuffer (254), DosRead (281)
 * and DosClose (257), plus DosExit (234), which lib/inicio.asm calls at the
 * end. Every import has its row in docs/fuentes.md.
 *
 * Two kinds of manifest line on standard output (handle 1), each one line:
 *
 *   H9C <id> name="<path>" open=<apiret> action=<0x...> cbfile=<n>
 *       writes=<n> write=<apiret> written=<n> short=<n> seeks=<n>
 *       seek=<apiret> pos=<n> reset=<apiret> close=<apiret>
 *       expected=<n> sha256=<hex>
 *
 *   H9C <id> name="<path>" chunk=<n> open=<apiret> action=<0x...>
 *       read=<apiret> reads=<n> close=<apiret> size=<n> zeros=<n>
 *       sha256=<hex>
 *
 * The first kind opens (creates or replaces) and writes. writes counts the
 * DosWrite calls, write is the APIRET of the last one, written adds their
 * pcbActual and short counts the calls whose pcbActual was below the bytes
 * asked for. seek and pos are the APIRET and the ulNewPtr of the last
 * DosSetFilePtr. expected and sha256 describe the content the file should
 * have if every write took effect as asked: the program keeps a model of
 * the file and hashes it. The second kind reads a file whole, like
 * H9BOS2.EXE; zeros counts the bytes read that were 0. «-» stands for a
 * call not made; action is 0xEEEEEEEE if DosOpen did not write it.
 * Outcomes are observed, not decided in advance (D-333, 4).
 *
 * Cases, selected by letter on the command line («abcdef», «g», «h», «v»;
 * with no argument, «abcdef»):
 *   a  E:\H9CA.TXT created, written in pieces of 1, 511, 512, 2047, 2048,
 *      2049 and 4097 bytes (11 265 bytes, six clusters of 2048), then
 *      DosSetFilePtr to 3000 and 1500 bytes overwritten across a cluster
 *      boundary, DosSetFilePtr to the end, DosResetBuffer, close, and the
 *      file read back whole.
 *   b  E:\h9cb.txt created in lower case and written (10 bytes), read back
 *      under the lower-case and the upper-case name.
 *   c  E:\NOMBRE-LARGO-H9C.TXT, a name outside 8.3, created; written and read
 *      back only if the creation succeeds.
 *   d  E:\H9CD.TXT created with cbFile 5000 and no write, then read back.
 *   e  E:\VARIOS.TXT (22 400 bytes) replaced by 100 bytes, and
 *      E:\NOMBRE-L.TXT (42 bytes, with extended attributes) replaced by 30
 *      bytes; both read back.
 *   f  The unconfirmed choices of lib/files/fat16.c (row «H9b R2: rules of
 *      lib/files/fat16.c» of docs/fuentes.md): a name with two dots, an
 *      empty extension, an empty main part, an illegal byte in a name
 *      outside 8.3 (twelve characters and sixteen), each looked up and then
 *      created; and E:\H9CDIR, a subdirectory that the session creates with
 *      MD before the program, opened as a file and opened with creation.
 *   g  The root directory filled: E:\G0000.TXT, E:\G0001.TXT, ... created
 *      empty until DosOpen fails (at most 1000); then G0000.TXT read back.
 *      Runs only on its own copy.
 *   h  E:\H9A.TXT read whole in pieces of 512 and 65 536 bytes: on the
 *      crafted copy its cluster chain is longer than its size.
 *   v  Read back, writing nothing: every file that a to f create or
 *      replace, and E:\H9A.TXT. For a second boot.
 *
 * The first line is «H9C inicio casos=<selection>» and the last one
 * «H9C fin lineas=<n>», so a truncated output is evident.
 */

#include "s0.h"
#include "h9bsha.h"

/* Rows «DosOpen, fsOpenFlags», «DosOpen, fsOpenMode» and «Constantes OPEN_*
 * del Toolkit 4.5» (S12 R0): cp1.inf toc:761 and toc:762, bsedos.h lines
 * 650-762. The other OPEN_* values, FILE_NORMAL and FILE_BEGIN, FILE_CURRENT
 * and FILE_END come from s0.h. */
#define OPEN_ACTION_FAIL_IF_NEW 0x00u
#define OPEN_ACTION_FAIL_IF_EXISTS 0x00u
#define OPEN_FLAGS_FAIL_ON_ERROR 0x2000u

/* Rows «Nombres de las 11 importaciones» (ordinal 254) and «Firmas de las
 * 11 APIs» (DosResetBuffer, pp. 153-154). Declared here, not in s0.h, so
 * that the other probes do not change (D-293). */
APIRET __syscall DosResetBuffer(ULONG hFile);

#define NADA 0xEEEEEEEEu    /* ulAction not written */
#define NO_HECHA 0xFFFFFFFFu /* call not made: printed as «-» */
#define TAM_BUF 65536u
#define TAM_MODELO 16384u
#define LIMITE_LECTURA 0x100000u /* 1 MB: ends a read loop that never reaches the end */
#define LINEA_MAX 512u
#define MAX_RAIZ 1000u

#define MODO_RW (OPEN_FLAGS_FAIL_ON_ERROR | OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE)
#define MODO_R (OPEN_FLAGS_FAIL_ON_ERROR | OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY)
#define CREAR (OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_FAIL_IF_EXISTS)
#define REEMPLAZAR (OPEN_ACTION_REPLACE_IF_EXISTS | OPEN_ACTION_FAIL_IF_NEW)
#define ABRIR (OPEN_ACTION_OPEN_IF_EXISTS | OPEN_ACTION_FAIL_IF_NEW)

static unsigned char buf[TAM_BUF];
static unsigned char modelo[TAM_MODELO];
static unsigned char fuente[TAM_MODELO];
static char linea[LINEA_MAX];
static ULONG largo;
static ULONG lineas;
static const char digitos[] = "0123456789abcdef";   /* sha256, as shasum */
static const char mayusculas[] = "0123456789ABCDEF"; /* action and \xHH, as lib/s0.c */

/* --- Output ---------------------------------------------------------------- */

static void poner(char c)
{
    if (largo < LINEA_MAX - 2)
        linea[largo++] = c;
}

static void poner_txt(const char *s)
{
    while (*s)
        poner(*s++);
}

static void poner_dec(ULONG v)
{
    char t[10];
    int n = 0;

    do {
        t[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    while (n)
        poner(t[--n]);
}

static void poner_hex8(ULONG v)
{
    int n = 8;

    poner('0');
    poner('x');
    while (n-- > 0)
        poner(mayusculas[(v >> (n * 4)) & 0xF]);
}

/* « <campo>=<n>» */
static void poner_num(const char *campo, ULONG v)
{
    poner(' ');
    poner_txt(campo);
    poner('=');
    poner_dec(v);
}

/* APIRET in decimal, or «-» for a call not made. */
static void poner_rc(const char *campo, ULONG rc)
{
    poner(' ');
    poner_txt(campo);
    poner('=');
    if (rc == NO_HECHA)
        poner('-');
    else
        poner_dec(rc);
}

/* A path in quotes: printable ASCII as is, '"', '\' and the rest as \xHH
 * (the escaping of lib/s0.c, so «\» reads «\x5C»). */
static void poner_ruta(const char *s)
{
    poner('"');
    while (*s) {
        UCHAR c = (UCHAR)*s++;
        if (c >= 0x20 && c < 0x7F && c != '"' && c != '\\') {
            poner((char)c);
        } else {
            poner('\\');
            poner('x');
            poner(mayusculas[c >> 4]);
            poner(mayusculas[c & 0xF]);
        }
    }
    poner('"');
}

static void poner_sha(const unsigned char resumen[32])
{
    int i;

    poner_txt(" sha256=");
    for (i = 0; i < 32; i++) {
        poner(digitos[resumen[i] >> 4]);
        poner(digitos[resumen[i] & 0xF]);
    }
}

static void poner_inicio(const char *id, const char *ruta)
{
    poner_txt("H9C ");
    poner_txt(id);
    poner_txt(" name=");
    poner_ruta(ruta);
}

static void escribir_linea(void)
{
    ULONG escrito;

    poner('\r');
    poner('\n');
    DosWrite(1, linea, largo, &escrito);
    largo = 0;
    lineas++;
}

/* --- Reading a file whole ----------------------------------------------------- */

/* Opens ruta for reading, reads it whole in pieces of trozo bytes, closes
 * it and prints a line of the second kind. */
static void leer(const char *id, const char *ruta, ULONG trozo)
{
    ULONG h = NADA, accion = NADA, n, i, total = 0, lecturas = 0, ceros = 0;
    ULONG rc_open, rc_read = NO_HECHA, rc_close = NO_HECHA;
    h9b_sha256 sha;
    unsigned char resumen[32];

    h9b_sha256_ini(&sha);
    rc_open = DosOpen(ruta, &h, &accion, 0, FILE_NORMAL, ABRIR, MODO_R, 0);
    if (rc_open == 0) {
        for (;;) {
            n = 0;
            rc_read = DosRead(h, buf, trozo, &n);
            lecturas++;
            if (rc_read != 0 || n == 0)
                break;
            if (n > trozo)
                n = trozo; /* never hash beyond the buffer */
            for (i = 0; i < n; i++)
                if (buf[i] == 0)
                    ceros++;
            h9b_sha256_agregar(&sha, buf, n);
            total += n;
            if (total >= LIMITE_LECTURA)
                break;
        }
        rc_close = DosClose(h);
    }
    h9b_sha256_fin(&sha, resumen);

    poner_inicio(id, ruta);
    poner_num("chunk", trozo);
    poner_rc("open", rc_open);
    poner_txt(" action=");
    poner_hex8(accion);
    poner_rc("read", rc_read);
    poner_num("reads", lecturas);
    poner_rc("close", rc_close);
    poner_num("size", total);
    if (total >= LIMITE_LECTURA)
        poner_txt(" limit=1");
    poner_num("zeros", ceros);
    poner_sha(resumen);
    escribir_linea();
}

/* --- Writing: one open, a sequence of operations, one line --------------------- */

static struct {
    ULONG h, accion, cb;
    ULONG rc_open, rc_write, rc_seek, rc_reset, rc_close;
    ULONG escrituras, escrito, cortas, busquedas, pos;
    ULONG modelo_largo, modelo_pos; /* the file as it should be */
} w;

static ULONG w_abrir(const char *ruta, ULONG accion, ULONG cb)
{
    w.h = NADA;
    w.accion = NADA;
    w.cb = cb;
    w.rc_write = w.rc_seek = w.rc_reset = w.rc_close = NO_HECHA;
    w.escrituras = w.escrito = w.cortas = w.busquedas = 0;
    w.pos = 0;
    /* A created or replaced file starts with cbFile bytes; their content is
     * what the case observes, so the model holds zeros there only as a
     * placeholder (case d does not write). */
    w.modelo_largo = cb <= TAM_MODELO ? cb : TAM_MODELO;
    w.modelo_pos = 0;
    {
        ULONG i;
        for (i = 0; i < w.modelo_largo; i++)
            modelo[i] = 0;
    }
    w.rc_open = DosOpen(ruta, &w.h, &w.accion, cb, FILE_NORMAL, accion, MODO_RW, 0);
    return w.rc_open;
}

/* Writes n bytes of fuente starting at desde, and the model follows. */
static void w_escribir(ULONG desde, ULONG n)
{
    ULONG hecho = 0, i;

    w.rc_write = DosWrite(w.h, fuente + desde, n, &hecho);
    w.escrituras++;
    w.escrito += hecho;
    if (hecho < n)
        w.cortas++;
    for (i = 0; i < n && w.modelo_pos < TAM_MODELO; i++)
        modelo[w.modelo_pos++] = fuente[desde + i];
    if (w.modelo_pos > w.modelo_largo)
        w.modelo_largo = w.modelo_pos;
}

static void w_buscar(long ib, ULONG metodo)
{
    ULONG nueva = NADA;

    w.rc_seek = DosSetFilePtr(w.h, ib, metodo, &nueva);
    w.busquedas++;
    w.pos = nueva;
    if (metodo == FILE_BEGIN)
        w.modelo_pos = (ULONG)ib;
    else if (metodo == FILE_CURRENT)
        w.modelo_pos += (ULONG)ib;
    else
        w.modelo_pos = w.modelo_largo + (ULONG)ib;
}

static void w_cerrar(void)
{
    w.rc_close = DosClose(w.h);
}

/* Prints a line of the first kind. */
static void w_linea(const char *id, const char *ruta)
{
    h9b_sha256 sha;
    unsigned char resumen[32];

    h9b_sha256_ini(&sha);
    h9b_sha256_agregar(&sha, modelo, w.modelo_largo);
    h9b_sha256_fin(&sha, resumen);

    poner_inicio(id, ruta);
    poner_rc("open", w.rc_open);
    poner_txt(" action=");
    poner_hex8(w.accion);
    poner_num("cbfile", w.cb);
    poner_num("writes", w.escrituras);
    poner_rc("write", w.rc_write);
    poner_num("written", w.escrito);
    poner_num("short", w.cortas);
    poner_num("seeks", w.busquedas);
    poner_rc("seek", w.rc_seek);
    if (w.busquedas)
        poner_num("pos", w.pos);
    else
        poner_txt(" pos=-");
    poner_rc("reset", w.rc_reset);
    poner_rc("close", w.rc_close);
    poner_num("expected", w.modelo_largo);
    poner_sha(resumen);
    escribir_linea();
}

/* Creates or replaces ruta with the given open action, writes n bytes of
 * fuente (if it opened), closes and prints the line. */
static void crear_simple(const char *id, const char *ruta, ULONG accion, ULONG n)
{
    if (w_abrir(ruta, accion, 0) == 0) {
        if (n)
            w_escribir(0, n);
        w_cerrar();
    }
    w_linea(id, ruta);
}

/* --- Content -------------------------------------------------------------------- */

/* Upper-case letters with a line feed every 64 bytes; the overwrite of case
 * a uses lower case, so that a misplaced overwrite shows in the image. */
static void llenar(unsigned char base)
{
    ULONG i;

    for (i = 0; i < TAM_MODELO; i++)
        fuente[i] = (unsigned char)(i % 64 == 63 ? '\n' : base + i % 26);
}

/* --- Cases ------------------------------------------------------------------------ */

static void caso_a(void)
{
    static const ULONG trozos[] = { 1, 511, 512, 2047, 2048, 2049, 4097 };
    static const char ruta[] = "E:\\H9CA.TXT";
    ULONG t, desde = 0;

    llenar('A');
    if (w_abrir(ruta, CREAR, 0) == 0) {
        for (t = 0; t < sizeof trozos / sizeof trozos[0]; t++) {
            w_escribir(desde, trozos[t]);
            desde += trozos[t];
        }
        /* Overwrite 1500 bytes from 3000: bytes 3000 to 4499 cross the
         * boundary of the second and third clusters (4096). */
        w_buscar(3000, FILE_BEGIN);
        llenar('a');
        w_escribir(3000, 1500);
        w_buscar(0, FILE_END);
        w.rc_reset = DosResetBuffer(w.h);
        w_cerrar();
    }
    w_linea("a.escritura", ruta);
    leer("a.lectura", ruta, 512);
}

static void caso_b(void)
{
    llenar('b');
    crear_simple("b.minusculas", "E:\\h9cb.txt", CREAR, 10);
    leer("b.lectura_minusculas", "E:\\h9cb.txt", 512);
    leer("b.lectura_mayusculas", "E:\\H9CB.TXT", 512);
}

static void caso_c(void)
{
    static const char ruta[] = "E:\\NOMBRE-LARGO-H9C.TXT";

    llenar('C');
    crear_simple("c.nombre_largo", ruta, CREAR, 20);
    if (w.rc_open == 0)
        leer("c.lectura", ruta, 512);
}

static void caso_d(void)
{
    static const char ruta[] = "E:\\H9CD.TXT";

    if (w_abrir(ruta, CREAR, 5000) == 0)
        w_cerrar();
    w_linea("d.cbfile", ruta);
    leer("d.lectura", ruta, 512);
}

static void caso_e(void)
{
    llenar('e');
    crear_simple("e.reemplazo_varios", "E:\\VARIOS.TXT", REEMPLAZAR, 100);
    leer("e.lectura_varios", "E:\\VARIOS.TXT", 512);
    llenar('n');
    crear_simple("e.reemplazo_nombre_l", "E:\\NOMBRE-L.TXT", REEMPLAZAR, 30);
    leer("e.lectura_nombre_l", "E:\\NOMBRE-L.TXT", 512);
}

static void caso_f(void)
{
    static const char *const rutas[] = {
        "E:\\A.B.TXT",            /* two dots */
        "E:\\VACIA.",             /* empty extension */
        "E:\\.TXT",               /* empty main part */
        "E:\\ABCDEFG+H.TX",       /* illegal byte, twelve characters, main part of 9 */
        "E:\\NOMBRE+LARGO.TXT",   /* illegal byte, sixteen characters */
    };
    static const char *const ids[] = { "f.dos_puntos", "f.ext_vacia", "f.base_vacia", "f.ilegal_12",
                                       "f.ilegal_16" };
    char id[32];
    ULONG k;

    for (k = 0; k < sizeof rutas / sizeof rutas[0]; k++) {
        const char *s = ids[k];
        char *d = id;
        const char *suf;

        /* "<id>.buscar": the lookup of a name that does not exist. */
        while (*s)
            *d++ = *s++;
        for (suf = ".buscar"; *suf; )
            *d++ = *suf++;
        *d = 0;
        leer(id, rutas[k], 512);
        /* "<id>.crear": the creation, without writing. */
        d -= 7;
        for (suf = ".crear"; *suf; )
            *d++ = *suf++;
        *d = 0;
        crear_simple(id, rutas[k], CREAR, 0);
    }
    /* The subdirectory made by MD before the program: opened as a file, then
     * opened with creation allowed (the name exists as a directory). */
    leer("f.subdir.abrir", "E:\\H9CDIR", 512);
    crear_simple("f.subdir.crear", "E:\\H9CDIR", OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_OPEN_IF_EXISTS, 0);
}

static void caso_g(void)
{
    static char ruta[] = "E:\\G0000.TXT";
    ULONG i, rc = NO_HECHA, h, accion = NADA, cierres_fallidos = 0, creados = 0;

    for (i = 0; i < MAX_RAIZ; i++) {
        ruta[4] = (char)('0' + i / 1000 % 10);
        ruta[5] = (char)('0' + i / 100 % 10);
        ruta[6] = (char)('0' + i / 10 % 10);
        ruta[7] = (char)('0' + i % 10);
        h = NADA;
        accion = NADA;
        rc = DosOpen(ruta, &h, &accion, 0, FILE_NORMAL, CREAR, MODO_RW, 0);
        if (rc != 0)
            break;
        creados++;
        if (DosClose(h) != 0)
            cierres_fallidos++;
    }
    /* The name of the attempt that failed (or the last one tried). */
    poner_inicio("g.raiz_llena", ruta);
    poner_num("created", creados);
    poner_rc("open", rc);
    poner_txt(" action=");
    poner_hex8(accion);
    poner_num("closefail", cierres_fallidos);
    escribir_linea();
    /* The same name again: is the answer stable? */
    crear_simple("g.repetido", ruta, CREAR, 0);
    leer("g.lectura_g0000", "E:\\G0000.TXT", 512);
}

static void caso_h(void)
{
    leer("h.h9a.512", "E:\\H9A.TXT", 512);
    leer("h.h9a.65536", "E:\\H9A.TXT", 65536);
}

static void caso_v(void)
{
    static const char *const rutas[] = {
        "E:\\H9CA.TXT", "E:\\h9cb.txt", "E:\\H9CB.TXT", "E:\\NOMBRE-LARGO-H9C.TXT", "E:\\H9CD.TXT",
        "E:\\VARIOS.TXT", "E:\\NOMBRE-L.TXT", "E:\\A.B.TXT", "E:\\VACIA.", "E:\\VACIA", "E:\\.TXT",
        "E:\\ABCDEFG+H.TX", "E:\\NOMBRE+LARGO.TXT", "E:\\H9CDIR", "E:\\H9A.TXT",
    };
    static const char *const ids[] = {
        "v.h9ca", "v.h9cb_minusculas", "v.h9cb_mayusculas", "v.nombre_largo", "v.h9cd",
        "v.varios", "v.nombre_l", "v.dos_puntos", "v.ext_vacia", "v.sin_punto", "v.base_vacia",
        "v.ilegal_12", "v.ilegal_16", "v.subdir", "v.h9a",
    };
    ULONG k;

    for (k = 0; k < sizeof rutas / sizeof rutas[0]; k++)
        leer(ids[k], rutas[k], 512);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    static const char letras[] = "abcdefghv";
    static void (*const casos[9])(void) = { caso_a, caso_b, caso_c, caso_d, caso_e,
                                            caso_f, caso_g, caso_h, caso_v };
    const char *args = e->linea;
    const char *p;
    int sel[9] = { 0, 0, 0, 0, 0, 0, 0, 0, 0 };
    int i, alguno = 0;

    /* Command line: "<program>\0<arguments>\0" (D-37). */
    while (*args)
        args++;
    args++;
    for (p = args; *p; p++) {
        for (i = 0; i < 9; i++) {
            if (*p == letras[i]) {
                sel[i] = 1;
                alguno = 1;
            }
        }
    }
    if (!alguno)
        for (i = 0; i < 6; i++)
            sel[i] = 1;

    poner_txt("H9C inicio casos=");
    for (i = 0; i < 9; i++)
        if (sel[i])
            poner(letras[i]);
    escribir_linea();
    for (i = 0; i < 9; i++)
        if (sel[i])
            casos[i]();
    poner_txt("H9C fin lineas=");
    poner_dec(lineas + 1);
    escribir_linea();
    return 0;
}
