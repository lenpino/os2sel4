/*
 * H10BI.EXE (Spec H10, H10b; D-344, 7, «an integrated test»): the guest of
 * the image h10bi, run once per boot by the startup list from the bootfs, on
 * a disk whose subdirectories ArcaOS prepared (creating directories is out of
 * H10b): E:\H10I\DATOS with VIEJO.TXT, and E:\H10I\PROG with H10KID.EXE
 * (test/h10bi/README.md, the instructions of the ArcaOS session). The image
 * maps the letters of D-288, so E: is the FAT16 volume.
 *
 * Every boot makes E: the current drive and \H10I\DATOS its current
 * directory, lists it with DosFindFirst and works only with relative names.
 * Boot 1 (NUEVO.TXT does not exist yet):
 *   nuevo   creates NUEVO.TXT with NUEVO_LEN bytes of a pattern (two
 *           clusters of 2048 bytes);
 *   log     creates ..\PROG\LOG.TXT with one line;
 *   viejo   reads VIEJO.TXT to its end and appends one line;
 *   exe     runs ..\PROG\H10KID.EXE (mode exe), whose lines give its module
 *           name and current directory.
 * Boot 2 (NUEVO.TXT exists): reads NUEVO.TXT (length and pattern), VIEJO.TXT
 * and ..\PROG\LOG.TXT back. Lines «S0 H10BI.<case> <field>=<value>» on COM1;
 * the last one is «S0 H10BI.fin arranque=<1 or 2>».
 * Constants: docs/fuentes.md, the rows of test/s0/lib/s0.h and of H10 R1.
 */

#include "h10.h"

#define NUEVO_LEN 3000u
#define LINEA_VIEJO "modificado por os2sel4\r\n"
#define LINEA_LOG "os2sel4 H10BI arranque 1\r\n"

static unsigned char buf[4096];
static unsigned char fb[1024];
static char objeto[80];

static unsigned char patron(ULONG i)
{
    return (unsigned char)('A' + (i * 7u) % 26u);
}

static ULONG largo(const char *s)
{
    ULONG n = 0;

    while (s[n])
        n++;
    return n;
}

static APIRET abrir(const char *ruta, ULONG accion, ULONG modo, ULONG *h)
{
    ULONG a;

    return DosOpen(ruta, h, &a, 0, FILE_NORMAL, accion, modo, 0);
}

/* Reads the whole file ruta into buf (at most sizeof buf - 1 bytes): its length, or NADA. */
static ULONG leer(const char *caso, const char *ruta)
{
    ULONG h, n = 0, got;
    APIRET rc = abrir(ruta, OPEN_ACTION_OPEN_IF_EXISTS | OPEN_ACTION_FAIL_IF_NEW,
                      OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY, &h);

    s0_dec(caso, "open_rc", rc);
    if (rc != 0)
        return NADA;
    while ((rc = DosRead(h, buf + n, sizeof buf - 1 - n, &got)) == 0 && got != 0 && n < sizeof buf - 1)
        n += got;
    s0_dec(caso, "read_rc", rc);
    s0_dec(caso, "close_rc", DosClose(h));
    s0_dec(caso, "len", n);
    buf[n] = 0;
    return n;
}

static void crear(const char *caso, const char *ruta, const void *datos, ULONG n)
{
    ULONG h, w = 0;
    APIRET rc = abrir(ruta, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_FAIL_IF_EXISTS,
                      OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, &h);

    s0_dec(caso, "create_rc", rc);
    if (rc != 0)
        return;
    s0_dec(caso, "write_rc", DosWrite(h, datos, n, &w));
    s0_dec(caso, "written", w);
    s0_dec(caso, "close_rc", DosClose(h));
}

