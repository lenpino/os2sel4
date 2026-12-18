/*
 * CARGALAT (Spec H7, R2; D-201, D-286, D-289, 5): the guest of the h7m image,
 * for the latency of the load of a child in the loop of the OS/2 server. It
 * is not an S0 probe: S0.CMD does not run it, and it writes nothing of its
 * own; the measures are the «os2: medida» and «monitor: medida» lines of
 * COM2 (OS2_MEDIDAS), summarized by scripts/latencia_h7.py.
 *   (no argument)  parent: runs «Q» with EXEC_ASYNCRESULT, the other process that
 *                  calls the OS/2 server during the loads; waits 200 ms; then
 *                  CARGAS times EXEC_SYNC of «X» and DosSleep(1), so that Q
 *                  runs between two loads; then creates the mark file
 *                  CARGALAT.FIN in the current directory and waits for Q
 *   X              child of every load: ends at once with 0
 *   Q              DosQuerySysInfo(QSV_MS_COUNT) and a pause of ESPERA turns
 *                  of an empty loop (not DosSleep, whose grid of about 31 ms
 *                  misses the loads), until the mark file exists (checked
 *                  every 8 queries) or after MAX_CONSULTAS queries
 */

#include "s0.h"

#define CARGAS 30
#define MAX_CONSULTAS 4000u
#define ESPERA 2000000u
#define QSV_MS_COUNT 14u
#define MARCA "CARGALAT.FIN"

static char objeto[64];
static char args[64];

/* "<prog>\0<arguments>\0\0" in args. */
static const char *armar(const char *a)
{
    static const char prog[] = "CARGALAT.EXE";
    char *d = args;
    const char *s = prog;

    while ((*d++ = *s++) != 0)
        ;
    while ((*d++ = *a++) != 0)
        ;
    *d = 0;
    return args;
}

static APIRET exec(ULONG flag, const char *a, RESULTCODES *r)
{
    return DosExecPgm(objeto, sizeof objeto, flag, armar(a), 0, r, "CARGALAT.EXE");
}

#ifdef CARGALAT_H10A
/*
 * CARGAH10.EXE (Spec H10, H10a; image h10am): the same program, but the child
 * of every load is H10AX.EXE, another EXE, so that no instance keeps its bytes
 * and every load reads it again through files (D-343, precision of 17
 * December 2026). Without the macro, CARGALAT.EXE does not change.
 */
static APIRET exec_x(RESULTCODES *r)
{
    static const char a[] = "H10AX.EXE\0";

    return DosExecPgm(objeto, sizeof objeto, EXEC_SYNC, a, 0, r, "H10AX.EXE");
}
#endif

static APIRET marca(ULONG accion_abrir, ULONG acceso)
{
    ULONG h, accion;
    APIRET rc;

    rc = DosOpen(MARCA, &h, &accion, 0, FILE_NORMAL, accion_abrir, OPEN_SHARE_DENYNONE | acceso, 0);
    if (rc == 0)
        DosClose(h);
    return rc;
}

static volatile ULONG vueltas;

static ULONG consultas(void)
{
    ULONG n, ms;

    for (n = 0; n < MAX_CONSULTAS; n++) {
        DosQuerySysInfo(QSV_MS_COUNT, QSV_MS_COUNT, &ms, sizeof ms);
        for (vueltas = 0; vueltas < ESPERA; vueltas++)
            ;
        if ((n & 7u) == 7u && marca(OPEN_ACTION_OPEN_IF_EXISTS, OPEN_ACCESS_READONLY) == 0)
            return 0;
    }
    return 1;
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    const char *a = s0_args(e->linea);
    RESULTCODES r;
    ULONG pid, ppid, i;

    if (a[0] == 'X')
        return 0;
    if (a[0] == 'Q')
        return consultas();
    if (exec(EXEC_ASYNCRESULT, "Q", &r) != 0)
        return 2;
    pid = r.codeTerminate;
    DosSleep(200);
    /* DosSleep(1) between loads: Q runs between them, and each load meets it apart. */
    for (i = 0; i < CARGAS; i++) {
#ifdef CARGALAT_H10A
        if (exec_x(&r) != 0)
#else
        if (exec(EXEC_SYNC, "X", &r) != 0)
#endif
            return 3;
        DosSleep(1);
    }
    if (marca(OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS, OPEN_ACCESS_READWRITE) != 0)
        return 4;
    return DosWaitChild(DCWA_PROCESS, DCWW_WAIT, &r, &ppid, pid) == 0 ? 0 : 5;
}
