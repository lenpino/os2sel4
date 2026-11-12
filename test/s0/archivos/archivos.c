/*
 * ARCHIVOS.EXE (Spec S12, R0; S0, group J). Runs on ArcaOS only (D-160):
 * some cases start children and one fills a drive. Regular files only
 * (D-254, 5), in the folder S0ARCH of %TMP% or C:\ (S0, implementation
 * decision 10), which S0.CMD creates and empties before every variant.
 * One process per variant, chosen by the first argument:
 *
 *   BASICOS      case 7: pulAction, short read and read at the end, cbWrite
 *                and cbRead 0, a missing file without
 *                OPEN_ACTION_CREATE_IF_NEW, DosWrite on a read-only handle,
 *                invalid modes and, last, handle 0 after DosClose(0).
 *   COMPARTIR    case 1: for every pair (sharing mode and access of the open
 *                handle, of the new open), the APIRET of the second DosOpen
 *                from this process and from a child; when it is denied,
 *                again after DosClose of the first handle.
 *   HILOS        cases 2 and 3, then case 5 for them: two threads write 64 KB
 *                and 1 MB at once on the same handle (MISMO) or on handles
 *                of their own, both from position 0 (PROPIOS_CERO).
 *   PROCESOS     case 4, then case 5 for it: like PROPIOS_CERO, with the
 *                second writer in a child process (PROCESO_CERO).
 *   LLENO <d:>   case 6: fills the drive d: in writes of 64 KB, 4 KB, 512
 *                bytes and 1 byte, and records the first write of each size
 *                that does not complete.
 *   FACHADA [d:] for the facade of S12 R4: every bit of fsOpenMode and of
 *                fsOpenFlags alone on an existing file; a missing drive and
 *                folder, long names, an empty name and wildcards; case;
 *                repeated opens until one fails; and, with d:, a new file with
 *                cbFile larger than the free space of the drive. Every failed
 *                open also records phf (S12 R5, precision of D-128).
 *   ABRIR, ESCRITOR  the children of COMPARTIR and PROCESOS; they read what
 *                to do from the shared memory and write nothing to the output.
 *
 * Every word of a writer's buffer is (tag << 28) | index, with tag 1 for the
 * first writer and 2 for the second, so the read-back tells which writer
 * left each word and at which offset of its own buffer. The analysis prints
 * the first segments of consecutive words of the same writer and a summary
 * of the whole file. Each writer marks its state (ESTADO_*) right before and
 * right after its DosWrite, and reads the state of the other writer at the
 * same two points: that tells whether the two calls were in progress at once,
 * which QSV_MS_COUNT (ticks of about 32 ms) cannot.
 *
 * The parent opens its files with OPEN_FLAGS_NOINHERIT: a child that
 * inherits a handle inherits its sharing restrictions (cp1.inf, toc:762),
 * and the child must be another process with handles of its own only.
 */

#include "s0.h"

/* Rows «DosOpen, fsOpenFlags», «DosOpen, fsOpenMode» and «Constantes OPEN_*
 * del Toolkit 4.5» (S12 R0): cp1.inf toc:761 and toc:762, addendum.inf
 * toc:35, bsedos.h lines 650-762. */
#define OPEN_ACTION_FAIL_IF_NEW 0x00u
#define OPEN_ACTION_FAIL_IF_EXISTS 0x00u
#define OPEN_ACCESS_READONLY 0x00u
#define OPEN_ACCESS_WRITEONLY 0x01u
#define OPEN_SHARE_DENYREADWRITE 0x10u
#define OPEN_SHARE_DENYWRITE 0x20u
#define OPEN_SHARE_DENYREAD 0x30u
#define OPEN_FLAGS_NOINHERIT 0x80u
#define OPEN_FLAGS_FAIL_ON_ERROR 0x2000u

/* Row «Terminación de DLL» (DosWaitChild returns) and «SYSINFO»
 * (QSV_MS_COUNT = 14). */
#define ERROR_CHILD_NOT_COMPLETE 129u
#define QSV_MS_COUNT 14u
#define QSV_NUMPROCESSORS 26u   /* row «DosQuerySysInfo: índices 1 a 26» */

#define NOMBRE_MEM "\\SHAREMEM\\S0ARCH.MEM"
#define NADA 0xEEEEEEEEu
#define LIMITE_MS 60000u    /* longest wait for a child */
#define REPETICIONES 20u    /* case 5 (S12 R0) */
#define MAX_SEG 64u         /* segments printed for a single run */
#define MAX_SEG_REP 16u     /* segments printed for each repetition */
#define TAM_GRANDE 0x100000u
#define TAM_LECTURA (2u * TAM_GRANDE + 0x10000u)
#define LIMITE_LLENO 0x4000000u /* 64 MB: a larger drive is not «small» */

/* State of a writer around its DosWrite. */
#define ESTADO_SIN_EMPEZAR 0u
#define ESTADO_EN_CURSO 1u
#define ESTADO_TERMINADO 2u

/* Shared with the children ABRIR and ESCRITOR (one child at a time). */
typedef struct {
    char ruta[260];
    ULONG modo;          /* ABRIR: fsOpenMode of its DosOpen */
    ULONG tam;           /* ESCRITOR: bytes */
    volatile ULONG listo, ya;
    volatile ULONG estado1, estado2; /* parent writer and child writer */
    ULONG rc_open, rc, pcb, pos, t0, t1, otro_ini, otro_fin;
} MEM;

/* A writer: a thread of this process, or the child through MEM. */
typedef struct {
    ULONG h, abrir, tag, tam;
    ULONG *buf;
    volatile ULONG listo, estado;
    volatile ULONG *propio, *otro; /* its own state and the other writer's */
    ULONG rc_open, rc, pcb, pos, t0, t1, otro_ini, otro_fin;
} ESCRITOR;

