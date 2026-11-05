/*
 * DLLs of DLLTERM (Spec S13, R0): DTA, DTB, DTC and DTF, built from this file
 * with DT_LETRA (the letter, as a number) and DT_FUN (the exported function).
 * DTA imports DTC; DTF imports DTA and its initialization returns 0 (case 14).
 *
 * Initialization: opens the shared memory of DLLTERM.EXE (the only API that
 * the routine needs to record), records its context and writes a line with
 * DosWrite. Termination: records its context with plain stores, does what
 * the case asks (only DTA and DTB have case actions) and, last, writes a
 * line with DosWrite and stores its APIRET in the record (D-228: DosWrite is
 * an additional channel, not the evidence).
 *
 * Calls (variant of case 14, D-250 (7)): every call counts itself in the
 * data of its instance (n_init, n_term) and every termination also in the
 * shared memory (llamadas[]). The instance keeps its hmod and the PIB of
 * its process from its initialization. If a termination finds no pointer to
 * the shared memory, it opens the memory again with DosGetNamedSharedMem,
 * reads the PIB with DosGetInfoBlocks and records the call anyway (field
 * «reabierta»); it does not keep that pointer and does no case action. The
 * DosWrite line carries the instance counter and whether it reopened.
 */

#include "dtcomun.h"

#if !defined(DT_LETRA) || !defined(DT_FUN)
#error "DT_LETRA and DT_FUN are required"
#endif

/* Block that dtent.asm builds on the stack. */
typedef struct {
    ULONG fs, eax, ebx, ecx, edx, esi, edi, ebp, efl;
    ULONG ret, hmod, flag;
} DT_ENTRADA;

static DT_MEM *mem;

/* Data of the instance (D-148: private to each process). */
static ULONG n_init, n_term, hmod_init, pid_init, ppid_init, hmte_init;

#if DT_LETRA == 'A'
#define DT_IDX 0
#elif DT_LETRA == 'B'
#define DT_IDX 1
#elif DT_LETRA == 'C'
#define DT_IDX 2
#else
#define DT_IDX 3
#endif

#if DT_LETRA == 'A'
ULONG __syscall DtcFun(void);
#endif
#if DT_LETRA == 'F'
ULONG __syscall DtaFun(void);
#endif

ULONG __syscall DT_FUN(void)
{
#if DT_LETRA == 'A'
    return DtcFun() + 1;
#elif DT_LETRA == 'F'
    return DtaFun() + 1;
#else
    return 1;
#endif
}

static char linea[64];

/* «S0 DLLTERM.dll<L> <que>=<n>[ reab=<r>]» with CR LF; returns its length. */
static ULONG armar(const char *que, ULONG n, ULONG reab)
{
    static const char cabeza[] = "S0 DLLTERM.dll";
    char t[10];
    ULONG k = 0, i;

    for (i = 0; cabeza[i]; i++)
        linea[k++] = cabeza[i];
    linea[k++] = DT_LETRA;
    linea[k++] = ' ';
    while (*que)
        linea[k++] = *que++;
    linea[k++] = '=';
    i = 0;
    do {
        t[i++] = (char)('0' + n % 10);
        n /= 10;
    } while (n);
    while (i)
        linea[k++] = t[--i];
    if (reab != DT_NADA) {
        for (i = 0; " reab="[i]; i++)
            linea[k++] = " reab="[i];
        linea[k++] = (char)('0' + reab);
    }
    linea[k++] = '\r';
    linea[k++] = '\n';
    return k;
}

/* pid, ppid and hmte of the PIB (bsetib: +0, +4, +8). */
static void leer_pib(ULONG *v)
{
    void *tib = 0;
    ULONG *pib = 0;

    v[0] = v[1] = v[2] = DT_NADA;
    if (DosGetInfoBlocks(&tib, (void **)&pib) == 0 && pib) {
        v[0] = pib[DT_PIB_PID];
        v[1] = pib[DT_PIB_PPID];
        v[2] = pib[DT_PIB_HMTE];
    }
}

static void contexto(DT_REG *r, const DT_ENTRADA *e)
{
    r->esp = (ULONG)&e->ret;
    r->a4 = e->hmod;
    r->a8 = e->flag;
    r->efl = e->efl;
    r->fs = e->fs;
    r->eax = e->eax;
    r->ebx = e->ebx;
    r->ecx = e->ecx;
    r->edx = e->edx;
    r->esi = e->esi;
    r->edi = e->edi;
    r->ebp = e->ebp;
}

static void escribir(DT_REG *r, const char *s, ULONG n)
{
    ULONG cb = DT_NADA;
    APIRET rc = DosWrite(1, s, n, &cb);

    if (r) {
        r->wrc = rc;
        r->wcb = cb;
    }
}

#if DT_LETRA == 'A'
static ULONG ms(void)
{
    ULONG v = 0;

    DosQuerySysInfo(DT_QSV_MS_COUNT, DT_QSV_MS_COUNT, &v, sizeof v);
    return v;
}

static void __syscall hilo_term(ULONG arg)
{
    (void)arg;
    mem->hilo_term = 1;
}

static volatile ULONG giro;

