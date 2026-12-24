/*
 * Exception handling of the guest DOSCALLS.DLL (Spec H7b, R1; D-298, D-299,
 * D-303, D-305; implementation decisions 1 and 2 of R1). Open Watcom C,
 * without runtime (-zl). The parts that need the registers are in
 * xcptasm.asm.
 *
 * Marks (Spec H7b, «Clasificación de los comportamientos»): [DOC] IBM with
 * locator; [OBS] observed in ArcaOS 20.45 (runs docs/investigacion/s0/
 * 2026-11-24/, 2026-12-01b/ and 2026-12-01c/; report
 * docs/investigacion/h7b/2026-12-01/README.md); [INF] inferred; [PROV]
 * provisional; [PROPIA] not observable by the applications.
 *
 * - 354 DosSetExceptionHandler: links the record at the head of fs:[0];
 *   returns 0 [DOC cp1.inf toc:1574; OBS CADENA: prev_structure −1 in the
 *   first record].
 * - 355 DosUnsetExceptionHandler: unlinks the record wherever it is, without
 *   touching the others; 87 if it is not in the chain [DOC toc:1923; OBS
 *   CADENA, QUITAR_MEDIO].
 * - Dispatcher (not exported): from fs:[0], LIFO [DOC cp2.inf toc:811; OBS
 *   CADENA]. While a handler runs, fs:[0] is a record of DOSCALLS (DISP) and
 *   afterwards the one that was there [OBS PILA and every variant; that
 *   ArcaOS inserts a record is INF, the way is PROPIA]. A dispatch that finds
 *   a DISP marks the handlers up to its record, already called, with
 *   EH_NESTED_CALL; the rest, without it; NestedExceptionReportRecord stays
 *   0 [OBS ANIDADA; DOC toc:820]. Each record must lie in the stack of the
 *   thread (TIB) [D-305 (2)]; otherwise the process ends with TC_EXCEPTION and
 *   the number of the exception, without notice [PROV]. If the next record is
 *   not at a higher address, after calling the current handler the process
 *   ends silently with TC_EXIT and 0 [OBS DESORDEN; D-305 (1)].
 *   XCPT_CONTINUE_EXECUTION continues a continuable exception; any other
 *   value is XCPT_CONTINUE_SEARCH [PROPIA: XCPT_CONTINUE_STOP and invalid
 *   values were not observed].
 * - 356 DosRaiseException: the report record is a copy with the flags of the
 *   caller limited to EH_NONCONTINUABLE (bsexcpt.h: the user may only set
 *   that flag), NestedExceptionReportRecord 0 and ExceptionAddress = the EIP
 *   of the context [OBS CADENA dir_es_eip=1]; ContextFlags 7 [OBS]. Continuing
 *   loads the context through monitor.context (decision 2): it returns to the
 *   caller with 0 [DOC toc:1407; OBS] and its registers.
 * - 357 DosUnwindException [DOC cp1.inf toc:1931 to toc:1934]: XCPT_UNWIND
 *   with EH_UNWINDING, ContextFlags 3 and ExceptionAddress = EIP of the
 *   context, to the handlers above the target, each one unlinked after its
 *   call; then the control goes to pTargetIP with the ESP of the caller after
 *   the return [OBS DESENROLLAR: 12 bytes below the ESP before pushing its
 *   three arguments]. END_OF_CHAIN unwinds every handler and also goes to
 *   the target [OBS]. 0 is the exit unwind: EH_UNWINDING | EH_EXIT_UNWIND
 *   [OBS UNWIND0] and the thread ends through DosExit(EXIT_THREAD, 0) [DOC
 *   toc:1931; the 0 is INF: errorlevel 0 observed], without notice [OBS
 *   UNWIND0]. During an unresolved termination of the thread, 0 is a DosExit
 *   inside it (the same control and bound, below) [decision 4 of R1, point 2
 *   of 2 December 2026]. A target that is not in
 *   the chain ends the process [OBS DESENR_AUSENTE: errorlevel 99 and code
 *   0026] with TC_EXCEPTION [INF] and the 16 low bits of XCPT_UNWIND, without
 *   calling any handler [PROV]; DOC toc:1934 lists a return of 1 (D-178).
 * - Unresolved termination (D-303; Spec H7b, section 4): XCPT_PROCESS_TERMINATE
 *   with EH_NONCONTINUABLE to every handler, then XCPT_UNWIND with
 *   EH_UNWINDING | EH_EXIT_UNWIND | EH_NESTED_CALL and the notice as
 *   NestedExceptionReportRecord, then DOS_XCPT_END with the number of the
 *   original exception [OBS BUSCAR, NOCONT_HIJO]. XCPT_NONCONTINUABLE_EXCEPTION
 *   is never delivered [OBS; differs from DOC toc:857, D-178]. The state of
 *   each thread is fixed at the first entry with the number (RESULTCODES):
 *   no path restarts the termination. A DosExit inside the notice (wrapper of
 *   234, decision 1) gives a second notice with EH_NONCONTINUABLE |
 *   EH_NESTED_CALL, XCPT_UNWIND with EH_UNWINDING | EH_EXIT_UNWIND and the
 *   end with the saved codes [OBS hijo_nocont]; a DosExit inside the second
 *   notice ends at once with them [PROV]; EXIT_THREAD is the same as
 *   EXIT_PROCESS [PROV, not observed]. One control per thread for the notice
 *   and the exit unwind: a DosExit in either one, the first time, gives the
 *   second notice and the second unwind; any later one ends at once. So a
 *   termination has at most two notices and two unwinds, and the RESULTCODES
 *   are always those of the first cause [decisions 3 and 4 of R1].
 * - Normal exit of a thread (Spec H7b, R3; D-303, 2): DosExit with EXIT_PROCESS
 *   or EXIT_THREAD, the return of the function of a thread and the return of
 *   the entry of the EXE (trampolin.asm) give the same notice and the same exit
 *   unwind to the chain of the thread that exits, and then the stub of DosExit
 *   with its action and code [OBS DOSEXIT, DOSEXIT_HILO, RETORNO];
 *   ExceptionAddress is not the EIP of the context in either one [OBS
 *   dir_es_eip=0; the value is PROPIA]. With an empty chain, straight to the
 *   stub. The same state per thread keeps the cause: a DosExit, an unresolved
 *   exception or an invalid chain inside it keeps the action and the code of
 *   the first cause, with the same bound of two notices and two unwinds [PROV:
 *   observed only when the cause is an exception]. The other threads of the
 *   process end without XCPT_ASYNC_PROCESS_TERMINATE: deviation (D-106; D-303,
 *   6).
 * - A signal (Spec H10, H10d, rules 5, 7 and 9), from DOS_SIGNAL_ENTRY with
 *   the frame of the monitor: XCPT_SIGNAL with one parameter, the type. The
 *   x87 state is saved with FNSAVE before the dispatch and restored with
 *   FRSTOR after it, because the handler runs between two instructions of the
 *   program and the context does not carry it [PROV, H7b]. Continuing loads
 *   the context and only then tells os2 the return (DOS_SIGNAL_RETURN, with
 *   the type). Unresolved, it is the termination of D-303 with the number of
 *   XCPT_SIGNAL; os2 gives it codeTerminate 3 and codeResult 0 [OBS n1 to n3].
 *   A nested exception keeps the first cause, as any other (BUG-014).
 * - The state and the chain start clean in every new thread, because a TID is
 *   used again [PROPIA], and in thread 1 restarted for the exit routines of
 *   S13: fs:[0] = END_OF_CHAIN there is OBS for a routine of DosExitList (LISTA)
 *   and INF for TERMINSTANCE.
 */

