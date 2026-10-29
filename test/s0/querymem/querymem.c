/*
 * QUERYMEM.EXE (Spec S0, group D, as amended by Spec S10, R6b; D-237). Dual:
 * imports DosWrite, DosQuerySysInfo, DosExit, DosAllocMem, DosFreeMem and
 * DosQueryMem, and QMDLL.DLL. Only addresses relative to the object or to its
 * 64 KB block are written, never absolute addresses of the arenas.
 *   exe_cod, exe_dat  code and initialized data of the EXE: the offset of the
 *              symbol in its 64 KB block, DosQueryMem region by region over
 *              that block, and from the page of the symbol (internal offset)
 *   dll_cod, dll_dat  the same for QMDLL.DLL
 *   pila       the stack of thread 1: from the page of a local variable,
 *              and region by region over its 64 KB block
 *   libre      a 64 KB object of DosAllocMem freed again: a free region of
 *              the private arena
 *   alto, sistema  0x20000000 and 0xF0000000 (pcb = 0x1000)
 *   pcb0       pcb = 0 on a committed object
 *   com        DosAllocMem of 0x3000 bytes with PAG_COMMIT: region by region
 *              over its 64 KB, and from base + 0x1003 with pcb = 0x1000 (not
 *              aligned), base + 0x2000 (last committed page), base + 0x2FFF
 *              with pcb = 1, base + 0x3000 (first reserved page), base +
 *              0xFFFF with pcb = 1 (last byte of the object) and base +
 *              0x10000 (past the object)
 *   res        DosAllocMem of 0x3000 bytes without PAG_COMMIT, region by region
 *   nopag      (added after the run of 29 October 2026) DosAllocMem of
 *              0x2FFF bytes with PAG_COMMIT, region by region: whether the
 *              committed region is 0x2FFF or 0x3000 bytes
 *   ejec, lect, ejec_solo  DosAllocMem of one committed page with
 *              PAG_EXECUTE | PAG_READ, PAG_READ and PAG_EXECUTE: the flags
 *              returned (cp1.inf: Warp returns only PAG_EXECUTE)
 *   cruce      two 64 KB committed objects with the same attributes: whether
 *              they are contiguous and, if so, a query from the lower one
 *              with pcb = 0x20000 (it must stop at the object boundary)
 * QUERYMEM-PCB (-DQM_PCB) and QUERYMEM-FLAG (-DQM_FLAG), one process each:
 * DosQueryMem with pcb = NULL and with pFlag = NULL under the exception
 * handler of lib/xcpt.c (D-160); if it returns, its APIRET.
 * QUERYMI.EXE (-DQM_INVALIDO; added after the run of 29 October 2026), one
 * process per argument: pcb or pFlag not NULL and invalid, a read-only page
 * (PCBRO, FLAGRO) or a freed address (PCBLIBRE, FLAGLIBRE), under the same
 * handler; if it returns, its APIRET.
 */

#include "s0.h"

#define BLOQUE 0x10000u
#define PAGINA 0x1000u
#define TRAMOS 16

ULONG __syscall QmdllCodigo(void);
ULONG __syscall QmdllDatos(void);

#if !defined(QM_PCB) && !defined(QM_FLAG) && !defined(QM_INVALIDO)

static ULONG dato_exe = 0x5EED0000u;   /* initialized: in the data object */
static const char HEX[] = "0123456789abcdef";

/* Field «t<i>_<sufijo>» of region i (one hexadecimal digit). */
static const char *campo_tramo(ULONG i, const char *sufijo)
{
    static char campo[16];
    ULONG k = 0;

    campo[0] = 't';
    campo[1] = HEX[i];
    campo[2] = '_';
    while (sufijo[k] != 0 && k < 12) {
        campo[3 + k] = sufijo[k];
        k++;
    }
    campo[3 + k] = 0;
    return campo;
}

/* DosQueryMem region by region over [base, base + tam). */
static void escanear(const char *caso, ULONG base, ULONG tam)
{
    ULONG off = 0, n = 0;

    while (off < tam && n < TRAMOS) {
        ULONG cb = tam - off, fl = 0;
        APIRET rc = DosQueryMem((void *)(base + off), &cb, &fl);

        s0_hex(caso, campo_tramo(n, "off"), off);
        s0_hex(caso, campo_tramo(n, "cb"), cb);
        s0_hex(caso, campo_tramo(n, "flag"), fl);
        s0_dec(caso, campo_tramo(n, "apiret"), rc);
        n++;
        if (rc != 0 || cb == 0)
            break;
        off += cb;
    }
    s0_dec(caso, "tramos", n);
}

