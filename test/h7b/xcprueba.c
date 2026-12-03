/*
 * XCPRUEBA.EXE (Spec H7b, R1): own tests of the exceptions of DOSCALLS in
 * os2sel4, one process per case (D-160), chosen by the first argument; its
 * parent XCLANZA writes the RESULTCODES of each one. The expectations are in
 * scripts/h7b_comprobar.py, from the constants of bsexcpt.h and of the IDL.
 * Exit code 0, or 77 if a context that must be rejected was loaded; never 99
 * (the errorlevel of CMD.EXE for an exception, Spec H7b, section 4).
 *
 * Cases:
 *   REGISTROS    a handler continues 356: ESP, EBX, ESI, EDI and EBP equal,
 *                DF as before and EAX = 0 (decision 2, point 7)
 *   NORMALIZA    the handler puts IOPL 3, VM, TF, NT and reserved bits in the
 *                EFLAGS of the context, and DF, CF and ZF: the first ones
 *                keep their value, the others change (decision 2, point 4)
 *   RECHAZO_CS0, RECHAZO_SS, RECHAZO_SEL, RECHAZO_ILEGIBLE
 *                DOS_XCPT_CONTEXT called directly with a CS of ring 0, a
 *                read-only SS, a selector without descriptor, or an
 *                unreadable record: APIRET 87 and the four preserved
 *                registers unchanged (the vCPU does not change)
 *   RECHAZO_FIN  the handler continues with a CS of ring 0: the process ends
 *                with TC_EXCEPTION and the number (cause 4 of xcpt_end, PROV)
 *   FS0_CORRUPTO fs:[0] outside the stack: TC_EXCEPTION, without calls (PROV)
 *   REG_FUERA    a record in the data object, outside the stack: the same
 *   REENTRADA2   DosExit in the notice and in the second notice: notice,
 *                second notice, end with the first codes; no more calls
 *   REENTRADA_HILO  DosExit(EXIT_THREAD) in the notice: as EXIT_PROCESS (PROV)
 *   SIN_BUCLE    in the notice, a new exception that nobody resolves: the end
 *                with the first codes, no second termination
 *   ANIDADA_SW   a software exception inside a handler: EH_NESTED_CALL for
 *                the handler already called, none for the outer one;
 *                NestedExceptionReportRecord 0
 *   UNWIND_AUSENTE  DosUnwindException to a record outside the chain: the
 *                process ends with TC_EXCEPTION and the low bits of
 *                XCPT_UNWIND (R3), and no handler is called [PROV]
 *   SALIDA_REENT (R3) DosExit(EXIT_PROCESS, 60), and DosExit in the notice and
 *                in the unwind: notice, second notice, unwind (6), and the
 *                end with TC_EXIT and 60 [PROV]
 *   SALIDA_FALLA (R3) the same exit, and in the notice an exception that
 *                nobody resolves: TC_EXIT and 60 [PROV]
 *   SALIDA_RANURA  (R3) threads 2 and 3 exit one after the other in the same
 *                slot (same TID), thread 2 with a DosExit in its notice: thread
 *                3 gets a first notice and a first unwind, not a second one
 *   RECHAZO_LDT_CS, RECHAZO_LDT_SS, RECHAZO_LDT_DS
 *                a valid tiled selector of a committed object (LDT, TI = 1)
 *                in CS, SS or DS: rejected as the others [PROV, decision of
 *                1 December 2026: monitor.context accepts no selector of the
 *                LDT in R1]
 *   REENT_AV_DES  DosExit in the first notice and in the unwind that
 *                follows: notice, second notice, unwind, and the end at once
 *   REENT_DESENR DosExit in every unwind: notice, unwind (0x16), second
 *                notice, unwind (6), end: two notices and two unwinds at most
 *   UNWIND0_EN_AVISO  DosUnwindException(0) in the first notice: as a DosExit
 *                there (second notice, unwind, end with the first codes)
 *   (All three: condition 1 and 2 of 2 December 2026, before R2.)
 *   MARCO_MEMORIA   (R2) a fault with ESP in memory that is not the
 *                thread's: the frame cannot be written; the process ends with
 *                TC_EXCEPTION and the number (cause 5 of xcpt_end) [PROV, D-299]
 *   PILA16_CORTA, PILA16_LIMITE  (R2) a fault with SS a tiled selector of the
 *                LDT (B = 0): SP below the frame, or past the limit; the same
 *   PILA16_MEMORIA  (R2) memory that is not writable under SP of a 16-bit
 *                stack: a thread 2 loads SS with the tiled selector of a 64 KB
 *                object and waits; thread 1 frees the object (DosFreeMem) and
 *                thread 2 faults. The hidden part of SS keeps its base and
 *                limit, the memory is gone: invalid frame, cause 5
 *   PILA16_ENTREGA  (R2) the same with SP = 0x8000 and garbage in the high
 *                half of ESP: the handler gets the context with the selector
 *                of SS and the ESP of the fault, CS the flat code, the frame
 *                below base + SP of that segment, and runs on the flat SS;
 *                continuing is rejected (a selector of the LDT, PROV) and the
 *                process ends with cause 4
 *   ES_RAISE, ES_UNWIND, ES_SALIDA  (review of ES before R4) 356, 357 and 234
 *                called with ES = the flat CS, which cannot be written: the
 *                first two keep ES and give their normal result; DosExit gives
 *                its notice and its unwind and ends with TC_EXIT and 60
 *   HILOS_FS     thread 1, a thread 2 and a new thread in the slot of thread
 *                2 continue an exception each, with FS = 0x150B in the
 *                context: fs:[0x0C] (tib_ptib2) is the same before and after
 *                and fs:[0x18] (tib2_ultid) is the TID of the thread, so the
 *                FS base that monitor.context applies is the tib of that
 *                thread (condition 8 of the decision on gdt_entrada)
 */