typedef unsigned long ULONG;

#define NO_ERROR 0u
#define ERROR_INVALID_PARAMETER 87u

/* bsexcpt.h (docs/fuentes.md, «Procesos, handles, pipes y excepciones»). */
#define END_OF_CHAIN 0xFFFFFFFFul
#define XCPT_CONTINUE_EXECUTION 0xFFFFFFFFul
#define EH_NONCONTINUABLE 0x01u
#define EH_UNWINDING 0x02u
#define EH_EXIT_UNWIND 0x04u
#define EH_NESTED_CALL 0x10u
#define XCPT_UNWIND 0xC0000026ul
#define XCPT_PROCESS_TERMINATE 0xC0010001ul
#define EXCEPTION_MAXIMUM_PARAMETERS 4u
#define CONTEXT_CONTROL 0x1u
#define CONTEXT_INTEGER 0x2u
#define CONTEXT_SEGMENTS 0x4u
#define CTX_PALABRAS (0xB0u / 4u)   /* sizeof(CONTEXTRECORD) / 4 */
#define CTX_FLAGS 0u                /* word index of ContextFlags */
#define CTX_EIP (0x9Cu / 4u)
#define CTX_EFLAGS (0xA4u / 4u)
#define EFLAGS_DF 0x400u
/* «DosExit» (docs/fuentes.md). */
#define EXIT_THREAD 0u
/* TIB (lib/os2exec/arranque.h; Control Program API, pp. 40-41). */
#define TIB_PEXCHAIN 0x00u
#define TIB_PSTACK 0x04u
#define TIB_PSTACKLIMIT 0x08u
#define TIB_PTIB2 0x0Cu