/* Case actions of DTA. */
static void acciones_a(DT_REG *r)
{
    ULONG pid, tid, cnt, i, h, n;
    DT_REG *d;
    void *p;
    APIRET rc;

    switch (mem->caso) {
    case DT_VIVOS:
        r->x[0] = mem->contador;
        for (i = 0; i < 200000000u; i++)
            giro++;
        r->x[1] = mem->contador;
        break;
    case DT_MUTEX_OTRO:
    case DT_MUTEX_PROPIO:
        r->x[0] = DosRequestMutexSem(mem->hmtx, SEM_IMMEDIATE_RETURN);
        if (mem->caso == DT_MUTEX_OTRO)
            r->x[1] = DosRequestMutexSem(mem->hmtx, 100);
        pid = tid = cnt = DT_NADA;
        r->x[2] = DosQueryMutexSem(mem->hmtx, &pid, &tid, &cnt);
        r->x[3] = pid;
        r->x[4] = tid;
        r->x[5] = cnt;
        r->x[6] = DosReleaseMutexSem(mem->hmtx);
        r->x[7] = DosReleaseMutexSem(mem->hmtx);
        pid = tid = cnt = DT_NADA;
        r->x[8] = DosQueryMutexSem(mem->hmtx, &pid, &tid, &cnt);
        r->x[9] = pid;
        r->x[10] = tid;
        r->x[11] = cnt;
        break;
    case DT_RECURSOS:
        h = n = 0;
        r->x[0] = DosOpen(mem->ruta, &h, &n, 0, FILE_NORMAL, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                          OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0);
        n = 0;
        r->x[1] = DosWrite(h, "dllterm", 7, &n);
        r->x[2] = DosClose(h);
        p = 0;
        r->x[3] = DosAllocMem(&p, 4096, PAG_READ | PAG_WRITE | PAG_COMMIT);
        r->x[4] = DosFreeMem(p);
        h = 0;
        r->x[5] = DosCreateMutexSem(0, &h, 0, 0);
        r->x[6] = DosCloseMutexSem(h);
        n = 0;
        r->x[7] = DosQuerySysInfo(DT_QSV_MS_COUNT, DT_QSV_MS_COUNT, &n, sizeof n);
        r->x[8] = DosSleep(0);
        tid = 0;
        r->x[9] = DosCreateThread(&tid, hilo_term, 0, CREATE_READY | STACK_COMMITTED, 8192);
        r->x[10] = DosSleep(100);
        r->x[11] = mem->hilo_term;
        break;
    case DT_NO_VUELVE:
        r->x[0] = ms();
        rc = DosSleep(10000);
        d = dt_nuevo(mem, DT_DESPIERTA, DT_LETRA);
        if (d) {
            d->x[0] = rc;
            d->x[1] = ms();
        }
        break;
    }
}
#endif

ULONG __syscall DtEntrada(DT_ENTRADA *e)
{
    DT_MEM *m;
    DT_REG *r;
    ULONG v[3], reab = 0, rc_reabrir = DT_NADA, n_mem, dir_mem = (ULONG)mem;

    if (e->flag == 0) {
        n_init++;
        hmod_init = e->hmod;
        leer_pib(v);
        pid_init = v[0];
        ppid_init = v[1];
        hmte_init = v[2];
        if (DosGetNamedSharedMem((void **)&mem, DT_NOMBRE, PAG_READ | PAG_WRITE) != 0 || mem->magia != DT_MAGIA)
            mem = 0;
        r = dt_nuevo(mem, DT_INIT, DT_LETRA);
        if (r) {
            contexto(r, e);
            r->n_init = n_init;
            r->n_term = n_term;
            r->dir_mem = dir_mem;
            r->hmod_init = hmod_init;
            r->dir_inst = (ULONG)&n_init;
            r->pid = pid_init;
            r->ppid = ppid_init;
            r->hmte = hmte_init;
        }
        escribir(r, linea, armar("init", n_init, DT_NADA));
#if DT_LETRA == 'F'
        return 0;
#else
        return 1;
#endif
    }

    n_term++;
    m = mem;
    if (m == 0) {
        reab = 1;
        rc_reabrir = DosGetNamedSharedMem((void **)&m, DT_NOMBRE, PAG_READ | PAG_WRITE);
        if (rc_reabrir != 0 || m == 0 || m->magia != DT_MAGIA)
            m = 0;
        leer_pib(v);
    } else {
        v[0] = pid_init;
        v[1] = ppid_init;
        v[2] = hmte_init;
    }
    n_mem = m ? ++m->llamadas[DT_IDX] : DT_NADA;
    r = dt_nuevo(m, DT_TERM, DT_LETRA);
    if (r) {
        contexto(r, e);
        r->n_init = n_init;
        r->n_term = n_term;
        r->n_mem = n_mem;
        r->dir_mem = dir_mem;
        r->reabierta = reab;
        r->rc_reabrir = rc_reabrir;
        r->hmod_init = hmod_init;
        r->dir_inst = (ULONG)&n_init;
        r->pid = v[0];
        r->ppid = v[1];
        r->hmte = v[2];
    }
#if DT_LETRA == 'A'
    if (r && !reab)
        acciones_a(r);
#endif
#if DT_LETRA == 'B'
    if (!reab && mem->caso == DT_XCPT_RUTINA)
        *(volatile ULONG *)0 = 1;
#endif
    escribir(r, linea, armar("term", n_term, reab));
#if DT_LETRA == 'B'
    if (!reab && mem->caso == DT_RETORNO)
        return 0;
#endif
    return 1;
}