#include "s0.h"

#define XCPT_PROCESS_TERMINATE 0xC0010001u
#define XCPT_UNWIND 0xC0000026u
#define CTX_TAM 0xB0u
#define CTX_CS 0xA0u
#define CTX_SS 0xACu
#define CTX_DS 0x7Cu
#define CTX_ES 0x78u
#define CTX_FS 0x74u
#define CTX_GS 0x70u
#define CTX_EFLAGS 0xA4u
#define CTX_EIP_OFF 0x9Cu
#define CTX_ESP_OFF 0xA8u
/* EFLAGS (Intel SDM, vol. 1, 3.4.3). */
#define EFL_CF 0x1u
#define EFL_ZF 0x40u
#define EFL_TF 0x100u
#define EFL_DF 0x400u
#define EFL_IOPL 0x3000u
#define EFL_NT 0x4000u
#define EFL_VM 0x20000u
#define EFL_RESERVADOS 0xFFC08028u   /* bits 3, 5, 15 and 22 to 31 */
#define SALIDA_MAL 77u

#define CTXV(ctx, off) (*(ULONG *)((char *)(ctx) + (off)))

ULONG __syscall xp_registros(EXCEPTIONREPORTRECORD *r);
ULONG __syscall xp_flags(EXCEPTIONREPORTRECORD *r);
ULONG __syscall xp_vmcall(void *pctx);
void __syscall xp_cargo_mal(void);
ULONG __syscall xp_fs0(void);
void __syscall xp_poner_fs0(ULONG v);
void __syscall xp_segs(ULONG *p);
void __syscall xp_falla_ss(ULONG sel, ULONG esp);
void __syscall xp_falla_esp(ULONG esp);
void __syscall xp_falla_ss_espera(ULONG sel, ULONG esp, volatile ULONG *pcargado, volatile ULONG *plisto);
ULONG __syscall xp_es_raise(EXCEPTIONREPORTRECORD *r);
ULONG __syscall xp_es_unwind(void);
void __syscall xp_es_exit(ULONG codigo);
extern ULONG xp_mascara;

static const char *caso = "xcprueba";
/* HILOS_FS: what each thread saw, written by thread 1 only. */
static volatile ULONG fs_ok[3], fs_tid[3], fs_raise[3];
static ULONG n_llamadas;
static ULONG modo;
static EXCEPTIONREGISTRATIONRECORD fuera;   /* in the data object: outside the stack */