static void listar(void)
{
    ULONG h = HDIR_CREATE, n = 50;
    const unsigned char *p = fb;
    APIRET rc = DosFindFirst("*", &h, FILE_DIRECTORY, fb, sizeof fb, &n, FIL_STANDARD);

    s0_dec("lista", "first_rc", rc);
    if (rc != 0)
        return;
    s0_dec("lista", "count", n);
    while (n-- > 0) {
        s0_texto("lista", "name", (const char *)p + FF_NAME, p[FF_CCH]);
        s0_dec("lista", "size", *(const ULONG *)(p + FF_SIZE));
        if (*(const ULONG *)(p + FF_NEXT) == 0)
            break;
        p += *(const ULONG *)(p + FF_NEXT);
    }
    s0_dec("lista", "close_rc", DosFindClose(h));
}

static void arranque1(void)
{
    ULONG h, i, n, w = 0, got;
    APIRET rc;
    RESULTCODES r;
    static const char args[] = "H10KID\0exe bi.exe\0";

    for (i = 0; i < NUEVO_LEN; i++)
        buf[i] = patron(i);
    crear("nuevo", "NUEVO.TXT", buf, NUEVO_LEN);
    crear("log", "..\\PROG\\LOG.TXT", LINEA_LOG, largo(LINEA_LOG));
    /* VIEJO.TXT: read to its end, so the pointer is there, then append. */
    rc = abrir("VIEJO.TXT", OPEN_ACTION_OPEN_IF_EXISTS | OPEN_ACTION_FAIL_IF_NEW,
               OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, &h);
    s0_dec("viejo", "open_rc", rc);
    if (rc == 0) {
        n = 0;
        while (DosRead(h, buf + n, sizeof buf - 1 - n, &got) == 0 && got != 0 && n < sizeof buf - 1)
            n += got;
        buf[n] = 0;
        s0_dec("viejo", "len_antes", n);
        s0_texto("viejo", "texto_antes", (const char *)buf, 200);
        s0_dec("viejo", "write_rc", DosWrite(h, LINEA_VIEJO, largo(LINEA_VIEJO), &w));
        s0_dec("viejo", "written", w);
        s0_dec("viejo", "close_rc", DosClose(h));
    }
    s0_llenar(objeto, 0, sizeof objeto);
    r.codeTerminate = r.codeResult = NADA;
    rc = DosExecPgm(objeto, sizeof objeto, EXEC_SYNC, args, 0, &r, "..\\PROG\\H10KID.EXE");
    s0_dec("exe", "exec_rc", rc);
    s0_texto("exe", "objeto", objeto, sizeof objeto - 1);
    s0_hex("exe", "code_terminate", r.codeTerminate);
    s0_hex("exe", "code_result", r.codeResult);
}

static void arranque2(void)
{
    ULONG n, i, malos = 0;

    n = leer("nuevo", "NUEVO.TXT");
    if (n != NADA) {
        for (i = 0; i < n; i++)
            malos += buf[i] != patron(i);
        s0_dec("nuevo", "patron_distintos", malos);
    }
    if (leer("viejo", "VIEJO.TXT") != NADA)
        s0_texto("viejo", "texto", (const char *)buf, 200);
    if (leer("log", "..\\PROG\\LOG.TXT") != NADA)
        s0_texto("log", "texto", (const char *)buf, 200);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG h, arranque;
    APIRET rc;

    (void)e;
    s0_ini("H10BI");
    s0_dec("prep", "disk_rc", DosSetDefaultDisk(5));
    s0_dec("prep", "dir_rc", DosSetCurrentDir("\\H10I\\DATOS"));
    h10_dir("prep", "dir_e", 5);
    listar();
    rc = abrir("NUEVO.TXT", OPEN_ACTION_OPEN_IF_EXISTS | OPEN_ACTION_FAIL_IF_NEW,
               OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY, &h);
    if (rc == 0)
        DosClose(h);
    arranque = rc == 0 ? 2u : 1u;
    s0_dec("prep", "nuevo_rc", rc);
    if (arranque == 1)
        arranque1();
    else
        arranque2();
    s0_dec("fin", "arranque", arranque);
    return 0;
}
