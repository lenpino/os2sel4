/*
 * H9CR3.EXE (Spec H9, «H9c», R3; D-333, D-334): the OS/2 program of startup
 * of the image h9c (B only). It chooses what to run by what the volume E:
 * holds, because the startup list of servers.toml carries no arguments:
 *
 *   E:\CORRUPTO.TXT exists  disk X: a DosWrite over a corrupt chain (26).
 *   E:\LLENO.DAT exists     disk W: the DosWrite cases of item 3 of R3 and
 *                           the os2sel4 side of the slack probe (D-334, 16).
 *   E:\H9CA.TXT exists      boot 2 of the template: H9COS2.EXE v, which
 *                           reads back and writes nothing.
 *   otherwise               boot 1 of the template: H9COS2.EXE with no
 *                           argument (cases a to f, as in the ArcaOS oracle).
 *
 * H9COS2.EXE is the same binary that ran in ArcaOS in H9c R1 (D-293): this
 * program runs it as a child with DosExecPgm, EXEC_SYNC, with handle 1
 * inherited, so its lines «H9C …» reach COM1 unchanged.
 *
 * Every DosWrite of disks W and X goes through the monitor, the generated
 * DosWrite stub and the io.write demultiplexer of files (item 3 of R3).
 * pcbActual is set to the sentinel 0xEEEEEEEE before each call, so a line
 * shows whether DosWrite wrote it (D-128; D-334, 13 read as the LFS count).
 * One line per case on handle 1:
 *
 *   H9CR3 <id> name="<path>" open=<apiret> asked=<n> write=<apiret>
 *         pcb=0x<8 hex> seek=<apiret> pos=<n> close=<apiret>
 *         read=<apiret> size=<n> sha256=<hex>
 *
 * asked is cbWrite; pos is the ulNewPtr of DosSetFilePtr(FILE_CURRENT, 0)
 * right after the DosWrite; size and sha256 come from reading the file back
 * whole after the close. «-» stands for a call not made.
 * The first line is «H9CR3 inicio modo=<X|W|v|abcdef>»; the last one
 * «H9CR3 fin lineas=<n>» (H9COS2 lines are not counted).
 *
 * Cases of disk W (the host builds it with scripts/h9c.py, test/h9c/README.md):
 *   w.completa   E:\W1.TXT created, one DosWrite of 40 000 bytes (three
 *                chunks of the 16 KB window): complete.
 *   w.falla      E:\W2.TXT created, one DosWrite of 40 000 bytes whose third
 *                chunk starts with the mark that the injected failure of
 *                servers/files/disco.c refuses (OS2_FILES_FALLA_MARCA): 29.
 *   w.no_cabe    E:\W3.TXT created, 50 000 bytes with 20 clusters free:
 *                D-255 (1), 0 and pcbActual 0.
 *   w.tarde      E:\TARDE.TXT created, one DosWrite of 40 000 bytes; the
 *                injected lack of space of servers/files/disco.c answers
 *                NO_MEMORY to the growth of its third chunk (it stands for
 *                another writer that took the last cluster): 112.
 *   w.llenar     E:\L00.DAT, E:\L01.DAT, ... created with cbFile 2048 until
 *                DosOpen fails: the volume is then full.
 *   w.holgura_dentro, w.holgura_fuera  The slack probe of the second R2
 *                report, section 8, steps 3 and 4, on E:\HOLGURA.TXT (100
 *                bytes, written before w.llenar): 1000 bytes at 100, inside
 *                the last cluster; then 2000 bytes at the end, into a new one.
 * Case of disk X:
 *   x.corrupta   E:\CORRUPTO.TXT (40 bytes, a chain of three clusters) opened
 *                for writing; DosWrite of 100 bytes: 26, nothing written.
 */

#include "s0.h"
#include "h9bsha.h"

/* Rows «DosOpen, fsOpenFlags», «DosOpen, fsOpenMode» and «Constantes OPEN_*
 * del Toolkit 4.5» (S12 R0), as in h9cos2.c. */
#define OPEN_ACTION_FAIL_IF_NEW 0x00u
#define OPEN_ACTION_FAIL_IF_EXISTS 0x00u
#define OPEN_FLAGS_FAIL_ON_ERROR 0x2000u
#define OPEN_ACCESS_READONLY 0x00u

#define NADA 0xEEEEEEEEu     /* the sentinel of pcbActual */
#define NO_HECHA 0xFFFFFFFFu /* call not made: printed as «-» */
#define TAM 50000u
#define LINEA_MAX 600u
#define MAX_LLENAR 64u