static void reportar_xcpt(ULONG num, ULONG flags)
{
    EXCEPTIONREPORTRECORD x;

    s0_llenar(&x, 0, sizeof x);
    x.ExceptionNum = num;
    x.fHandlerFlags = flags;
    s0_dec(caso, "raise", DosRaiseException(&x));
}

/* Writes every call: «<case>_l<n> num, flags, anidado». */
static void anotar(ULONG k, EXCEPTIONREPORTRECORD *r)
{
    char c[24];
    ULONG n = 0, i = n_llamadas++;
    const char *p = caso;

    while (*p && n < 18)
        c[n++] = *p++;
    c[n++] = '_';
    c[n++] = 'l';
    c[n++] = (char)('0' + i % 10);
    c[n] = 0;
    s0_dec(c, "manejador", k);
    s0_hex(c, "num", r->ExceptionNum);
    s0_hex(c, "flags", r->fHandlerFlags);
    s0_dec(c, "anidado", r->NestedExceptionReportRecord != 0);
    if (n_llamadas > 12)
        DosExit(EXIT_PROCESS, SALIDA_MAL);
}

/* Continues every exception that is not an unwind; NORMALIZA and RECHAZO_FIN change the context. */
static ULONG __syscall continuar(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx, void *d)
{
    (void)reg;
    (void)d;
    anotar(1, r);
    if (r->fHandlerFlags & (EH_UNWINDING | EH_EXIT_UNWIND))
        return XCPT_CONTINUE_SEARCH;
    if (modo == 1)
        CTXV(ctx, CTX_EFLAGS) |= EFL_IOPL | EFL_VM | EFL_TF | EFL_NT | EFL_RESERVADOS | EFL_DF | EFL_CF | EFL_ZF;
    if (modo == 2)
        CTXV(ctx, CTX_CS) &= ~3u;   /* RPL 0 */
    return XCPT_CONTINUE_EXECUTION;
}

/* Searches always; in a notice, what modo says. */
static ULONG __syscall buscar(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx, void *d)
{
    (void)reg;
    (void)ctx;
    (void)d;
    anotar(1, r);
    if (r->ExceptionNum == XCPT_PROCESS_TERMINATE && r->fHandlerFlags == EH_NONCONTINUABLE) {
        if (modo == 6)
            DosExit(EXIT_PROCESS, 66);
        if (modo == 8)
            DosUnwindException(0, 0, 0);
    }
    if (r->ExceptionNum == XCPT_UNWIND && (modo == 6 || modo == 7))
        DosExit(EXIT_PROCESS, 67);
    if (r->ExceptionNum == XCPT_PROCESS_TERMINATE) {
        if (modo == 3)
            DosExit(EXIT_PROCESS, 55);
        if (modo == 4)
            DosExit(EXIT_THREAD, 55);
        if (modo == 5)
            reportar_xcpt(0xE0001240u, 0);
    }
    return XCPT_CONTINUE_SEARCH;
}

/* ANIDADA_SW: the inner one raises inside its first call and continues; the outer one continues the nested one. */
static ULONG __syscall interior(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx, void *d)
{
    static ULONG hecho;

    (void)reg;
    (void)ctx;
    (void)d;
    anotar(2, r);
    if (r->ExceptionNum == 0xE0001238u && !hecho) {
        hecho = 1;
        reportar_xcpt(0xE0001239u, 0);
        return XCPT_CONTINUE_EXECUTION;
    }
    return XCPT_CONTINUE_SEARCH;
}

static ULONG __syscall exterior(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx, void *d)
{
    (void)reg;
    (void)ctx;
    (void)d;
    anotar(1, r);
    return r->ExceptionNum == 0xE0001239u ? XCPT_CONTINUE_EXECUTION : XCPT_CONTINUE_SEARCH;
}

/* PILA16_ENTREGA: what the handler checks of the delivery in 16-bit stack. */
#define ESP16 0xABCD8000u   /* SP = 0x8000; the high half is garbage */
static ULONG p16_sel, p16_base, p16_cs, p16_ss;

