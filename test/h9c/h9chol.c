/*
 * H9CHOL.EXE (Spec H9, «H9c», R3, item 5; D-334, 16): the slack probe of the
 * second R2 report (docs/investigacion/h9/2026-12-14-h9c-r2/ronda-2/README.md,
 * section 8), for the ArcaOS session of R3 only. It imports DosQueryFSInfo
 * (278) and DosQueryFileInfo (279), which os2sel4 does not implement, so it
 * does not load in os2sel4; the os2sel4 side of the same steps is in
 * H9CR3.EXE (cases w.holgura_*). Rows «H9c R3: DosQueryFSInfo» and «H9c R3:
 * DosQueryFileInfo» of docs/fuentes.md. Run on its own copy of the H9
 * template as E:, with the output redirected to the system drive, because
 * E: ends full:  H9CHOL > C:\H9C-HOL.TXT
 *
 * Steps (one line each, «H9CHOL <step> …» on handle 1):
 *   1  E:\HOLGURA.TXT created and written with 100 bytes: one cluster with
 *      1948 bytes of slack.
 *   2  The free units (DosQueryFSInfo level 1); E:\LLENO.DAT created with
 *      cbFile = free units × bytes per unit; the free units again. If they
 *      are not 0, the line says lleno=0 and steps 3 and 4 are not run.
 *   3  E:\HOLGURA.TXT at 100, DosWrite of 1000 bytes: a growth inside the
 *      last cluster.
 *   4  At the end, DosWrite of 2000 bytes: a growth into a new cluster. With
 *      a full volume this is D-255 (1) in os2sel4 (the whole write does not
 *      fit: 0 and pcbActual 0), not the 112 of D-334 (14).
 *   5  E:\HOLGURA.TXT read back whole.
 * Before the DosWrite of steps 1, 3 and 4, pcbActual holds the sentinel
 * 0xEEEEEEEE. Each write line records the APIRET, pcbActual, the position
 * (DosSetFilePtr FILE_CURRENT 0), cbFile and cbFileAlloc (DosQueryFileInfo
 * level 1) and the free units. The first line is «H9CHOL inicio», the last
 * «H9CHOL fin lineas=<n>».
 */

#include "s0.h"
#include "h9bsha.h"

#define OPEN_ACTION_FAIL_IF_NEW 0x00u
#define OPEN_ACTION_FAIL_IF_EXISTS 0x00u
#define OPEN_FLAGS_FAIL_ON_ERROR 0x2000u
#define OPEN_ACCESS_READONLY 0x00u

/* Rows «H9c R3: DosQueryFSInfo» and «H9c R3: DosQueryFileInfo»: cp1.inf
 * toc:1191 to toc:1193 and toc:1166 to toc:1168; cp2.inf toc:349 and toc:268.
 * Declared here, not in s0.h, so that no other probe changes (D-293). */
#define FSIL_ALLOC 1u
#define FIL_STANDARD 1u
#define DISCO_E 5u   /* 1 is A:, 2 is B:, ... (toc:1192) */
APIRET __syscall DosQueryFSInfo(ULONG disknum, ULONG infolevel, void *pBuf, ULONG cbBuf);
APIRET __syscall DosQueryFileInfo(ULONG hf, ULONG ulInfoLevel, void *pInfo, ULONG cbInfoBuf);

#define NADA 0xEEEEEEEEu
#define NO_HECHA 0xFFFFFFFFu
#define LINEA_MAX 600u

#define MODO_RW (OPEN_FLAGS_FAIL_ON_ERROR | OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE)
#define MODO_R (OPEN_FLAGS_FAIL_ON_ERROR | OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY)
#define CREAR (OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_FAIL_IF_EXISTS)
#define ABRIR (OPEN_ACTION_OPEN_IF_EXISTS | OPEN_ACTION_FAIL_IF_NEW)

static unsigned char datos[2000];
static unsigned char lectura[4096];
static unsigned char fsa[20];   /* FSALLOCATE: 18 bytes (cp2.inf toc:349) */
static unsigned char fs3[24];   /* FILESTATUS3: 24 bytes (cp2.inf toc:268) */
static char linea[LINEA_MAX];
static ULONG largo;
static ULONG lineas;
static const char digitos[] = "0123456789abcdef";
static const char mayusculas[] = "0123456789ABCDEF";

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