/* Causes of os2proc.xcpt_end (idl/os2/os2proc.toml). */
#define FIN_SIN_RESOLVER 1u
#define FIN_REGISTRO 2u
#define FIN_ORDEN 3u
#define FIN_CONTEXTO 4u

/* States per TID [PROPIA]; servers.toml allows TIDs 1 to 15. A TID outside
 * shares the slot 0, which no thread has. */
#define XCPT_MAX_HILOS 64u

typedef struct REP {
    ULONG num;
    ULONG flags;
    struct REP *nested;
    ULONG addr;
    ULONG cparam;
    ULONG info[EXCEPTION_MAXIMUM_PARAMETERS];
} REP;

typedef struct REG REG;
typedef ULONG (__syscall *MANEJADOR)(REP *, REG *, ULONG *, void *);
struct REG {
    REG *prev;
    MANEJADOR handler;
};

/* The record of DOSCALLS in fs:[0] while a handler runs: the record whose handler runs. */
typedef struct {
    REG r;
    REG *establecedor;
} DISP;

/* Private operations (api/doscalls.toml) and the stub of DosExit. */
ULONG __syscall DOS_XCPT_END(ULONG cause, ULONG number, ULONG eip);
ULONG __syscall DOS_XCPT_CONTEXT(ULONG pctx);
ULONG __syscall DOS_SIGNAL_RETURN(ULONG pctx, ULONG signal);
void __syscall DosExit(ULONG action, ULONG result);
/* xcptasm.asm. */
ULONG __syscall xcpt_llamar(MANEJADOR fn, REP *rep, REG *reg, ULONG *ctx, void *disp, ULONG df);
void __syscall dos_exit_envoltorio(ULONG action, ULONG result);

extern ULONG fs_leer(ULONG off);
#pragma aux fs_leer = "mov eax, fs:[eax]" parm [eax] value [eax] modify exact [eax];
extern void fs_escribir(ULONG off, ULONG v);
#pragma aux fs_escribir = "mov fs:[eax], edx" parm [eax] [edx] modify exact [];
/* The x87 state around the dispatch of a signal: 108 bytes with a USE32 operand
 * (IBM ALP reference, alpref.inf toc:2075; docs/fuentes.md, row of FNSAVE). */
#define FPU_BYTES 108u
extern void fpu_save(void *area);
#pragma aux fpu_save = "fnsave [eax]" parm [eax] modify exact [];
extern void fpu_restore(void *area);
#pragma aux fpu_restore = "frstor [eax]" parm [eax] modify exact [];