static ULONG __syscall pila16(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx, void *d)
{
    ULONG s[6];

    (void)reg;
    (void)d;
    if (r->fHandlerFlags & (EH_UNWINDING | EH_EXIT_UNWIND))
        return XCPT_CONTINUE_SEARCH;
    xp_segs(s);
    s0_hex("pila16", "num", r->ExceptionNum);
    s0_dec("pila16", "ctx_ss_es_sel", CTXV(ctx, CTX_SS) == p16_sel);
    s0_hex("pila16", "ctx_esp", CTXV(ctx, CTX_ESP_OFF));
    s0_dec("pila16", "ctx_cs_plano", CTXV(ctx, CTX_CS) == p16_cs);
    s0_dec("pila16", "marco_bajo_sp", (ULONG)r >= p16_base && (ULONG)r < p16_base + (ESP16 & 0xFFFFu));
    s0_dec("pila16", "ctx_bajo_sp", (ULONG)ctx >= p16_base && (ULONG)ctx < p16_base + (ESP16 & 0xFFFFu));
    s0_dec("pila16", "ss_entrada_plano", s[5] == p16_ss);
    s0_dec("pila16", "cs_entrada_plano", s[0] == p16_cs);
    return XCPT_CONTINUE_EXECUTION;   /* the selector of SS is of the LDT: rejected [PROV] */
}

static void pila_invalida(const char *v, EXCEPTIONREGISTRATIONRECORD *r)
{
    void *p = 0;
    ULONG s[6], tam = s0_es(v, "PILA16_ENTREGA") ? 0x10000u : 0x1000u;

    xp_segs(s);
    p16_cs = s[0];
    p16_ss = s[5];
    r->ExceptionHandler = s0_es(v, "PILA16_ENTREGA") ? pila16 : continuar;
    DosSetExceptionHandler(r);
    if (s0_es(v, "MARCO_MEMORIA"))
        xp_falla_esp(0x30000000u);   /* below the system region, never allocated in this process */
    s0_dec(caso, "alloc", DosAllocMem(&p, tam, PAG_READ | PAG_WRITE | PAG_COMMIT));
    p16_base = (ULONG)p;
    p16_sel = ((ULONG)p >> 13) | 7u;   /* tiled selector (D-279): data, B = 0, limit tam - 1 */
    xp_falla_ss(p16_sel, s0_es(v, "PILA16_CORTA") ? 0x10u : s0_es(v, "PILA16_LIMITE") ? 0x2000u : ESP16);
}

/* PILA16_MEMORIA: the object, and the two flags between the threads. */
static void *pm_obj;
static volatile ULONG pm_cargado, pm_listo;

static void __syscall hilo_pila16(ULONG k)
{
    EXCEPTIONREGISTRATIONRECORD r = { 0, continuar };

    (void)k;
    r.prev_structure = 0;
    DosSetExceptionHandler(&r);
    xp_falla_ss_espera(((ULONG)pm_obj >> 13) | 7u, 0x8000u, &pm_cargado, &pm_listo);
}

static void pila16_memoria(void)
{
    ULONG t = 0;
    ULONG i;

    s0_dec(caso, "alloc", DosAllocMem(&pm_obj, 0x10000u, PAG_READ | PAG_WRITE | PAG_COMMIT));
    s0_dec(caso, "crear", DosCreateThread(&t, hilo_pila16, 0, CREATE_READY | STACK_COMMITTED, 0x4000));
    for (i = 0; i < 1000 && !pm_cargado; i++)
        DosSleep(1);
    s0_dec(caso, "cargado", pm_cargado);
    s0_dec(caso, "free", DosFreeMem(pm_obj));
    pm_listo = 1;
    DosWaitThread(&t, DCWW_WAIT);   /* the process ends before (cause 5) */
    s0_dec(caso, "no_termino", 1);
}