/* One query from addr with pcb = cb: «<pre>_apiret», «<pre>_cb» and «<pre>_flag». */
static void consultar(const char *caso, const char *pre, ULONG addr, ULONG cb)
{
    static char c[24];
    ULONG fl = 0, k = 0, j;
    APIRET rc = DosQueryMem((void *)addr, &cb, &fl);
    static const char *const suf[3] = { "_apiret", "_cb", "_flag" };

    for (j = 0; j < 3; j++) {
        const char *s = suf[j];

        k = 0;
        while (pre[k] != 0 && k < 12) {
            c[k] = pre[k];
            k++;
        }
        while (*s != 0)
            c[k++] = *s++;
        c[k] = 0;
        if (j == 0)
            s0_dec(caso, c, rc);
        else
            s0_hex(caso, c, j == 1 ? cb : fl);
    }
}

/* A symbol and its 64 KB block: offset, scan of the block and query from the page of the symbol. */
static void simbolo(const char *caso, ULONG addr)
{
    ULONG base = addr & ~(BLOQUE - 1);

    s0_hex(caso, "off", addr - base);
    escanear(caso, base, BLOQUE);
    consultar(caso, "interno", addr & ~(PAGINA - 1), PAGINA);
}

static void *pedir(const char *caso, ULONG cb, ULONG flags)
{
    void *p = 0;

    s0_dec(caso, "alloc", DosAllocMem(&p, cb, flags));
    return p;
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG local = 0, b, cb, fl, contiguos;
    void *p, *q;

    (void)e;
    s0_ini("QUERYMEM");
    simbolo("exe_cod", (ULONG)sonda);
    simbolo("exe_dat", (ULONG)&dato_exe);
    simbolo("dll_cod", QmdllCodigo());
    simbolo("dll_dat", QmdllDatos());
    simbolo("pila", (ULONG)&local);

    /* A free region of the private arena. */
    p = pedir("libre", BLOQUE, PAG_READ | PAG_WRITE | PAG_COMMIT);
    if (p != 0) {
        s0_dec("libre", "free", DosFreeMem(p));
        consultar("libre", "base", (ULONG)p, PAGINA);
    }

    consultar("alto", "base", 0x20000000u, PAGINA);
    consultar("sistema", "base", 0xF0000000u, PAGINA);

    p = pedir("pcb0", PAGINA, PAG_READ | PAG_WRITE | PAG_COMMIT);
    if (p != 0) {
        cb = 0;
        fl = 0;
        s0_dec("pcb0", "apiret", DosQueryMem(p, &cb, &fl));
        s0_hex("pcb0", "cb", cb);
        s0_hex("pcb0", "flag", fl);
        DosFreeMem(p);
    }

    p = pedir("com", 0x3000u, PAG_READ | PAG_WRITE | PAG_COMMIT);
    if (p != 0) {
        b = (ULONG)p;
        escanear("com", b, BLOQUE);
        consultar("com", "noal", b + 0x1003u, PAGINA);
        consultar("com", "ultcom", b + 0x2000u, PAGINA);
        consultar("com", "ultbyte", b + 0x2FFFu, 1);
        consultar("com", "prires", b + 0x3000u, PAGINA);
        consultar("com", "finobj", b + 0xFFFFu, 1);
        consultar("com", "tras", b + BLOQUE, PAGINA);
        DosFreeMem(p);
    }
    p = pedir("res", 0x3000u, PAG_READ | PAG_WRITE);
    if (p != 0) {
        escanear("res", (ULONG)p, BLOQUE);
        DosFreeMem(p);
    }
    p = pedir("nopag", 0x2FFFu, PAG_READ | PAG_WRITE | PAG_COMMIT);
    if (p != 0) {
        escanear("nopag", (ULONG)p, BLOQUE);
        DosFreeMem(p);
    }
    p = pedir("ejec", PAGINA, PAG_EXECUTE | PAG_READ | PAG_COMMIT);
    if (p != 0) {
        consultar("ejec", "base", (ULONG)p, PAGINA);
        DosFreeMem(p);
    }
    p = pedir("lect", PAGINA, PAG_READ | PAG_COMMIT);
    if (p != 0) {
        consultar("lect", "base", (ULONG)p, PAGINA);
        DosFreeMem(p);
    }
    p = pedir("ejec_solo", PAGINA, PAG_EXECUTE | PAG_COMMIT);
    if (p != 0) {
        consultar("ejec_solo", "base", (ULONG)p, PAGINA);
        DosFreeMem(p);
    }

    /* Two contiguous objects with the same attributes: the scan stops at the boundary. */
    p = pedir("cruce", BLOQUE, PAG_READ | PAG_WRITE | PAG_COMMIT);
    q = pedir("cruce", BLOQUE, PAG_READ | PAG_WRITE | PAG_COMMIT);
    if (p != 0 && q != 0) {
        contiguos = (ULONG)q == (ULONG)p + BLOQUE || (ULONG)p == (ULONG)q + BLOQUE;
        s0_dec("cruce", "contiguos", contiguos);
        if (contiguos)
            consultar("cruce", "doble", (ULONG)p < (ULONG)q ? (ULONG)p : (ULONG)q, 2 * BLOQUE);
    }
    if (p != 0)
        DosFreeMem(p);
    if (q != 0)
        DosFreeMem(q);
    return 0;
}