static struct estado {
    ULONG activa;      /* a termination is in course */
    ULONG salida;      /* its cause is a normal exit, with accion and codigo (R3) */
    ULONG accion, codigo;
    ULONG numero;      /* number of the original exception: its RESULTCODES */
    ULONG eip;         /* its ExceptionAddress, for the log of os2 */
    ULONG segundo;     /* the second notice was delivered */
    ULONG *ctx;        /* context of the original exception */
    REP aviso1, aviso2;
} estados[XCPT_MAX_HILOS];

static struct estado *estado(void)
{
    ULONG tid = *(ULONG *)fs_leer(TIB_PTIB2);   /* tib2_ultid */

    return &estados[tid < XCPT_MAX_HILOS ? tid : 0];
}

/* The end of the thread or of the process. Inside a normal exit, always the
 * one of the first cause [PROV], through the stub of DosExit. Inside a
 * termination by an unresolved exception, also the first cause: its number
 * and its EIP, never the diagnosis of a nested failure (D-303, 3; BUG-014). */
static void fin(ULONG causa, ULONG numero, ULONG eip)
{
    struct estado *t = estado();

    if (t->activa && t->salida) {
        DosExit(t->accion, t->codigo);
        for (;;)
            ;
    }
    if (t->activa) {
        causa = FIN_SIN_RESOLVER;
        numero = t->numero;
        eip = t->eip;
    }
    DOS_XCPT_END(causa, numero, eip);
    for (;;)
        ;
}

/* The record lies in the stack of the thread, [tib_pstack, tib_pstacklimit) [D-305 (2)]. */
static int valido(const REG *r)
{
    ULONG d = (ULONG)r, base = fs_leer(TIB_PSTACK), tope = fs_leer(TIB_PSTACKLIMIT);

    return d >= base && d < tope && tope - d >= sizeof(REG);
}

/* The handler of a DISP: it is never called by DOSCALLS, and passes anything on. */
static ULONG __syscall centinela(REP *rep, REG *reg, ULONG *ctx, void *disp)
{
    (void)rep;
    (void)reg;
    (void)ctx;
    (void)disp;
    return 0;
}

static void copiar_ctx(ULONG *a, const ULONG *de)
{
    ULONG i;

    for (i = 0; i < CTX_PALABRAS; i++)
        a[i] = de[i];
}

static void armar(REP *r, ULONG num, ULONG flags, REP *nested, ULONG addr)
{
    ULONG i;

    r->num = num;
    r->flags = flags;
    r->nested = nested;
    r->addr = addr;
    r->cparam = 0;
    for (i = 0; i < EXCEPTION_MAXIMUM_PARAMETERS; i++)
        r->info[i] = 0;
}

/* Calls the handler of r with its DISP at the head of fs:[0]; restores fs:[0]
 * if the handler left the DISP there. */
static ULONG llamar(REG *r, REP *rep, ULONG *ctx)
{
    DISP d;
    ULONG res;

    d.r.prev = (REG *)fs_leer(TIB_PEXCHAIN);
    d.r.handler = centinela;
    d.establecedor = r;
    fs_escribir(TIB_PEXCHAIN, (ULONG)&d);
    res = xcpt_llamar(r->handler, rep, r, ctx, &d, (ctx[CTX_EFLAGS] & EFLAGS_DF) != 0);
    if (fs_leer(TIB_PEXCHAIN) == (ULONG)&d)
        fs_escribir(TIB_PEXCHAIN, (ULONG)d.r.prev);
    return res;
}

/* The record that follows r, or ends the process: END_OF_CHAIN, or a higher address [OBS DESORDEN]. */
static REG *siguiente(const REG *r)
{
    REG *s = r->prev;

    if ((ULONG)s != END_OF_CHAIN && (ULONG)s <= (ULONG)r)
        fin(FIN_ORDEN, 0, 0);
    return s;
}

#define CONTINUAR 1
#define SIN_RESOLVER 0

/* Dispatch of rep: CONTINUAR, or SIN_RESOLVER at the end of the chain or
 * when a non-continuable exception is continued [OBS NOCONT]. */
