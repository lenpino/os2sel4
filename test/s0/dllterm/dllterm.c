/*
 * DLLTERM.EXE (Spec S13, R0; S0 group I): termination of the DLLs of a
 * process. Runs on ArcaOS only (D-160). It creates the named shared memory
 * of dtcomun.h and runs each case in a child (DTEXE.EXE <case>, or
 * DTFEXE.EXE for case 14) with DosExecPgm(EXEC_ASYNCRESULT). It waits for
 * the child with DosWaitChild(DCWW_NOWAIT) for at most DT_LIMITE_MS and
 * kills it with DosKillProcess after that, so that no case hangs the
 * launcher. Then it writes the result codes of the child and every record
 * that the child and its DLLs left in the memory, in the order they were
 * written, with the fields that someone wrote.
 *
 * Arguments: a list of case numbers (for example «14 17») runs only those
 * cases; none runs all of them.
 */

/* The launcher only reads the records. */
#define DT_SIN_REGISTRO
#include "dtcomun.h"

#define DT_LIMITE_MS 30000u
#define ERROR_CHILD_NOT_COMPLETE 129u

static const char *const nombres[DT_NCASOS + 1] = {
    "",           "orden",       "contexto", "exit_uno",     "exit_otro", "hilo1_thread",
    "no_ultimo",  "vivos",       "mutex_otro", "mutex_propio", "recursos",  "retorno",
    "xcpt_rutina", "xcpt_exe",   "cadena",   "exitlist",     "no_vuelve", "division"
};

static const char *const campos[] = {
    "tipo", "modulo", "tid", "esp", "pila_base", "pila_tope", "a4", "a8", "efl", "fs", "eax", "ebx", "ecx",
    "edx",  "esi",    "edi", "ebp", "wrc", "wcb", "n_init", "n_term", "n_mem", "dir_mem", "reabierta",
    "rc_reabrir", "hmod_init", "dir_inst", "pid", "ppid", "hmte", "x0", "x1", "x2", "x3", "x4", "x5", "x6",
    "x7", "x8", "x9", "x10", "x11"
};

static DT_MEM *mem;
static char objeto[64];
static char args[32];
static char caso[32];

static ULONG ms(void)
{
    ULONG v = 0;

    DosQuerySysInfo(DT_QSV_MS_COUNT, DT_QSV_MS_COUNT, &v, sizeof v);
    return v;
}

static void copiar(char *d, const char *s)
{
    while ((*d++ = *s++) != 0)
        ;
}

/* «<name>_r<k>» in caso. */
static const char *nombre_reg(const char *n, ULONG k)
{
    char *d = caso;

    while (*n)
        *d++ = *n++;
    *d++ = '_';
    *d++ = 'r';
    if (k >= 10)
        *d++ = (char)('0' + k / 10);
    *d++ = (char)('0' + k % 10);
    *d = 0;
    return caso;
}

static void volcar(const char *n)
{
    const ULONG *p;
    ULONG k, i;
    char m[2];

    s0_dec(n, "registros", mem->n);
    s0_dec(n, "perdidos", mem->perdidos);
    s0_dec(n, "llamadas_a", mem->llamadas[0]);
    s0_dec(n, "llamadas_b", mem->llamadas[1]);
    s0_dec(n, "llamadas_c", mem->llamadas[2]);
    s0_dec(n, "llamadas_f", mem->llamadas[3]);
    for (k = 0; k < mem->n && k < DT_MAX_REG; k++) {
        p = (const ULONG *)&mem->reg[k];
        nombre_reg(n, k + 1);
        s0_dec(caso, campos[0], p[0]);
        m[0] = (char)p[1];
        m[1] = 0;
        s0_texto(caso, campos[1], m, 1);
        for (i = 2; i < sizeof campos / sizeof campos[0]; i++)
            if (p[i] != DT_NADA)
                s0_hex(caso, campos[i], p[i]);
    }
}

static void correr(ULONG c, const S0_ENTRADA *e)
{
    const char *n = nombres[c];
    const char *prog = c == DT_CADENA ? "DTFEXE.EXE" : "DTEXE.EXE";
    RESULTCODES res, fin;
    ULONG pid, pid_fin, t0, t, i, matado = 0;
    APIRET rc, rk = DT_NADA;

    s0_llenar(mem, 0, sizeof *mem);
    mem->magia = DT_MAGIA;
    mem->caso = c;
    copiar(mem->ruta, s0_temporal(e->entorno, "DLLTERM.TMP"));

    /* "<prog>\0<case>\0\0" */
    copiar(args, prog);
    i = 0;
    while (args[i])
        i++;
    i++;
    if (c >= 10)
        args[i++] = (char)('0' + c / 10);
    args[i++] = (char)('0' + c % 10);
    args[i++] = 0;
    args[i] = 0;

    s0_llenar(objeto, 0, sizeof objeto);
    res.codeTerminate = res.codeResult = DT_NADA;
    t0 = ms();
    rc = DosExecPgm(objeto, sizeof objeto, EXEC_ASYNCRESULT, args, 0, &res, prog);
    s0_dec(n, "exec", rc);
    if (rc != 0) {
        s0_texto(n, "objeto", objeto, sizeof objeto);
        volcar(n);
        return;
    }
    pid = res.codeTerminate;
    s0_hex(n, "pid", pid);
    for (;;) {
        fin.codeTerminate = fin.codeResult = DT_NADA;
        pid_fin = 0;
        rc = DosWaitChild(DCWA_PROCESS, DCWW_NOWAIT, &fin, &pid_fin, pid);
        t = ms() - t0;
        if (rc != ERROR_CHILD_NOT_COMPLETE)
            break;
        if (t > DT_LIMITE_MS) {
            matado = 1;
            rk = DosKillProcess(DKP_PROCESS, pid);
            rc = DosWaitChild(DCWA_PROCESS, DCWW_WAIT, &fin, &pid_fin, pid);
            t = ms() - t0;
            break;
        }
        DosSleep(50);
    }
    s0_dec(n, "espera", rc);
    s0_dec(n, "terminate", fin.codeTerminate);
    s0_dec(n, "result", fin.codeResult);
    s0_dec(n, "ms", t);
    s0_dec(n, "matado", matado);
    if (matado)
        s0_dec(n, "kill", rk);
    volcar(n);
}

/* 1 if the case c is in the list of arguments (an empty list takes all). */
static int pedido(const char *v, ULONG c)
{
    ULONG k;
    int hay = 0;

    for (;;) {
        while (*v == ' ')
            v++;
        if (*v < '0' || *v > '9')
            return !hay;
        hay = 1;
        k = 0;
        while (*v >= '0' && *v <= '9')
            k = k * 10 + (ULONG)(*v++ - '0');
        if (k == c)
            return 1;
    }
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    const char *v = s0_args(e->linea);
    void *tib = 0;
    ULONG *pib = 0;
    ULONG c;
    APIRET rc;

    s0_ini("DLLTERM");
    if (DosGetInfoBlocks(&tib, (void **)&pib) == 0 && pib)
        s0_hex("lanzador", "pid", pib[DT_PIB_PID]);
    rc = DosAllocSharedMem((void **)&mem, DT_NOMBRE, DT_TAM, PAG_READ | PAG_WRITE | PAG_COMMIT);
    s0_dec("memoria", "apiret", rc);
    if (rc != 0)
        return 1;
    for (c = 1; c <= DT_NCASOS; c++)
        if (pedido(v, c))
            correr(c, e);
    DosDelete(s0_temporal(e->entorno, "DLLTERM.TMP"));
    return 0;
}
