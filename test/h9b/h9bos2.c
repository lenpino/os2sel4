/*
 * H9BOS2.EXE (Spec H9, «H9b», «Probe and manifest»; D-332, 1 and 5): the
 * OS/2 client of D-101 for the read-only FAT16 PFS. The same binary runs in
 * ArcaOS on copies of the H9 template (the oracle, R1) and in os2sel4 B
 * (R3). Built like the S0 probes by scripts/s0-build.sh, but on its own: it
 * links lib/inicio.asm and this file, not lib/s0.c, so that it imports only
 * DosOpen (273), DosRead (281), DosClose (257) and DosWrite (282) for its
 * work, and DosExit (234), which lib/inicio.asm calls at the end. Every
 * import has its row in docs/fuentes.md.
 *
 * One manifest line per case on standard output (handle 1):
 *
 *   H9B <id> name="<path>" chunk=<n> open=<apiret> action=<0x...>
 *       read=<apiret> reads=<n> close=<apiret> size=<n> sha256=<hex>
 *
 * (one line, wrapped here). open, read and close are the APIRET of the last
 * call of each kind; «-» when the call was not made. action is the ulAction
 * of DosOpen as returned (0xEEEEEEEE if DosOpen did not write it). reads
 * counts the DosRead calls, including the last one that returned 0 bytes.
 * size and sha256 cover the bytes read; with no read, «size=0» and the
 * SHA-256 of the empty message. Outcomes are observed, not decided in
 * advance (D-332, 5).
 *
 * Cases (the command line selects them by digit, for example «12346» or
 * «5»; with no argument, all six run in order):
 *   1  E:\H9A.TXT, E:\VARIOS.TXT and E:\NOMBRE-L.TXT, each read whole in
 *      reads of 512, 2047, 2048, 2049, 4097 and 65536 bytes (the clusters of
 *      the template have 2048 bytes; VARIOS.TXT has 11 of them).
 *   2  E:\h9a.txt, the known file named in lower case.
 *   3  E:\NOMBRE-LARGO-H9A.TXT (the long name of NOMBRE-L.TXT) and
 *      E:\FALTA.TXT (not in the template).
 *   4  E:\EA DATA. SF.
 *   5  E:\H9A.TXT opened for writing (OPEN_ACCESS_WRITEONLY), then closed.
 *      It never writes. In ArcaOS it runs only on a separate copy.
 *   6  F:\H9A.TXT, a letter without a volume.
 * Every open uses OPEN_ACTION_OPEN_IF_EXISTS with OPEN_ACTION_FAIL_IF_NEW,
 * OPEN_SHARE_DENYNONE and OPEN_FLAGS_FAIL_ON_ERROR, cbFile 0, FILE_NORMAL and
 * no extended attributes; reads 512 bytes at a time unless the case says
 * otherwise.
 *
 * The first line is «H9B inicio casos=<selection>» and the last one
 * «H9B fin lineas=<n>», so a truncated output is evident.
 */

#include "s0.h"
#include "h9bsha.h"

/* Rows «DosOpen, fsOpenFlags», «DosOpen, fsOpenMode» and «Constantes OPEN_*
 * del Toolkit 4.5» (S12 R0): cp1.inf toc:761 and toc:762, bsedos.h lines
 * 650-762. OPEN_ACTION_OPEN_IF_EXISTS, OPEN_SHARE_DENYNONE and FILE_NORMAL
 * come from s0.h. */
#define OPEN_ACTION_FAIL_IF_NEW 0x00u
#define OPEN_ACCESS_READONLY 0x00u
#define OPEN_ACCESS_WRITEONLY 0x01u
#define OPEN_FLAGS_FAIL_ON_ERROR 0x2000u

#define NADA 0xEEEEEEEEu    /* ulAction not written */
#define NO_HECHA 0xFFFFFFFFu /* call not made: printed as «-» */
#define TAM_BUF 65536u
#define LIMITE_LECTURA 0x100000u /* 1 MB: ends a read loop that never reaches the end */
#define LINEA_MAX 400u

static unsigned char buf[TAM_BUF];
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

static void escribir(void)
{
    ULONG escrito;

    poner('\r');
    poner('\n');
    DosWrite(1, linea, largo, &escrito);
    largo = 0;
    lineas++;
}

/* --- One case ---------------------------------------------------------------- */

/*
 * Opens ruta with the access given, reads it whole in pieces of trozo bytes
 * (trozo 0: no read) and closes it, then prints the manifest line.
 */