static int despachar(REP *rep, ULONG *ctx)
{
    REG *r = (REG *)fs_leer(TIB_PEXCHAIN), *hasta = 0;
    ULONG base = rep->flags;

    while ((ULONG)r != END_OF_CHAIN) {
        if (!valido(r))
            fin(FIN_REGISTRO, rep->num, rep->addr);
        if (r->handler == centinela) {
            hasta = ((DISP *)r)->establecedor;
        } else {
            rep->flags = base | (hasta != 0 && (ULONG)r <= (ULONG)hasta ? EH_NESTED_CALL : 0u);
            if (llamar(r, rep, ctx) == XCPT_CONTINUE_EXECUTION)
                return (base & EH_NONCONTINUABLE) ? SIN_RESOLVER : CONTINUAR;
        }
        r = siguiente(r);
    }
    return SIN_RESOLVER;
}

/* A notice or an exit unwind of the termination: every handler, whatever it
 * returns; an invalid record or the order stop it, and the end keeps the
 * saved codes [PROV]. */
static void notificar(REP *rep, ULONG *ctx)
{
    REG *r = (REG *)fs_leer(TIB_PEXCHAIN), *s;

    while ((ULONG)r != END_OF_CHAIN && valido(r)) {
        if (r->handler != centinela)
            llamar(r, rep, ctx);
        s = r->prev;
        if ((ULONG)s != END_OF_CHAIN && (ULONG)s <= (ULONG)r)
            return;
        r = s;
    }
}

/* The exit unwind of the termination, with ContextFlags 3 [OBS]. */
static void desenrollar_salida(ULONG flags, REP *aviso, const ULONG *ctx, ULONG addr)
{
    REP u;
    ULONG c[CTX_PALABRAS];

    copiar_ctx(c, ctx);
    c[CTX_FLAGS] = CONTEXT_CONTROL | CONTEXT_INTEGER;
    armar(&u, XCPT_UNWIND, flags, aviso, addr);
    notificar(&u, c);
}

/* The first notice, the first unwind and the end. The unwind: ExceptionAddress is
 * not the EIP of the context [OBS dir_es_eip=0; the value is PROPIA]. Never returns. */
static void avisar(struct estado *t, ULONG *ctx, ULONG dir_aviso, ULONG dir_des)
{
    t->ctx = ctx;
    armar(&t->aviso1, XCPT_PROCESS_TERMINATE, EH_NONCONTINUABLE, 0, dir_aviso);
    notificar(&t->aviso1, ctx);
    desenrollar_salida(EH_UNWINDING | EH_EXIT_UNWIND | EH_NESTED_CALL, &t->aviso1, ctx, dir_des);
    fin(FIN_SIN_RESOLVER, t->numero, t->eip);
}

/* Unresolved termination (D-303, 1). Never returns. */
static void terminar_sin_resolver(const REP *orig, ULONG *ctx)
{
    struct estado *t = estado();

    if (t->activa)
        fin(FIN_SIN_RESOLVER, t->numero, t->eip);   /* no path restarts it */
    t->activa = 1;
    t->numero = orig->num;
    t->eip = orig->addr;
    /* The notice: ExceptionAddress = EIP of the context [OBS BUSCAR, NOCONT: dir_es_eip=1]. */
    avisar(t, ctx, ctx[CTX_EIP], (ULONG)terminar_sin_resolver);
}

void __syscall xcpt_dosexit_reentrada(ULONG action, ULONG result);

/* --- Exports ------------------------------------------------------------------------- */

ULONG __syscall dos_set_exception_handler(REG *r)
{
    r->prev = (REG *)fs_leer(TIB_PEXCHAIN);
    fs_escribir(TIB_PEXCHAIN, (ULONG)r);
    return NO_ERROR;
}

ULONG __syscall dos_unset_exception_handler(REG *r)
{
    REG *ant = 0, *c = (REG *)fs_leer(TIB_PEXCHAIN);

    /* The search stops at an invalid record or at the order, as the dispatcher [PROPIA]. */
    while ((ULONG)c != END_OF_CHAIN && valido(c)) {
        if (c == r) {
            if (ant == 0)
                fs_escribir(TIB_PEXCHAIN, (ULONG)r->prev);
            else
                ant->prev = r->prev;
            return NO_ERROR;
        }
        if ((ULONG)c->prev != END_OF_CHAIN && (ULONG)c->prev <= (ULONG)c)
            break;
        ant = c;
        c = c->prev;
    }
    return ERROR_INVALID_PARAMETER;
}