#define MODO_RW (OPEN_FLAGS_FAIL_ON_ERROR | OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE)
#define MODO_R (OPEN_FLAGS_FAIL_ON_ERROR | OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY)
#define CREAR (OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_FAIL_IF_EXISTS)
#define ABRIR (OPEN_ACTION_OPEN_IF_EXISTS | OPEN_ACTION_FAIL_IF_NEW)

/* The mark of the injected failure (servers/files/disco.c, falla_marca). */
static const char marca[16] = { 'H', '9', 'C', '-', 'F', 'A', 'L', 'L', 'A', '-', 'D', 'I', 'S', 'C', 'O', '!' };

static unsigned char datos[TAM];
static unsigned char lectura[4096];
static char linea[LINEA_MAX];
static ULONG largo;
static ULONG lineas;
static const char digitos[] = "0123456789abcdef";
static const char mayusculas[] = "0123456789ABCDEF";

/* --- Output, as h9cos2.c ---------------------------------------------------- */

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

static void poner_hex8(const char *campo, ULONG v)
{
    int n = 8;

    poner(' ');
    poner_txt(campo);
    poner_txt("=0x");
    while (n-- > 0)
        poner(mayusculas[(v >> (n * 4)) & 0xF]);
}

static void poner_num(const char *campo, ULONG v)
{
    poner(' ');
    poner_txt(campo);
    poner('=');
    if (v == NO_HECHA)
        poner('-');
    else
        poner_dec(v);
}