static void caso(const char *id, const char *ruta, ULONG acceso, ULONG trozo)
{
    ULONG h = NADA, accion = NADA, n, total = 0, lecturas = 0;
    ULONG rc_open, rc_read = NO_HECHA, rc_close = NO_HECHA;
    h9b_sha256 sha;
    unsigned char resumen[32];
    int i;

    h9b_sha256_ini(&sha);
    rc_open = DosOpen(ruta, &h, &accion, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS | OPEN_ACTION_FAIL_IF_NEW,
                      OPEN_FLAGS_FAIL_ON_ERROR | OPEN_SHARE_DENYNONE | acceso, 0);
    if (rc_open == 0) {
        if (trozo) {
            for (;;) {
                n = 0;
                rc_read = DosRead(h, buf, trozo, &n);
                lecturas++;
                if (rc_read != 0 || n == 0)
                    break;
                if (n > trozo)
                    n = trozo; /* never hash beyond the buffer */
                h9b_sha256_agregar(&sha, buf, n);
                total += n;
                if (total >= LIMITE_LECTURA)
                    break;
            }
        }
        rc_close = DosClose(h);
    }
    h9b_sha256_fin(&sha, resumen);

    poner_txt("H9B ");
    poner_txt(id);
    poner_txt(" name=");
    poner_ruta(ruta);
    poner_txt(" chunk=");
    poner_dec(trozo);
    poner_rc("open", rc_open);
    poner_txt(" action=");
    poner_hex8(accion);
    poner_rc("read", rc_read);
    poner_txt(" reads=");
    poner_dec(lecturas);
    poner_rc("close", rc_close);
    poner_txt(" size=");
    poner_dec(total);
    if (total >= LIMITE_LECTURA)
        poner_txt(" limit=1");
    poner_txt(" sha256=");
    for (i = 0; i < 32; i++) {
        poner(digitos[resumen[i] >> 4]);
        poner(digitos[resumen[i] & 0xF]);
    }
    escribir();
}

/* --- Cases 1 to 6 ------------------------------------------------------------- */

static void caso1(void)
{
    static const char *const archivos[] = { "E:\\H9A.TXT", "E:\\VARIOS.TXT", "E:\\NOMBRE-L.TXT" };
    static const char *const ids[] = { "1.h9a", "1.varios", "1.nombre_l" };
    static const ULONG trozos[] = { 512, 2047, 2048, 2049, 4097, 65536 };
    char id[24];
    ULONG a, t;

    for (a = 0; a < 3; a++) {
        for (t = 0; t < sizeof trozos / sizeof trozos[0]; t++) {
            /* "<id>.<chunk>" */
            const char *s = ids[a];
            char *d = id;
            char n[8];
            int k = 0;
            ULONG v = trozos[t];

            while (*s)
                *d++ = *s++;
            *d++ = '.';
            do {
                n[k++] = (char)('0' + v % 10);
                v /= 10;
            } while (v);
            while (k)
                *d++ = n[--k];
            *d = 0;
            caso(id, archivos[a], OPEN_ACCESS_READONLY, trozos[t]);
        }
    }
}

static void caso2(void)
{
    caso("2.minusculas", "E:\\h9a.txt", OPEN_ACCESS_READONLY, 512);
}

static void caso3(void)
{
    caso("3.nombre_largo", "E:\\NOMBRE-LARGO-H9A.TXT", OPEN_ACCESS_READONLY, 512);
    caso("3.falta", "E:\\FALTA.TXT", OPEN_ACCESS_READONLY, 512);
}

static void caso4(void)
{
    caso("4.ea_data_sf", "E:\\EA DATA. SF", OPEN_ACCESS_READONLY, 512);
}

static void caso5(void)
{
    caso("5.escritura", "E:\\H9A.TXT", OPEN_ACCESS_WRITEONLY, 0);
}

static void caso6(void)
{
    caso("6.sin_volumen", "F:\\H9A.TXT", OPEN_ACCESS_READONLY, 512);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    static void (*const casos[6])(void) = { caso1, caso2, caso3, caso4, caso5, caso6 };
    const char *args = e->linea;
    const char *p;
    int sel[6] = { 0, 0, 0, 0, 0, 0 };
    int i, alguno = 0;

    /* Command line: "<program>\0<arguments>\0" (D-37). */
    while (*args)
        args++;
    args++;
    while (*args == ' ')
        args++;
    for (p = args; *p; p++) {
        if (*p >= '1' && *p <= '6') {
            sel[*p - '1'] = 1;
            alguno = 1;
        }
    }
    if (!alguno)
        for (i = 0; i < 6; i++)
            sel[i] = 1;

    poner_txt("H9B inicio casos=");
    for (i = 0; i < 6; i++)
        if (sel[i])
            poner((char)('1' + i));
    escribir();
    for (i = 0; i < 6; i++)
        if (sel[i])
            casos[i]();
    poner_txt("H9B fin lineas=");
    poner_dec(lineas + 1);
    escribir();
    return 0;
}