/* 356, from dos_raise_exception with the context of the caller. Never returns. */
void __syscall xcpt_raise_c(const REP *p, ULONG *ctx)
{
    REP rep;
    ULONG i;

    armar(&rep, p->num, p->flags & EH_NONCONTINUABLE, 0, ctx[CTX_EIP]);
    rep.cparam = p->cparam;
    for (i = 0; i < EXCEPTION_MAXIMUM_PARAMETERS && i < p->cparam; i++)
        rep.info[i] = p->info[i];
    if (despachar(&rep, ctx) == CONTINUAR) {
        DOS_XCPT_CONTEXT((ULONG)ctx);   /* does not return if the monitor loads it */
        fin(FIN_CONTEXTO, rep.num, rep.addr);
    }
    terminar_sin_resolver(&rep, ctx);
}

/* 357, from dos_unwind_exception. Never returns. */
void __syscall xcpt_unwind_c(REG *destino, ULONG ip, const REP *p, ULONG *ctx)
{
    REG *r;
    REP u;
    ULONG salida = destino == 0, i;

    /* An exit unwind during an unresolved termination respects its state: the
     * saved RESULTCODES and the bound, as a DosExit inside it. */
    if (salida && estado()->activa)
        xcpt_dosexit_reentrada(EXIT_THREAD, 0);
    if (!salida && (ULONG)destino != END_OF_CHAIN) {
        for (r = (REG *)fs_leer(TIB_PEXCHAIN); r != destino; r = r->prev) {
            if ((ULONG)r == END_OF_CHAIN || !valido(r) ||
                ((ULONG)r->prev != END_OF_CHAIN && (ULONG)r->prev <= (ULONG)r))
                /* Not in the chain [OBS DESENR_AUSENTE]; during a termination, the first codes [PROV]. */
                fin(FIN_SIN_RESOLVER, estado()->activa ? estado()->numero : XCPT_UNWIND, ctx[CTX_EIP]);
        }
    }
    armar(&u, XCPT_UNWIND, 0, 0, ctx[CTX_EIP]);
    if (p != 0) {
        /* The record of the caller, as an unwind [INF: not observed]. */
        u.num = p->num;
        u.cparam = p->cparam;
        for (i = 0; i < EXCEPTION_MAXIMUM_PARAMETERS && i < p->cparam; i++)
            u.info[i] = p->info[i];
    }
    u.flags = EH_UNWINDING | (salida ? EH_EXIT_UNWIND : 0u);
    ctx[CTX_FLAGS] = CONTEXT_CONTROL | CONTEXT_INTEGER;
    r = (REG *)fs_leer(TIB_PEXCHAIN);
    while ((ULONG)r != END_OF_CHAIN && r != destino) {
        if (!valido(r))
            fin(FIN_REGISTRO, u.num, u.addr);
        if (r->handler != centinela)
            llamar(r, &u, ctx);
        fs_escribir(TIB_PEXCHAIN, (ULONG)r->prev);
        r = siguiente(r);
    }
    if (salida)
        DosExit(EXIT_THREAD, 0);   /* the stub: the remote path of DosExit */
    ctx[CTX_FLAGS] = CONTEXT_CONTROL | CONTEXT_INTEGER | CONTEXT_SEGMENTS;
    ctx[CTX_EIP] = ip;
    DOS_XCPT_CONTEXT((ULONG)ctx);
    fin(FIN_CONTEXTO, u.num, ip);
}