static void poner_ruta(const char *s)
{
    poner_txt(" name=\"");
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

static void escribir_linea(void)
{
    ULONG n = 0;

    linea[largo++] = '\r';
    linea[largo++] = '\n';
    DosWrite(1, linea, largo, &n);
    largo = 0;
    lineas++;
}

/* --- Files -------------------------------------------------------------------- */

/* The content of the cases: byte i of file k. */
static void llenar(ULONG k, ULONG n)
{
    ULONG i;

    for (i = 0; i < n; i++)
        datos[i] = (unsigned char)((i * 7u + 3u + k * 31u) & 0xFFu);
}

static ULONG abrir(const char *ruta, ULONG flags, ULONG modo, ULONG cb, ULONG *h)
{
    ULONG accion = NADA;

    *h = 0;
    return DosOpen(ruta, h, &accion, cb, FILE_NORMAL, flags, modo, 0);
}

/* Reads ruta back whole: « read= size= sha256=». */
static void releer(const char *ruta)
{
    ULONG h, rc, n, total = 0, rc_leer = NO_HECHA;
    h9b_sha256 sha;
    unsigned char resumen[32];
    int i;

    h9b_sha256_ini(&sha);
    rc = abrir(ruta, ABRIR, MODO_R, 0, &h);
    if (rc == 0) {
        for (;;) {
            n = 0;
            rc_leer = DosRead(h, lectura, sizeof lectura, &n);
            if (rc_leer != 0 || n == 0)
                break;
            h9b_sha256_agregar(&sha, lectura, n);
            total += n;
        }
        DosClose(h);
    } else {
        rc_leer = rc;
    }
    h9b_sha256_fin(&sha, resumen);
    poner_num("read", rc_leer);
    poner_num("size", total);
    poner_txt(" sha256=");
    for (i = 0; i < 32; i++) {
        poner(digitos[resumen[i] >> 4]);
        poner(digitos[resumen[i] & 0xF]);
    }
}

/*
 * One DosWrite of n bytes of datos on the open handle h, with the sentinel in
 * pcbActual, then DosSetFilePtr(FILE_CURRENT, 0): « asked= write= pcb= seek= pos=».
 */
static void escribir(ULONG h, ULONG n)
{
    ULONG pcb = NADA, pos = NO_HECHA, rc, rc_seek;

    rc = DosWrite(h, datos, n, &pcb);
    rc_seek = DosSetFilePtr(h, 0, FILE_CURRENT, &pos);
    poner_num("asked", n);
    poner_num("write", rc);
    poner_hex8("pcb", pcb);
    poner_num("seek", rc_seek);
    poner_num("pos", pos);
}

/* A case: open ruta (flags), seek to desde if it is not 0, write n bytes, close, read back. */
static void caso(const char *id, const char *ruta, ULONG flags, ULONG desde, ULONG n)
{
    ULONG h, rc, rc_close = NO_HECHA, pos;

    poner_txt("H9CR3 ");
    poner_txt(id);
    poner_ruta(ruta);
    rc = abrir(ruta, flags, MODO_RW, 0, &h);
    poner_num("open", rc);
    if (rc == 0) {
        if (desde == NO_HECHA)
            DosSetFilePtr(h, 0, FILE_END, &pos);   /* NO_HECHA here: «at the end» */
        else if (desde != 0)
            DosSetFilePtr(h, (long)desde, FILE_BEGIN, &pos);
        escribir(h, n);
        rc_close = DosClose(h);
    }
    poner_num("close", rc_close);
    releer(ruta);
    escribir_linea();
}

/* --- Modes ------------------------------------------------------------------------ */

static void modo_w(void)
{
    static char nombre[] = "E:\\L00.DAT";
    ULONG h, rc, k, n = 0;

    llenar(1, 40000u);
    caso("w.completa", "E:\\W1.TXT", CREAR, 0, 40000u);
    llenar(2, 40000u);
    for (k = 0; k < sizeof marca; k++)
        datos[32768u + k] = (unsigned char)marca[k];
    caso("w.falla", "E:\\W2.TXT", CREAR, 0, 40000u);
    llenar(3, 50000u);
    caso("w.no_cabe", "E:\\W3.TXT", CREAR, 0, 50000u);
    llenar(4, 40000u);
    caso("w.tarde", "E:\\TARDE.TXT", CREAR, 0, 40000u);

    /* The slack probe (second R2 report, section 8), os2sel4 side. */
    llenar(5, 100u);
    caso("w.holgura_crear", "E:\\HOLGURA.TXT", CREAR, 0, 100u);
    for (k = 0; k < MAX_LLENAR; k++) {
        nombre[4] = (char)('0' + k / 10);
        nombre[5] = (char)('0' + k % 10);
        rc = abrir(nombre, CREAR, MODO_RW, 2048u, &h);
        if (rc != 0)
            break;
        DosClose(h);
        n++;
    }
    poner_txt("H9CR3 w.llenar");
    poner_num("creados", n);
    poner_num("ultimo", rc);
    escribir_linea();
    llenar(5, 2000u);   /* the content of H9CHOL.EXE */
    caso("w.holgura_dentro", "E:\\HOLGURA.TXT", ABRIR, 100u, 1000u);
    caso("w.holgura_fuera", "E:\\HOLGURA.TXT", ABRIR, NO_HECHA, 2000u);
}

static void modo_x(void)
{
    llenar(7, 100u);
    caso("x.corrupta", "E:\\CORRUPTO.TXT", ABRIR, 0, 100u);
}

static ULONG existe(const char *ruta)
{
    ULONG h, rc = abrir(ruta, ABRIR, MODO_R, 0, &h);

    if (rc == 0)
        DosClose(h);
    return rc == 0;
}

/* H9COS2.EXE as a child, EXEC_SYNC, handle 1 inherited (as XCLANZA.EXE, Spec H7b). */
static void hijo(const char *arg)
{
    static char objeto[64];
    static const char exe[] = "H9COS2.EXE";
    char args[32];
    const char *p;
    RESULTCODES r;
    ULONG k = 0, rc;

    for (p = exe; *p;)
        args[k++] = *p++;
    args[k++] = 0;
    for (p = arg; *p;)
        args[k++] = *p++;
    args[k++] = 0;
    args[k] = 0;
    r.codeTerminate = r.codeResult = NADA;
    rc = DosExecPgm(objeto, sizeof objeto, EXEC_SYNC, args, 0, &r, exe);
    poner_txt("H9CR3 hijo");
    poner_num("exec", rc);
    poner_num("terminate", r.codeTerminate);
    poner_num("result", r.codeResult);
    escribir_linea();
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    const char *modo;

    (void)e;
    if (existe("E:\\CORRUPTO.TXT"))
        modo = "X";
    else if (existe("E:\\LLENO.DAT"))
        modo = "W";
    else if (existe("E:\\H9CA.TXT"))
        modo = "v";
    else
        modo = "abcdef";
    poner_txt("H9CR3 inicio modo=");
    poner_txt(modo);
    escribir_linea();
    if (modo[0] == 'X')
        modo_x();
    else if (modo[0] == 'W')
        modo_w();
    else if (modo[0] == 'v')
        hijo("v");
    else
        hijo("");
    poner_txt("H9CR3 fin lineas=");
    poner_dec(lineas + 1);
    escribir_linea();
    return 0;
}