static void poner_hex8(const char *campo, ULONG v)
{
    int n = 8;

    poner(' ');
    poner_txt(campo);
    poner_txt("=0x");
    while (n-- > 0)
        poner(mayusculas[(v >> (n * 4)) & 0xF]);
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

static ULONG le32(const unsigned char *p)
{
    return (ULONG)p[0] | (ULONG)p[1] << 8 | (ULONG)p[2] << 16 | (ULONG)p[3] << 24;
}

/* « fsinfo= unidades= libres= bytes_unidad=»; returns the free units, or NO_HECHA. */
static ULONG libres(ULONG *bytes_unidad)
{
    ULONG rc = DosQueryFSInfo(DISCO_E, FSIL_ALLOC, fsa, 18);
    ULONG bpu = le32(fsa + 4) * ((ULONG)fsa[16] | (ULONG)fsa[17] << 8);

    poner_num("fsinfo", rc);
    if (rc != 0) {
        *bytes_unidad = 0;
        return NO_HECHA;
    }
    poner_num("unidades", le32(fsa + 8));
    poner_num("libres", le32(fsa + 12));
    poner_num("bytes_unidad", bpu);
    *bytes_unidad = bpu;
    return le32(fsa + 12);
}

/* « fileinfo= cbfile= cbfilealloc=» */
static void tamano(ULONG h)
{
    ULONG rc = DosQueryFileInfo(h, FIL_STANDARD, fs3, sizeof fs3);

    poner_num("fileinfo", rc);
    poner_num("cbfile", rc == 0 ? le32(fs3 + 12) : NO_HECHA);
    poner_num("cbfilealloc", rc == 0 ? le32(fs3 + 16) : NO_HECHA);
}

/* One DosWrite with the sentinel, then the position, the size and the free units. */
static void escribir(const char *paso, ULONG h, ULONG n)
{
    ULONG pcb = NADA, pos = NO_HECHA, rc, rc_seek, bpu;

    rc = DosWrite(h, datos, n, &pcb);
    rc_seek = DosSetFilePtr(h, 0, FILE_CURRENT, &pos);
    poner_txt("H9CHOL ");
    poner_txt(paso);
    poner_num("asked", n);
    poner_num("write", rc);
    poner_hex8("pcb", pcb);
    poner_num("seek", rc_seek);
    poner_num("pos", pos);
    tamano(h);
    libres(&bpu);
    escribir_linea();
}

static ULONG abrir(const char *ruta, ULONG flags, ULONG modo, ULONG cb, ULONG *h)
{
    ULONG accion = NADA;

    *h = 0;
    return DosOpen(ruta, h, &accion, cb, FILE_NORMAL, flags, modo, 0);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG h, hl, rc, i, n, total = 0, rc_leer = NO_HECHA, pos, bpu = 0, libre, despues;
    h9b_sha256 sha;
    unsigned char resumen[32];

    (void)e;
    poner_txt("H9CHOL inicio");
    escribir_linea();
    for (i = 0; i < sizeof datos; i++)
        datos[i] = (unsigned char)((i * 7u + 3u + 5u * 31u) & 0xFFu);

    /* 1 */
    rc = abrir("E:\\HOLGURA.TXT", CREAR, MODO_RW, 0, &h);
    if (rc != 0) {
        poner_txt("H9CHOL 1.crear");
        poner_num("open", rc);
        escribir_linea();
        goto fin;
    }
    escribir("1.crear", h, 100u);

    /* 2 */
    poner_txt("H9CHOL 2.antes");
    libre = libres(&bpu);
    escribir_linea();
    rc = libre == NO_HECHA ? NO_HECHA : abrir("E:\\LLENO.DAT", CREAR, MODO_RW, libre * bpu, &hl);
    if (rc == 0)
        DosClose(hl);
    poner_txt("H9CHOL 2.lleno");
    poner_num("cbfile", libre == NO_HECHA ? NO_HECHA : libre * bpu);
    poner_num("open", rc);
    despues = libres(&bpu);
    poner_num("lleno", despues == 0);
    escribir_linea();
    if (despues != 0) {
        DosClose(h);
        goto fin;   /* «volume not full»: nothing more is concluded */
    }

    /* 3 and 4 (for os2sel4, step 4 is D-255, 1) */
    DosSetFilePtr(h, 100, FILE_BEGIN, &pos);
    escribir("3.dentro", h, 1000u);
    DosSetFilePtr(h, 0, FILE_END, &pos);
    escribir("4.fuera", h, 2000u);
    DosClose(h);

    /* 5 */
    h9b_sha256_ini(&sha);
    rc = abrir("E:\\HOLGURA.TXT", ABRIR, MODO_R, 0, &h);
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
    }
    h9b_sha256_fin(&sha, resumen);
    poner_txt("H9CHOL 5.lectura");
    poner_num("open", rc);
    poner_num("read", rc_leer);
    poner_num("size", total);
    poner_txt(" sha256=");
    for (i = 0; i < 32; i++) {
        poner(digitos[resumen[i] >> 4]);
        poner(digitos[resumen[i] & 0xF]);
    }
    escribir_linea();
fin:
    poner_txt("H9CHOL fin lineas=");
    poner_dec(lineas + 1);
    escribir_linea();
    return 0;
}