/*
 * An exception of the hardware (Spec H7b, R2; D-297, D-299), from
 * DOS_XCPT_ENTRY with the frame that the monitor wrote: the report record
 * (number, flags 0, NestedExceptionReportRecord 0, ExceptionAddress = the
 * linear EIP of the fault, the parameters of os2) and the context of the fault
 * (ContextFlags 7). The same dispatcher as 356: continuing loads the context
 * through monitor.context (the instruction runs again [OBS CONTINUAR]); an
 * unresolved one is the termination of D-303. Never returns.
 */
void __syscall xcpt_hw_c(REP *rep, ULONG *ctx)
{
    if (despachar(rep, ctx) == CONTINUAR) {
        DOS_XCPT_CONTEXT((ULONG)ctx);   /* does not return if the monitor loads it */
        fin(FIN_CONTEXTO, rep->num, rep->addr);
    }
    terminar_sin_resolver(rep, ctx);
}

/*
 * A signal (Spec H10, H10d), from DOS_SIGNAL_ENTRY with the frame of the
 * monitor: the report record (XCPT_SIGNAL, flags 0, ExceptionAddress = the
 * linear EIP where the program was interrupted, one parameter: the type) and
 * the context of the program (ContextFlags 7). Never returns.
 */
void __syscall xcpt_signal_c(REP *rep, ULONG *ctx)
{
    unsigned char fpu[FPU_BYTES];

    fpu_save(fpu);
    if (despachar(rep, ctx) == CONTINUAR) {
        fpu_restore(fpu);
        DOS_SIGNAL_RETURN((ULONG)ctx, rep->info[0]);   /* does not return if the monitor loads it */
        fin(FIN_CONTEXTO, rep->num, rep->addr);
    }
    terminar_sin_resolver(rep, ctx);
}

/* --- Wrapper of DosExit (decision 1 of R1; the normal exit, R3) ---------------------------- */

#define VIA_STUB 0u        /* an empty chain: straight to the stub */
#define VIA_REENTRADA 1u   /* a termination is in course */
#define VIA_AVISO 2u       /* the first exit, with a chain (xcptasm.asm) */

ULONG __syscall xcpt_via_salida(void)
{
    if (estado()->activa)
        return VIA_REENTRADA;
    return fs_leer(TIB_PEXCHAIN) == END_OF_CHAIN ? VIA_STUB : VIA_AVISO;
}

/* A normal exit with the context of the caller; never returns. */
void __syscall xcpt_salida_c(ULONG action, ULONG result, ULONG *ctx)
{
    struct estado *t = estado();

    t->activa = 1;
    t->salida = 1;
    t->accion = action;
    t->codigo = result;
    avisar(t, ctx, (ULONG)dos_exit_envoltorio, (ULONG)dos_exit_envoltorio);
}

/* The start of a thread, or of thread 1 restarted for the exit routines (trampolin.asm). */
void __syscall xcpt_inicio_hilo(void)
{
    struct estado *t = estado();

    t->activa = t->salida = t->segundo = 0;
    fs_escribir(TIB_PEXCHAIN, END_OF_CHAIN);
}

/* A DosExit during the termination; never returns. */
void __syscall xcpt_dosexit_reentrada(ULONG action, ULONG result)
{
    struct estado *t = estado();

    (void)action;   /* EXIT_THREAD is the same as EXIT_PROCESS [PROV] */
    (void)result;   /* the RESULTCODES are those of the first cause [OBS hijo_nocont] */
    if (t->segundo)
        fin(FIN_SIN_RESOLVER, t->numero, t->eip);   /* inside the second notice [PROV] */
    t->segundo = 1;
    /* ExceptionAddress is not the EIP of the context [OBS hijo_nocont2 dir_es_eip=0; the value is PROPIA]. */
    armar(&t->aviso2, XCPT_PROCESS_TERMINATE, EH_NONCONTINUABLE | EH_NESTED_CALL, &t->aviso1,
          (ULONG)dos_exit_envoltorio);
    notificar(&t->aviso2, t->ctx);
    desenrollar_salida(EH_UNWINDING | EH_EXIT_UNWIND, &t->aviso2, t->ctx, (ULONG)dos_exit_envoltorio);
    fin(FIN_SIN_RESOLVER, t->numero, t->eip);
}