#elif defined(QM_INVALIDO)

static const char *const casos[] = { "PCBRO", "PCBLIBRE", "FLAGRO", "FLAGLIBRE", 0 };

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    EXCEPTIONREGISTRATIONRECORD reg;
    const char *arg = s0_args(e->linea);
    ULONG cb = PAGINA, fl = 0, i, *malo;
    void *p = 0, *ro = 0, *libre = 0;
    APIRET rc;

    s0_ini("QUERYMEM");
    for (i = 0; casos[i] && !s0_es(arg, casos[i]); i++)
        ;
    if (casos[i] == 0) {
        s0_texto("uso", "argumento", arg, 32);
        return 1;
    }
    s0_dec("objeto", "alloc", DosAllocMem(&p, PAGINA, PAG_READ | PAG_WRITE | PAG_COMMIT));
    s0_dec("ro", "alloc", DosAllocMem(&ro, PAGINA, PAG_READ | PAG_COMMIT));
    s0_dec("libre", "alloc", DosAllocMem(&libre, BLOQUE, PAG_READ | PAG_WRITE | PAG_COMMIT));
    s0_dec("libre", "free", DosFreeMem(libre));
    malo = (ULONG *)(i == 0 || i == 2 ? ro : libre);
    s0_xcpt_caso(casos[i]);
    reg.prev_structure = 0;
    reg.ExceptionHandler = s0_xcpt_manejador;
    s0_dec("manejador", "apiret", DosSetExceptionHandler(&reg));
    if (i < 2)
        rc = DosQueryMem(p, malo, &fl);
    else
        rc = DosQueryMem(p, &cb, malo);
    DosUnsetExceptionHandler(&reg);
    s0_dec(casos[i], "apiret", rc);
    s0_hex(casos[i], "cb", cb);
    s0_hex(casos[i], "flag", fl);
    return 0;
}

#else

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    EXCEPTIONREGISTRATIONRECORD reg;
    ULONG cb = PAGINA, fl = 0;
    void *p = 0;
    APIRET rc;

    (void)e;
    s0_ini("QUERYMEM");
    s0_dec("objeto", "alloc", DosAllocMem(&p, PAGINA, PAG_READ | PAG_WRITE | PAG_COMMIT));
#ifdef QM_PCB
    s0_xcpt_caso("pcb_nulo");
#else
    s0_xcpt_caso("flag_nulo");
#endif
    reg.prev_structure = 0;
    reg.ExceptionHandler = s0_xcpt_manejador;
    s0_dec("manejador", "apiret", DosSetExceptionHandler(&reg));
#ifdef QM_PCB
    (void)cb;
    rc = DosQueryMem(p, 0, &fl);
    DosUnsetExceptionHandler(&reg);
    s0_dec("pcb_nulo", "apiret", rc);
    s0_hex("pcb_nulo", "flag", fl);
#else
    (void)fl;
    rc = DosQueryMem(p, &cb, 0);
    DosUnsetExceptionHandler(&reg);
    s0_dec("flag_nulo", "apiret", rc);
    s0_hex("flag_nulo", "cb", cb);
#endif
    return 0;
}

#endif