/* A context of this thread, valid, whose target is xp_cargo_mal. */
static void contexto(ULONG *c, ULONG *pila)
{
    ULONG s[6];

    s0_llenar(c, 0, CTX_TAM);
    xp_segs(s);
    c[0] = 7;
    CTXV(c, CTX_CS) = s[0];
    CTXV(c, CTX_DS) = s[1];
    CTXV(c, CTX_ES) = s[2];
    CTXV(c, CTX_FS) = s[3];
    CTXV(c, CTX_GS) = s[4];
    CTXV(c, CTX_SS) = s[5];
    CTXV(c, CTX_EFLAGS) = 0x202u;
    CTXV(c, CTX_EIP_OFF) = (ULONG)xp_cargo_mal;
    CTXV(c, CTX_ESP_OFF) = (ULONG)(pila + 60);
}

/* Continues one exception in the calling thread and checks fs:[0x0C] and fs:[0x18] after it. */
static void continuar_fs(ULONG k, ULONG tid)
{
    EXCEPTIONREGISTRATIONRECORD r;
    EXCEPTIONREPORTRECORD x;
    ULONG antes = s0_fs(0x0C);

    r.prev_structure = 0;
    r.ExceptionHandler = continuar;
    DosSetExceptionHandler(&r);
    s0_llenar(&x, 0, sizeof x);
    x.ExceptionNum = 0xE0001244u + k;
    fs_raise[k] = DosRaiseException(&x);
    fs_ok[k] = s0_fs(0x0C) == antes;
    fs_tid[k] = s0_fs(0x18) == tid;
    DosUnsetExceptionHandler(&r);
}

static void __syscall hilo_fs(ULONG k)
{
    ULONG tid = s0_fs(0x18);   /* its own TID, read before any continuation */

    continuar_fs(k, tid);
}

/* SALIDA_RANURA: the first thread calls DosExit in its notice; the second one only searches. */
static void __syscall hilo_sale(ULONG m)
{
    EXCEPTIONREGISTRATIONRECORD r;

    modo = m;
    r.prev_structure = 0;
    r.ExceptionHandler = buscar;
    DosSetExceptionHandler(&r);
    DosExit(EXIT_THREAD, 0);
}

static void salida_ranura(void)
{
    ULONG t1, t2, t;

    s0_dec(caso, "crear2", DosCreateThread(&t1, hilo_sale, 6, CREATE_READY | STACK_COMMITTED, 0x4000));
    t = t1;
    DosWaitThread(&t, DCWW_WAIT);
    s0_dec(caso, "llamadas2", n_llamadas);
    s0_dec(caso, "crear3", DosCreateThread(&t2, hilo_sale, 0, CREATE_READY | STACK_COMMITTED, 0x4000));
    s0_dec(caso, "misma_ranura", t2 == t1);
    t = t2;
    DosWaitThread(&t, DCWW_WAIT);
    s0_dec(caso, "llamadas3", n_llamadas);
}

static void hilos_fs(void)
{
    ULONG t1, t2, k;

    continuar_fs(0, s0_fs(0x18));
    s0_dec(caso, "crear2", DosCreateThread(&t1, hilo_fs, 1, CREATE_READY | STACK_COMMITTED, 0x4000));
    s0_dec(caso, "esperar2", DosWaitThread(&t1, DCWW_WAIT));
    s0_dec(caso, "crear3", DosCreateThread(&t2, hilo_fs, 2, CREATE_READY | STACK_COMMITTED, 0x4000));
    s0_dec(caso, "misma_ranura", t2 == t1);
    s0_dec(caso, "esperar3", DosWaitThread(&t2, DCWW_WAIT));
    for (k = 0; k < 3; k++) {
        s0_dec(caso, k == 0 ? "h1_raise" : k == 1 ? "h2_raise" : "h3_raise", fs_raise[k]);
        s0_dec(caso, k == 0 ? "h1_fs0c" : k == 1 ? "h2_fs0c" : "h3_fs0c", fs_ok[k]);
        s0_dec(caso, k == 0 ? "h1_tid" : k == 1 ? "h2_tid" : "h3_tid", fs_tid[k]);
    }
}