static MEM *mem;
static char dir_trabajo[260];
static char ruta[260];
static char nombre[48];
static char campo[48];
static volatile ULONG ya;
static volatile ULONG parar_carga;
static volatile ULONG vueltas_carga;
static ULONG repeticiones; /* of case 5 completed */
static ULONG *lectura;

static ULONG ms(void)
{
    ULONG v = 0;

    DosQuerySysInfo(QSV_MS_COUNT, QSV_MS_COUNT, &v, sizeof v);
    return v;
}

static char *poner(char *d, const char *s)
{
    while (*s)
        *d++ = *s++;
    *d = 0;
    return d;
}

static char *poner_dec(char *d, ULONG v)
{
    char t[12];
    int n = 0;

    do {
        t[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    while (n)
        *d++ = t[--n];
    *d = 0;
    return d;
}

/* <working folder>\<archivo> in ruta. */
static const char *en_trabajo(const char *archivo)
{
    poner(poner(ruta, dir_trabajo), archivo);
    return ruta;
}

/* "<a><b>" or "<a><b><n>" in the buffer d. */
static const char *nombre2(char *d, const char *a, const char *b, ULONG n, int con_n)
{
    char *p = poner(poner(d, a), b);

    if (con_n)
        poner_dec(p, n);
    return d;
}

static APIRET abrir(const char *r, ULONG *h, ULONG *accion, ULONG flags, ULONG modo)
{
    *h = NADA;
    *accion = NADA;
    return DosOpen(r, h, accion, 0, FILE_NORMAL, flags, modo, 0);
}

/* Empty file r (created or replaced), closed. */
static APIRET vaciar(const char *r)
{
    ULONG h, a;
    APIRET rc = abrir(r, &h, &a, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                      OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE | OPEN_FLAGS_NOINHERIT);

    if (rc == 0)
        DosClose(h);
    return rc;
}

static ULONG posicion(ULONG h)
{
    ULONG p = NADA;

    if (DosSetFilePtr(h, 0, FILE_CURRENT, &p) != 0)
        return NADA;
    return p;
}

/* --- Child processes ------------------------------------------------------ */

/* "ARCHIVOS.EXE\0<variante>\0\0", EXEC_ASYNCRESULT or EXEC_SYNC. */
static APIRET lanzar(const char *variante, ULONG modo_exec, RESULTCODES *res)
{
    static char args[40];
    static char objeto[64];
    char *p = poner(args, "ARCHIVOS.EXE") + 1;

    p = poner(p, variante) + 1;
    *p = 0;
    s0_llenar(objeto, 0, sizeof objeto);
    res->codeTerminate = res->codeResult = NADA;
    return DosExecPgm(objeto, sizeof objeto, modo_exec, args, 0, res, "ARCHIVOS.EXE");
}

/* Waits for the child pid at most LIMITE_MS and kills it after that. */
static void esperar_hijo(const char *caso, ULONG pid)
{
    RESULTCODES fin;
    ULONG pid_fin, t0 = ms();
    APIRET rc;

    for (;;) {
        fin.codeTerminate = fin.codeResult = NADA;
        pid_fin = 0;
        rc = DosWaitChild(DCWA_PROCESS, DCWW_NOWAIT, &fin, &pid_fin, pid);
        if (rc != ERROR_CHILD_NOT_COMPLETE)
            break;
        if (ms() - t0 > LIMITE_MS) {
            s0_dec(caso, "hijo_matado", DosKillProcess(DKP_PROCESS, pid));
            rc = DosWaitChild(DCWA_PROCESS, DCWW_WAIT, &fin, &pid_fin, pid);
            break;
        }
        DosSleep(10);
    }
    s0_dec(caso, "hijo_espera", rc);
    s0_dec(caso, "hijo_terminate", fin.codeTerminate);
    s0_dec(caso, "hijo_result", fin.codeResult);
}

/* ABRIR: DosOpen of mem->ruta with mem->modo; the exit code is its APIRET. */
static ULONG hijo_abrir(void)
{
    ULONG h, a;
    APIRET rc;

    if (DosGetNamedSharedMem((void **)&mem, NOMBRE_MEM, PAG_READ | PAG_WRITE) != 0)
        return 0xFFFFu;
    rc = abrir(mem->ruta, &h, &a, OPEN_ACTION_OPEN_IF_EXISTS, mem->modo);
    if (rc == 0)
        DosClose(h);
    return rc;
}

/* ESCRITOR: the second writer of PROCESOS, with a handle of its own. */
static ULONG hijo_escritor(void)
{
    ULONG *buf = 0, h, a, i, t0;

    if (DosGetNamedSharedMem((void **)&mem, NOMBRE_MEM, PAG_READ | PAG_WRITE) != 0)
        return 0xFFFFu;
    if (DosAllocMem((void **)&buf, mem->tam, PAG_READ | PAG_WRITE | PAG_COMMIT) != 0)
        return 0xFFFEu;
    for (i = 0; i < mem->tam / 4; i++)
        buf[i] = (2u << 28) | i;
    mem->rc_open = abrir(mem->ruta, &h, &a, OPEN_ACTION_OPEN_IF_EXISTS,
                         OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE);
    if (mem->rc_open != 0) {
        mem->listo = 1;
        return 0xFFFDu;
    }
    mem->listo = 1;
    t0 = ms();
    while (!mem->ya && ms() - t0 < LIMITE_MS)
        DosSleep(0);
    mem->t0 = ms();
    mem->estado2 = ESTADO_EN_CURSO;
    mem->otro_ini = mem->estado1;
    mem->rc = DosWrite(h, buf, mem->tam, &mem->pcb);
    mem->otro_fin = mem->estado1;
    mem->estado2 = ESTADO_TERMINADO;
    mem->t1 = ms();
    mem->pos = posicion(h);
    DosClose(h);
    return 0;
}

/* --- Analysis of the file ------------------------------------------------ */

/* Reads the whole file r into lectura; returns the bytes read. */
static ULONG leer_todo(const char *caso, const char *r)
{
    ULONG h, a, n, total = 0;
    APIRET rc = abrir(r, &h, &a, OPEN_ACTION_OPEN_IF_EXISTS,
                      OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY | OPEN_FLAGS_NOINHERIT);

    if (rc != 0) {
        s0_dec(caso, "leer_abrir", rc);
        return 0;
    }
    for (;;) {
        n = 0;
        rc = DosRead(h, (char *)lectura + total, TAM_LECTURA - total, &n);
        if (rc != 0 || n == 0)
            break;
        total += n;
        if (total >= TAM_LECTURA)
            break;
    }
    if (rc != 0)
        s0_dec(caso, "leer_apiret", rc);
    DosClose(h);
    return total;
}

/* Segments of consecutive words of one writer (or of zero words): the first
 * max are printed, and the summary covers the whole file. A «salto» is a
 * word of writer 1 or 2 whose index is not the index of the previous word of
 * the same writer, in file order, plus one; words of the other writer in
 * between do not count. */
static void segmentos(const char *caso, ULONG bytes, ULONG max)
{
    const ULONG *w = lectura;
    ULONG n = bytes / 4, i = 0, k = 0, ini, tag;
    ULONG tag_bytes[3] = {0, 0, 0}, tag_seg[3] = {0, 0, 0}, otros = 0, saltos = 0;
    ULONG visto[3] = {0, 0, 0}, ultimo[3] = {0, 0, 0};
    char *p;

    for (i = 0; i < n; i++) {
        tag = w[i] >> 28;
        if (w[i] == 0 || tag > 2)
            continue;
        if (visto[tag] && (w[i] & 0x0FFFFFFFu) != ultimo[tag] + 1)
            saltos++;
        visto[tag] = 1;
        ultimo[tag] = w[i] & 0x0FFFFFFFu;
    }
    i = 0;
    while (i < n) {
        ini = i;
        while (i + 1 < n && ((w[i] == 0 && w[i + 1] == 0) ||
                             (w[i] != 0 && w[i + 1] == w[i] + 1 && (w[i + 1] >> 28) == (w[i] >> 28))))
            i++;
        i++;
        tag = w[ini] == 0 ? 0 : w[ini] >> 28;
        if (tag <= 2) {
            tag_bytes[tag] += (i - ini) * 4;
            tag_seg[tag]++;
        } else
            otros += (i - ini) * 4;
        if (k < max) {
            p = poner(poner(nombre, caso), "_s");
            poner_dec(p, k);
            s0_dec(nombre, "tag", w[ini] >> 28);
            s0_hex(nombre, "off", ini * 4);
            s0_hex(nombre, "len", (i - ini) * 4);
            s0_hex(nombre, "idx", w[ini] & 0x0FFFFFFFu);
        }
        k++;
    }
    s0_dec(caso, "segmentos", k);
    s0_dec(caso, "tag1_bytes", tag_bytes[1]);
    s0_dec(caso, "tag1_segmentos", tag_seg[1]);
    s0_dec(caso, "tag2_bytes", tag_bytes[2]);
    s0_dec(caso, "tag2_segmentos", tag_seg[2]);
    s0_dec(caso, "ceros_bytes", tag_bytes[0]);
    s0_dec(caso, "saltos", saltos);
    if (otros)
        s0_dec(caso, "otros_bytes", otros);
    if (bytes % 4)
        s0_dec(caso, "resto", bytes % 4);
}

/* --- Concurrent writers ----------------------------------------------------- */

static void __syscall hilo_escritor(ULONG arg)
{
    ESCRITOR *e = (ESCRITOR *)arg;
    ULONG a;

    if (e->abrir)
        e->rc_open = abrir(ruta, &e->h, &a, OPEN_ACTION_OPEN_IF_EXISTS,
                           OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE | OPEN_FLAGS_NOINHERIT);
    e->listo = 1;
    while (!ya)
        DosSleep(0);
    if (e->rc_open != 0)
        return;
    e->t0 = ms();
    *e->propio = ESTADO_EN_CURSO;
    e->otro_ini = *e->otro;
    e->rc = DosWrite(e->h, e->buf, e->tam, &e->pcb);
    e->otro_fin = *e->otro;
    *e->propio = ESTADO_TERMINADO;
    e->t1 = ms();
}

static void __syscall hilo_carga(ULONG arg)
{
    (void)arg;
    while (!parar_carga)
        vueltas_carga++;
}

static void escritor_ini(ESCRITOR *e, ULONG tag, ULONG *buf, ULONG tam, ULONG abrir_propio)
{
    ULONG i;

    s0_llenar(e, 0, sizeof *e);
    e->tag = tag;
    e->buf = buf;
    e->tam = tam;
    e->abrir = abrir_propio;
    e->rc = e->pcb = e->otro_ini = e->otro_fin = NADA;
    e->propio = &e->estado;
    for (i = 0; i < tam / 4; i++)
        buf[i] = (tag << 28) | i;
}

static void escritor_informe(const char *caso, const char *w, const ESCRITOR *e)
{
    s0_dec(caso, nombre2(campo, w, "_rc_open", 0, 0), e->rc_open);
    s0_dec(caso, nombre2(campo, w, "_rc", 0, 0), e->rc);
    s0_hex(caso, nombre2(campo, w, "_pcb", 0, 0), e->pcb);
    s0_hex(caso, nombre2(campo, w, "_pos", 0, 0), e->pos);
    s0_dec(caso, nombre2(campo, w, "_otro_al_empezar", 0, 0), e->otro_ini);
    s0_dec(caso, nombre2(campo, w, "_otro_al_terminar", 0, 0), e->otro_fin);
    s0_dec(caso, nombre2(campo, w, "_t0", 0, 0), e->t0);
    s0_dec(caso, nombre2(campo, w, "_t1", 0, 0), e->t1);
}

/* Kinds of phase. */
#define MISMO 0u
#define PROPIOS 1u
#define PROCESO 2u

/* One phase on an empty file: two writers of tam bytes each, both from
 * position 0, then the read-back. */
static void fase(const char *caso, ULONG tipo, ULONG tam, ULONG *b1, ULONG *b2, ULONG max_seg)
{
    ESCRITOR e1, e2;
    RESULTCODES res;
    ULONG h = NADA, a, tid1 = 0, tid2 = 0, pid = 0, t0, bytes;
    APIRET rc;

    rc = vaciar(en_trabajo("CONC.TMP"));
    if (rc != 0) {
        s0_dec(caso, "vaciar", rc);
        return;
    }
    ya = 0;
    escritor_ini(&e1, 1, b1, tam, tipo != MISMO);
    escritor_ini(&e2, 2, b2, tam, tipo == PROPIOS);
    e1.otro = &e2.estado;
    e2.otro = &e1.estado;
    if (tipo == MISMO) {
        rc = abrir(ruta, &h, &a, OPEN_ACTION_OPEN_IF_EXISTS,
                   OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE | OPEN_FLAGS_NOINHERIT);
        if (rc != 0) {
            s0_dec(caso, "abrir", rc);
            return;
        }
        e1.h = e2.h = h;
    }
    if (tipo == PROCESO) {
        /* The parent writer and the child see each other's state in mem. */
        s0_llenar(mem, 0, sizeof *mem);
        poner(mem->ruta, ruta);
        mem->tam = tam;
        mem->rc_open = mem->rc = mem->pcb = mem->pos = mem->otro_ini = mem->otro_fin = NADA;
        e1.propio = &mem->estado1;
        e1.otro = &mem->estado2;
    }
    s0_dec(caso, "crear1", DosCreateThread(&tid1, hilo_escritor, (ULONG)&e1, CREATE_READY | STACK_COMMITTED, 16384));
    if (tipo == PROCESO) {
        rc = lanzar("ESCRITOR", EXEC_ASYNCRESULT, &res);
        s0_dec(caso, "exec", rc);
        if (rc == 0)
            pid = res.codeTerminate;
        t0 = ms();
        while (rc == 0 && !mem->listo && ms() - t0 < LIMITE_MS)
            DosSleep(1);
        s0_dec(caso, "hijo_listo", mem->listo);
    } else {
        s0_dec(caso, "crear2", DosCreateThread(&tid2, hilo_escritor, (ULONG)&e2, CREATE_READY | STACK_COMMITTED, 16384));
    }
    t0 = ms();
    while ((!e1.listo || (tipo != PROCESO && !e2.listo)) && ms() - t0 < LIMITE_MS)
        DosSleep(1);
    /* Start barrier: every writer spins on its flag with DosSleep(0). */
    ya = 1;
    if (tipo == PROCESO)
        mem->ya = 1;
    DosWaitThread(&tid1, DCWW_WAIT);
    if (tipo == PROCESO) {
        if (pid != 0)
            esperar_hijo(caso, pid);
        e2.rc_open = mem->rc_open;
        e2.rc = mem->rc;
        e2.pcb = mem->pcb;
        e2.pos = mem->pos;
        e2.t0 = mem->t0;
        e2.t1 = mem->t1;
        e2.otro_ini = mem->otro_ini;
        e2.otro_fin = mem->otro_fin;
    } else {
        DosWaitThread(&tid2, DCWW_WAIT);
        e2.pos = posicion(e2.h);
    }
    e1.pos = posicion(e1.h);
    escritor_informe(caso, "w1", &e1);
    escritor_informe(caso, "w2", &e2);
    if (tipo == MISMO)
        DosClose(h);
    else {
        if (e1.rc_open == 0)
            DosClose(e1.h);
        if (tipo == PROPIOS && e2.rc_open == 0)
            DosClose(e2.h);
    }
    bytes = leer_todo(caso, ruta);
    s0_hex(caso, "tam_final", bytes);
    segmentos(caso, bytes, max_seg);
    s0_dec(caso, "borrar", DosDelete(ruta));
}

static const char *const fases[] = {"mismo", "propios_cero", "proceso_cero"};
static const ULONG fase_tipo[] = {MISMO, PROPIOS, PROCESO};

/* The phases [primera, ultima] once with each size, then case 5. */
static void concurrencia(ULONG primera, ULONG ultima)
{
    static const ULONG tams[] = {0x10000u, TAM_GRANDE};
    static const char *const tam_nombre[] = {"_64k", "_1m"};
    ULONG *b1 = 0, *b2 = 0, f, t, r, tid = 0;
    char base[32], rep[40];

    if (DosAllocMem((void **)&b1, TAM_GRANDE, PAG_READ | PAG_WRITE | PAG_COMMIT) != 0 ||
        DosAllocMem((void **)&b2, TAM_GRANDE, PAG_READ | PAG_WRITE | PAG_COMMIT) != 0) {
        s0_dec("memoria", "apiret", 8);
        return;
    }
    for (f = primera; f <= ultima; f++)
        for (t = 0; t < 2; t++)
            fase(nombre2(base, fases[f], tam_nombre[t], 0, 0), fase_tipo[f], tams[t], b1, b2, MAX_SEG);
    /* Case 5: the same phases REPETICIONES times, with a CPU load thread. */
    parar_carga = 0;
    vueltas_carga = 0;
    s0_dec("carga", "crear", DosCreateThread(&tid, hilo_carga, 0, CREATE_READY | STACK_COMMITTED, 8192));
    for (r = 0; r < REPETICIONES; r++) {
        for (f = primera; f <= ultima; f++)
            for (t = 0; t < 2; t++) {
                nombre2(base, fases[f], tam_nombre[t], 0, 0);
                fase(nombre2(rep, base, "_c", r, 1), fase_tipo[f], tams[t], b1, b2, MAX_SEG_REP);
            }
        repeticiones++;
    }
    parar_carga = 1;
    DosWaitThread(&tid, DCWW_WAIT);
    s0_dec("carga", "repeticiones", repeticiones);
    s0_dec("carga", "vueltas_no_cero", vueltas_carga != 0);
}

/* --- Case 1: sharing matrix -------------------------------------------------- */

static const ULONG modos[] = {OPEN_SHARE_DENYREADWRITE, OPEN_SHARE_DENYWRITE, OPEN_SHARE_DENYREAD,
                              OPEN_SHARE_DENYNONE};
static const char *const modo_nombre[] = {"drw", "dw", "dr", "dn"};
static const ULONG accesos[] = {OPEN_ACCESS_READONLY, OPEN_ACCESS_WRITEONLY, OPEN_ACCESS_READWRITE};
static const char *const acceso_nombre[] = {"r", "w", "rw"};

/* "<modo>_<acceso>" of the pair index k (0 to 11). */
static char *par(char *d, ULONG k)
{
    return poner(poner(poner(d, modo_nombre[k / 3]), "_"), acceso_nombre[k % 3]);
}

static ULONG fs_modo(ULONG k)
{
    return modos[k / 3] | accesos[k % 3];
}

static APIRET hijo_abre(ULONG modo, RESULTCODES *res)
{
    mem->modo = modo;
    return lanzar("ABRIR", EXEC_SYNC, res);
}

static void compartir(void)
{
    ULONG k1, k2, h1, h2, a;
    APIRET rc, rc2;
    RESULTCODES res;
    char *p;

    rc = vaciar(en_trabajo("COMP.TMP"));
    if (rc != 0) {
        s0_dec("compartir", "vaciar", rc);
        return;
    }
    poner(mem->ruta, ruta);
    for (k1 = 0; k1 < 12; k1++)
        for (k2 = 0; k2 < 12; k2++) {
            p = par(campo, k1);
            p = poner(p, "__");
            par(p, k2);
            rc = abrir(ruta, &h1, &a, OPEN_ACTION_OPEN_IF_EXISTS, fs_modo(k1) | OPEN_FLAGS_NOINHERIT);
            if (rc != 0) {
                s0_dec("primera", campo, rc);
                continue;
            }
            /* Second open from this process. */
            rc2 = abrir(ruta, &h2, &a, OPEN_ACTION_OPEN_IF_EXISTS, fs_modo(k2) | OPEN_FLAGS_NOINHERIT);
            if (rc2 == 0)
                DosClose(h2);
            s0_dec("mismo", campo, rc2);
            /* Second open from a child. */
            rc = hijo_abre(fs_modo(k2), &res);
            if (rc != 0)
                s0_dec("hijo_exec", campo, rc);
            else {
                s0_dec("hijo", campo, res.codeResult);
                if (res.codeTerminate != 0)
                    s0_dec("hijo_terminate", campo, res.codeTerminate);
            }
            s0_dec("cerrar", campo, DosClose(h1));
            /* A denied open again, with the first handle closed. */
            if (rc2 != 0) {
                rc2 = abrir(ruta, &h2, &a, OPEN_ACTION_OPEN_IF_EXISTS, fs_modo(k2) | OPEN_FLAGS_NOINHERIT);
                if (rc2 == 0)
                    DosClose(h2);
                s0_dec("mismo_cerrado", campo, rc2);
            }
            if (rc == 0 && res.codeResult != 0) {
                rc = hijo_abre(fs_modo(k2), &res);
                s0_dec("hijo_cerrado", campo, rc != 0 ? 0xFFFFFFFFu : res.codeResult);
            }
        }
    s0_dec("compartir", "borrar", DosDelete(ruta));
}

/* --- Case 7: basic cases --------------------------------------------------- */

static void basico_abrir(const char *caso, const char *r, ULONG flags, ULONG modo, ULONG cb, ULONG *h)
{
    ULONG a = NADA;
    APIRET rc;

    *h = NADA;
    rc = DosOpen(r, h, &a, cb, FILE_NORMAL, flags, modo | OPEN_FLAGS_NOINHERIT, 0);
    s0_dec(caso, "apiret", rc);
    s0_hex(caso, "accion", a);
    s0_hex(caso, "handle", *h);
    /* A failed DosOpen may still write *phf (ArcaOS writes 0, the first
     * run of 10 November 2026): the APIRET decides, never the handle. */
    if (rc != 0)
        *h = NADA;
}

static void basico_rw(const char *caso, ULONG h, int escribir, const void *b, ULONG n)
{
    ULONG cb = NADA, antes = posicion(h);
    APIRET rc = escribir ? DosWrite(h, b, n, &cb) : DosRead(h, (void *)b, n, &cb);

    s0_dec(caso, "apiret", rc);
    s0_hex(caso, "pcb", cb);
    s0_hex(caso, "pos_antes", antes);
    s0_hex(caso, "pos", posicion(h));
}

static void basicos(void)
{
    static const char diez[] = "0123456789";
    char b[100];
    ULONG h, h2, tam = NADA;
    const char *r;

    r = en_trabajo("BAS.TMP");
    DosDelete(r);
    /* pulAction: create, open, replace; open an existing one with both flags. */
    basico_abrir("crear", r, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_FAIL_IF_EXISTS,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0, &h);
    if (h == NADA)
        return;
    basico_rw("escribir_10", h, 1, diez, 10);
    basico_rw("escribir_0", h, 1, diez, 0);
    s0_dec("cerrar_crear", "apiret", DosClose(h));
    basico_abrir("abrir", r, OPEN_ACTION_FAIL_IF_NEW | OPEN_ACTION_OPEN_IF_EXISTS,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0, &h);
    basico_rw("leer_0", h, 0, b, 0);
    basico_rw("leer_100", h, 0, b, 100);
    s0_texto("leer_100", "datos", b, 10);
    basico_rw("leer_fin", h, 0, b, 100);
    DosClose(h);
    basico_abrir("abrir_ambas", r, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_OPEN_IF_EXISTS,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0, &h);
    DosClose(h);
    basico_abrir("existe_falla", r, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_FAIL_IF_EXISTS,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0, &h);
    if (h != NADA)
        DosClose(h);
    basico_abrir("reemplazar", r, OPEN_ACTION_FAIL_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0, &h);
    if (h != NADA) {
        DosSetFilePtr(h, 0, FILE_END, &tam);
        s0_hex("reemplazar", "tam", tam);
        DosClose(h);
    }
    /* Read-only handle: DosWrite on it. */
    basico_abrir("solo_lectura", r, OPEN_ACTION_OPEN_IF_EXISTS, OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY, 0, &h);
    if (h != NADA) {
        basico_rw("escribir_solo_lectura", h, 1, diez, 10);
        DosClose(h);
    }
    /* Replace with cbFile != 0 and read-only access (cp1.inf, toc:759). */
    basico_abrir("reemplazar_cb_solo_lectura", r, OPEN_ACTION_REPLACE_IF_EXISTS,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY, 100, &h);
    if (h != NADA)
        DosClose(h);
    /* Invalid sharing mode (0 and 0x50) and access mode (3). */
    basico_abrir("compartir_0", r, OPEN_ACTION_OPEN_IF_EXISTS, OPEN_ACCESS_READWRITE, 0, &h);
    if (h != NADA)
        DosClose(h);
    basico_abrir("compartir_50", r, OPEN_ACTION_OPEN_IF_EXISTS, 0x50u | OPEN_ACCESS_READWRITE, 0, &h);
    if (h != NADA)
        DosClose(h);
    basico_abrir("acceso_3", r, OPEN_ACTION_OPEN_IF_EXISTS, OPEN_SHARE_DENYNONE | 3u, 0, &h);
    if (h != NADA)
        DosClose(h);
    s0_dec("borrar", "apiret", DosDelete(r));
    /* A missing file without OPEN_ACTION_CREATE_IF_NEW. */
    basico_abrir("inexistente", en_trabajo("NOEXISTE.TMP"), OPEN_ACTION_FAIL_IF_NEW | OPEN_ACTION_OPEN_IF_EXISTS,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0, &h);
    if (h != NADA)
        DosClose(h);
    /* Handle 0: close standard input and open a file. */
    s0_dec("cerrar_0", "apiret", DosClose(0));
    r = en_trabajo("CERO.TMP");
    basico_abrir("handle_0", r, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0, &h);
    if (h != NADA) {
        basico_rw("handle_0_escribir", h, 1, diez, 10);
        DosSetFilePtr(h, 0, FILE_BEGIN, &tam);
        basico_rw("handle_0_leer", h, 0, b, 100);
        basico_abrir("handle_0_otro", r, OPEN_ACTION_OPEN_IF_EXISTS, OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0,
                     &h2);
        if (h2 != NADA)
            DosClose(h2);
        s0_dec("handle_0_cerrar", "apiret", DosClose(h));
    }
    s0_dec("handle_0_borrar", "apiret", DosDelete(r));
}

/* --- Case 6: nearly full drive ----------------------------------------------- */

static void lleno(const char *unidad)
{
    static const ULONG tams[] = {0x10000u, 0x1000u, 512u, 1u};
    ULONG *buf = 0, h, a, t, n, cb, antes, despues, tam, total = 0, i;
    APIRET rc;
    char *p;

    p = poner(ruta, "");
    for (i = 0; unidad[i] && unidad[i] != ' ' && i < 3; i++)
        *p++ = unidad[i];
    poner(p, "\\S0LLENO.TMP");
    s0_texto("lleno", "ruta", ruta, 32);
    if (DosAllocMem((void **)&buf, 0x10000u, PAG_READ | PAG_WRITE | PAG_COMMIT) != 0)
        return;
    for (i = 0; i < 0x4000u; i++)
        buf[i] = (1u << 28) | i;
    rc = abrir(ruta, &h, &a, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
               OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE | OPEN_FLAGS_FAIL_ON_ERROR | OPEN_FLAGS_NOINHERIT);
    s0_dec("lleno", "abrir", rc);
    if (rc != 0) {
        s0_dec("lleno", "hueco", 1);
        return;
    }
    for (t = 0; t < 4; t++) {
        nombre2(nombre, "lleno_", "", tams[t], 1);
        for (n = 0;; n++) {
            antes = posicion(h);
            cb = NADA;
            rc = DosWrite(h, buf, tams[t], &cb);
            if (rc == 0 && cb == tams[t]) {
                total += cb;
                if (total > LIMITE_LLENO)
                    break;
                continue;
            }
            despues = posicion(h);
            tam = NADA;
            DosSetFilePtr(h, 0, FILE_END, &tam);
            s0_dec(nombre, "escrituras", n);
            s0_dec(nombre, "apiret", rc);
            s0_hex(nombre, "pcb", cb);
            s0_hex(nombre, "pos_antes", antes);
            s0_hex(nombre, "pos", despues);
            s0_hex(nombre, "tam", tam);
            DosSetFilePtr(h, (long)despues, FILE_BEGIN, &tam);
            break;
        }
        if (total > LIMITE_LLENO) {
            s0_dec("lleno", "limite", 1);
            s0_dec("lleno", "hueco", 1);
            break;
        }
    }
    s0_dec("lleno", "cerrar", DosClose(h));
    s0_dec("lleno", "borrar", DosDelete(ruta));
}

/* --- FACHADA: what the facade of S12 R4 must translate --------------------- */

#define MAX_ABIERTOS 10000u  /* repeated opens: stop here if none fails */
#define CB_LLENO 0x200000u   /* 2 MB: more than a 1.44 MB diskette holds */

static char largo[600];

/* "<d:>\<archivo>" in ruta, from the first word of unidad. */
static const char *en_unidad(const char *unidad, const char *archivo)
{
    char *p = ruta;
    ULONG i;

    for (i = 0; unidad[i] && unidad[i] != ' ' && i < 3; i++)
        *p++ = unidad[i];
    poner(poner(p, "\\"), archivo);
    return ruta;
}

/* The existing file BITS.TMP with 10 bytes, closed. */
static APIRET preparar_bits(void)
{
    ULONG h, a, cb;
    APIRET rc = abrir(en_trabajo("BITS.TMP"), &h, &a, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                      OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE);

    if (rc != 0)
        return rc;
    DosWrite(h, "0123456789", 10, &cb);
    DosClose(h);
    return 0;
}

/* DosOpen of r with flags and modo; records apiret and accion (and the size
 * of an opened file), then closes it. */
static void abrir_registrar(const char *caso, const char *r, ULONG flags, ULONG modo, ULONG cb)
{
    ULONG h = NADA, a = NADA, tam = NADA;
    APIRET rc = DosOpen(r, &h, &a, cb, FILE_NORMAL, flags, modo, 0);

    s0_hex(caso, "flags", flags);
    s0_hex(caso, "modo", modo);
    s0_dec(caso, "apiret", rc);
    s0_hex(caso, "accion", a);
    if (rc == 0) {
        DosSetFilePtr(h, 0, FILE_END, &tam);
        s0_hex(caso, "tam", tam);
        s0_dec(caso, "cerrar", DosClose(h));
    } else {
        s0_hex(caso, "handle", h);   /* phf of a failed DosOpen (S12 R5) */
    }
}

/* Every bit of fsOpenMode, then of fsOpenFlags, alone over a base that opens
 * the existing file: OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY and
 * OPEN_ACTION_OPEN_IF_EXISTS. A bit already in the base repeats it. */
static void bits(void)
{
    const ULONG base_modo = OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY;
    const ULONG base_flags = OPEN_ACTION_FAIL_IF_NEW | OPEN_ACTION_OPEN_IF_EXISTS;
    ULONG b;
    APIRET rc;

    for (b = 0; b < 64; b++) {
        rc = preparar_bits();
        if (b < 32)
            nombre2(nombre, "modo_bit", "", b, 1);
        else
            nombre2(nombre, "flags_bit", "", b - 32, 1);
        if (rc != 0) {
            s0_dec(nombre, "preparar", rc);
            continue;
        }
        if (b < 32)
            abrir_registrar(nombre, ruta, base_flags, base_modo | (1u << b), 0);
        else
            abrir_registrar(nombre, ruta, base_flags | (1u << (b - 32)), base_modo, 0);
    }
    s0_dec("bits", "borrar", DosDelete(en_trabajo("BITS.TMP")));
}

/* A new file in the working folder whose last component has n characters:
 * the length of the whole path goes with it. */
static void nombre_largo(const char *caso, ULONG n)
{
    ULONG i, a = NADA, h = NADA, largo_ruta;
    char *p = poner(largo, dir_trabajo);
    APIRET rc;

    for (i = 0; i < n; i++)
        *p++ = (char)('A' + i % 26);
    *p = 0;
    largo_ruta = (ULONG)(p - largo);
    rc = DosOpen(largo, &h, &a, 0, FILE_NORMAL, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0);
    s0_dec(caso, "componente", n);
    s0_dec(caso, "largo_ruta", largo_ruta);
    s0_dec(caso, "apiret", rc);
    s0_hex(caso, "accion", a);
    if (rc == 0) {
        DosClose(h);
        s0_dec(caso, "borrar", DosDelete(largo));
    } else {
        s0_hex(caso, "handle", h);
    }
}

/* abrir_registrar creating r, which is deleted if it was created. */
static void crear_borrar(const char *caso, const char *r)
{
    ULONG h = NADA, a = NADA;
    APIRET rc = DosOpen(r, &h, &a, 0, FILE_NORMAL, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                        OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0);

    s0_dec(caso, "apiret", rc);
    s0_hex(caso, "accion", a);
    if (rc == 0) {
        DosClose(h);
        s0_dec(caso, "borrar", DosDelete(r));
    } else {
        s0_hex(caso, "handle", h);
    }
}

static void nombres(void)
{
    static const ULONG componentes[] = {255u, 256u, 260u, 261u};
    ULONG i, dir = 0;
    const ULONG crear = OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS;
    const ULONG modo = OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE;

    abrir_registrar("unidad_q", "Q:\\X", crear, modo, 0);
    abrir_registrar("carpeta_inexistente", en_trabajo("NOEXISTE\\X.TMP"), crear, modo, 0);
    abrir_registrar("nombre_vacio", "", crear, modo, 0);
    abrir_registrar("comodin_asterisco", en_trabajo("A*.TMP"), crear, modo, 0);
    abrir_registrar("comodin_pregunta", en_trabajo("A?.TMP"), crear, modo, 0);
    /* «/» as a separator, and characters that a name may not hold. */
    crear_borrar("barra_carpeta_inexistente", en_trabajo("NOEXISTE/X.TMP"));
    crear_borrar("barra_final", en_trabajo("B.TMP/"));
    crear_borrar("caracter_menor", en_trabajo("A<B.TMP"));
    crear_borrar("caracter_mayor", en_trabajo("A>B.TMP"));
    crear_borrar("caracter_barra_vertical", en_trabajo("A|B.TMP"));
    crear_borrar("caracter_comillas", en_trabajo("A\"B.TMP"));
    crear_borrar("caracter_dos_puntos", en_trabajo("A:B.TMP"));
    crear_borrar("caracter_control", en_trabajo("A\x01B.TMP"));
    crear_borrar("punto", en_trabajo("."));
    crear_borrar("punto_punto", en_trabajo(".."));
    for (i = 0; i < 4; i++)
        nombre_largo(nombre2(nombre, "componente_", "", componentes[i], 1), componentes[i]);
    /* Whole paths of 259, 260 and 261 characters: the component fills the
     * rest after the working folder. */
    while (dir_trabajo[dir])
        dir++;
    for (i = 259; i <= 261; i++)
        nombre_largo(nombre2(nombre, "ruta_", "", i, 1), i - dir);
}

/* abc.tmp created, ABC.TMP opened. */
static void mayusculas(void)
{
    ULONG h, a;
    APIRET rc = abrir(en_trabajo("abc.tmp"), &h, &a, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                      OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE);

    s0_dec("minusculas_crear", "apiret", rc);
    s0_hex("minusculas_crear", "accion", a);
    if (rc != 0) {
        s0_hex("minusculas_crear", "handle", h);
        return;
    }
    DosClose(h);
    abrir_registrar("mayusculas_abrir", en_trabajo("ABC.TMP"), OPEN_ACTION_FAIL_IF_NEW | OPEN_ACTION_OPEN_IF_EXISTS,
                    OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0);
    s0_dec("mayusculas", "borrar", DosDelete(en_trabajo("ABC.TMP")));
}

/* The same file opened with OPEN_SHARE_DENYNONE until a DosOpen fails. */
static void repetidas(void)
{
    ULONG *hs = 0, n, a;
    APIRET rc = vaciar(en_trabajo("REP.TMP"));

    if (rc != 0) {
        s0_dec("repetidas", "vaciar", rc);
        return;
    }
    if (DosAllocMem((void **)&hs, MAX_ABIERTOS * 4, PAG_READ | PAG_WRITE | PAG_COMMIT) != 0) {
        s0_dec("memoria", "apiret", 8);
        return;
    }
    for (n = 0; n < MAX_ABIERTOS; n++) {
        rc = abrir(ruta, &hs[n], &a, OPEN_ACTION_OPEN_IF_EXISTS, OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY);
        if (rc != 0)
            break;
    }
    s0_dec("repetidas", "abiertas", n);
    s0_dec("repetidas", "apiret", rc);
    if (n == MAX_ABIERTOS)
        s0_dec("repetidas", "limite", 1);
    else
        s0_hex("repetidas", "handle", hs[n]);
    while (n)
        DosClose(hs[--n]);
    s0_dec("repetidas", "borrar", DosDelete(ruta));
}

/* A new file on the drive unidad with cbFile larger than its free space;
 * then whether the file exists, and its size. */
static void sin_espacio(const char *unidad)
{
    const char *r;

    if (*unidad == 0) {
        s0_dec("sin_espacio", "sin_unidad", 1);
        return;
    }
    r = en_unidad(unidad, "S0CBFILE.TMP");
    s0_texto("sin_espacio", "ruta", r, 32);
    DosDelete(r);
    abrir_registrar("sin_espacio", r, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_FAIL_IF_EXISTS,
                    OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, CB_LLENO);
    s0_hex("sin_espacio", "cb_file", CB_LLENO);
    abrir_registrar("sin_espacio_despues", r, OPEN_ACTION_FAIL_IF_NEW | OPEN_ACTION_OPEN_IF_EXISTS,
                    OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY, 0);
    s0_dec("sin_espacio", "borrar", DosDelete(r));
}

static void fachada(const char *unidad)
{
    bits();
    nombres();
    mayusculas();
    repetidas();
    sin_espacio(unidad);
}

/* --- Entry ------------------------------------------------------------------ */

/* The word after the variant in the command line, or "". */
static const char *segunda_palabra(const char *v)
{
    while (*v && *v != ' ')
        v++;
    while (*v == ' ')
        v++;
    return v;
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    const char *v = s0_args(e->linea);
    APIRET rc;

    if (s0_es(v, "ABRIR"))
        return hijo_abrir();
    if (s0_es(v, "ESCRITOR"))
        return hijo_escritor();
    s0_ini("ARCHIVOS");
    /* Processors of the VM: overlap of two writers needs more than one
     * (README of the run of 10 November 2026). */
    rc = 0;
    DosQuerySysInfo(QSV_NUMPROCESSORS, QSV_NUMPROCESSORS, &rc, sizeof rc);
    s0_dec("sistema", "procesadores", rc);
    poner(dir_trabajo, s0_temporal(e->entorno, "S0ARCH\\"));
    s0_texto("trabajo", "dir", dir_trabajo, 64);
    if (s0_es(v, "LLENO")) {
        lleno(segunda_palabra(v));
        return 0;
    }
    /* The working folder comes from S0.CMD; without it every case would only
     * give ERROR_PATH_NOT_FOUND. */
    rc = vaciar(en_trabajo("PRUEBA.TMP"));
    s0_dec("trabajo", "prueba", rc);
    if (rc != 0)
        return 2;
    DosDelete(ruta);
    if (s0_es(v, "BASICOS")) {
        basicos();
        return 0;
    }
    if (s0_es(v, "FACHADA")) {
        fachada(segunda_palabra(v));
        return 0;
    }
    rc = DosAllocSharedMem((void **)&mem, NOMBRE_MEM, sizeof *mem, PAG_READ | PAG_WRITE | PAG_COMMIT);
    s0_dec("memoria", "compartida", rc);
    if (rc != 0)
        return 1;
    s0_llenar(mem, 0, sizeof *mem);
    if (s0_es(v, "COMPARTIR")) {
        compartir();
        return 0;
    }
    rc = DosAllocMem((void **)&lectura, TAM_LECTURA, PAG_READ | PAG_WRITE | PAG_COMMIT);
    s0_dec("memoria", "lectura", rc);
    if (rc != 0)
        return 1;
    if (s0_es(v, "HILOS"))
        concurrencia(0, 1);
    else if (s0_es(v, "PROCESOS"))
        concurrencia(2, 2);
    else
        s0_texto("variante", "desconocida", v, 16);
    return 0;
}