static void rechazo(const char *v)
{
    static ULONG pila[64];
    ULONG c[CTX_TAM / 4], s[6];
    void *p = 0;
    void *pctx = c;

    contexto(c, pila);
    if (s0_es(v, "RECHAZO_CS0")) {
        CTXV(c, CTX_CS) &= ~3u;
    } else if (s0_es(v, "RECHAZO_SS")) {
        s0_dec(caso, "alloc", DosAllocMem(&p, 0x1000, PAG_READ | PAG_COMMIT));
        CTXV(c, CTX_SS) = ((ULONG)p >> 13) | 7u;   /* tiled selector of a read-only object (D-279) */
    } else if (s0_es(v, "RECHAZO_SEL")) {
        CTXV(c, CTX_DS) = 0xFFF8u | 3u;             /* past the limit of the GDT */
    } else if (v[8] == 'L' && v[9] == 'D' && v[10] == 'T') {
        /* RECHAZO_LDT_<seg>: a valid tiled selector of a committed object (LDT, TI = 1). */
        s0_dec(caso, "alloc", DosAllocMem(&p, 0x1000, PAG_READ | PAG_WRITE | PAG_COMMIT));
        CTXV(c, s0_es(v, "RECHAZO_LDT_CS") ? CTX_CS : s0_es(v, "RECHAZO_LDT_SS") ? CTX_SS : CTX_DS) =
            ((ULONG)p >> 13) | 7u;
    } else {
        pctx = (void *)0x10;                        /* unreadable */
    }
    xp_segs(s);
    s0_dec(caso, "apiret", xp_vmcall(pctx));
    s0_hex(caso, "mascara", xp_mascara);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    const char *v = s0_args(e->linea);
    EXCEPTIONREGISTRATIONRECORD r[2];
    EXCEPTIONREPORTRECORD x;

    s0_ini("XCPRUEBA");
    s0_texto("ctx", "variante", v, 16);
    r[1].prev_structure = r[0].prev_structure = 0;
    r[1].ExceptionHandler = continuar;
    s0_llenar(&x, 0, sizeof x);
    x.ExceptionNum = 0xE0001234u;
    if (s0_es(v, "REGISTROS")) {
        caso = "registros";
        DosSetExceptionHandler(&r[1]);
        s0_hex(caso, "mascara", xp_registros(&x));
        DosUnsetExceptionHandler(&r[1]);
    } else if (s0_es(v, "NORMALIZA")) {
        caso = "normaliza";
        modo = 1;
        DosSetExceptionHandler(&r[1]);
        x.ExceptionNum = 0xE0001235u;
        s0_hex(caso, "eflags", xp_flags(&x));
        DosUnsetExceptionHandler(&r[1]);
    } else if (v[0] == 'R' && v[1] == 'E' && v[2] == 'C' && !s0_es(v, "RECHAZO_FIN")) {
        caso = "rechazo";
        rechazo(v);
    } else if (s0_es(v, "RECHAZO_FIN")) {
        caso = "rechazo_fin";
        modo = 2;
        DosSetExceptionHandler(&r[1]);
        x.ExceptionNum = 0xE0001236u;
        s0_dec(caso, "raise", DosRaiseException(&x));
    } else if (s0_es(v, "FS0_CORRUPTO")) {
        caso = "fs0";
        DosSetExceptionHandler(&r[1]);
        xp_poner_fs0(0x10);
        x.ExceptionNum = 0xE0001237u;
        s0_dec(caso, "raise", DosRaiseException(&x));
    } else if (s0_es(v, "REG_FUERA")) {
        caso = "fuera";
        fuera.ExceptionHandler = continuar;
        DosSetExceptionHandler(&fuera);
        x.ExceptionNum = 0xE0001238u;
        s0_dec(caso, "raise", DosRaiseException(&x));
    } else if (s0_es(v, "REENTRADA2") || s0_es(v, "REENTRADA_HILO") || s0_es(v, "SIN_BUCLE")) {
        caso = s0_es(v, "REENTRADA2") ? "reentrada2" : s0_es(v, "SIN_BUCLE") ? "sin_bucle" : "reentrada_hilo";
        modo = s0_es(v, "REENTRADA2") ? 3 : s0_es(v, "SIN_BUCLE") ? 5 : 4;
        r[1].ExceptionHandler = buscar;
        DosSetExceptionHandler(&r[1]);
        x.ExceptionNum = modo == 3 ? 0xE0001241u : modo == 4 ? 0xE0001242u : 0xE0001243u;
        s0_dec(caso, "raise", DosRaiseException(&x));
    } else if (s0_es(v, "ANIDADA_SW")) {
        caso = "anidada_sw";
        r[1].ExceptionHandler = exterior;
        r[0].ExceptionHandler = interior;
        DosSetExceptionHandler(&r[1]);
        DosSetExceptionHandler(&r[0]);
        x.ExceptionNum = 0xE0001238u;
        s0_dec(caso, "raise", DosRaiseException(&x));
        s0_dec(caso, "llamadas", n_llamadas);
        s0_dec(caso, "fs0_es_r0", xp_fs0() == (ULONG)&r[0]);
        DosUnsetExceptionHandler(&r[0]);
        DosUnsetExceptionHandler(&r[1]);
    } else if (s0_es(v, "REENT_AV_DES") || s0_es(v, "REENT_DESENR") || s0_es(v, "UNWIND0_EN_AVISO")) {
        caso = s0_es(v, "REENT_DESENR") ? "reent_desenr" : s0_es(v, "UNWIND0_EN_AVISO") ? "unwind0_aviso" : "reent_aviso_des";
        modo = s0_es(v, "REENT_DESENR") ? 7 : s0_es(v, "UNWIND0_EN_AVISO") ? 8 : 6;
        r[1].ExceptionHandler = buscar;
        DosSetExceptionHandler(&r[1]);
        x.ExceptionNum = modo == 6 ? 0xE0001250u : modo == 7 ? 0xE0001251u : 0xE0001252u;
        s0_dec(caso, "raise", DosRaiseException(&x));
    } else if (s0_es(v, "MARCO_MEMORIA") || s0_es(v, "PILA16_CORTA") || s0_es(v, "PILA16_LIMITE") ||
               s0_es(v, "PILA16_ENTREGA")) {
        caso = "pila";
        pila_invalida(v, &r[1]);
    } else if (s0_es(v, "PILA16_MEMORIA")) {
        caso = "pila16_memoria";
        pila16_memoria();
    } else if (s0_es(v, "HILOS_FS")) {
        caso = "hilos_fs";
        hilos_fs();
    } else if (s0_es(v, "SALIDA_REENT") || s0_es(v, "SALIDA_FALLA")) {
        caso = s0_es(v, "SALIDA_REENT") ? "salida_reent" : "salida_falla";
        modo = s0_es(v, "SALIDA_REENT") ? 6 : 5;
        r[1].ExceptionHandler = buscar;
        DosSetExceptionHandler(&r[1]);
        DosExit(EXIT_PROCESS, 60);
    } else if (s0_es(v, "ES_RAISE")) {
        caso = "es_raise";
        DosSetExceptionHandler(&r[1]);
        x.ExceptionNum = 0xE0001260u;
        s0_hex(caso, "mascara", xp_es_raise(&x));
        DosUnsetExceptionHandler(&r[1]);
    } else if (s0_es(v, "ES_UNWIND")) {
        caso = "es_unwind";
        DosSetExceptionHandler(&r[1]);
        s0_hex(caso, "mascara", xp_es_unwind());
    } else if (s0_es(v, "ES_SALIDA")) {
        caso = "es_salida";
        r[1].ExceptionHandler = buscar;
        DosSetExceptionHandler(&r[1]);
        xp_es_exit(60);
    } else if (s0_es(v, "SALIDA_RANURA")) {
        caso = "salida_ranura";
        salida_ranura();
    } else if (s0_es(v, "UNWIND_AUSENTE")) {
        caso = "unwind_ausente";
        r[1].ExceptionHandler = buscar;
        DosSetExceptionHandler(&r[1]);
        s0_dec(caso, "apiret", DosUnwindException(&r[0], (void *)xp_cargo_mal, 0));
    }
    s0_dec(caso, "fin", 1);
    return 0;
}
