/*
 * EXCEPCIONES.EXE (Spec H7, R0; evidence for H7b, D-284; D-105, D-279 (2)).
 * Dual. One process per variant (D-160), chosen by the first argument; the
 * constants come from bsexcpt.h and cp2.inf («Exception Management», toc:810
 * to 861). Addresses and selectors are never written as values: only
 * relations (dir_es_eip, info1_es) and, apart, the raw info1 of the access
 * faults, which the comparison excludes.
 *
 * Variants:
 *   CADENA       two handlers, the inner registered last (lower address);
 *                DosRaiseException of 0xE0001234 (continuable, one
 *                parameter): the inner returns XCPT_CONTINUE_SEARCH, the
 *                outer XCPT_CONTINUE_EXECUTION. fs:[0] at each step, the
 *                order of the calls and what each handler saw;
 *                DosUnsetExceptionHandler of both and once more
 *   CONTINUAR    a read through ECX at 0x10; the handler points ECX of the
 *                context at a variable and continues: the instruction runs
 *                again and reads the variable
 *   NOCONT       DosRaiseException with EH_NONCONTINUABLE; the handler
 *                returns XCPT_CONTINUE_EXECUTION: what comes next
 *   DESENROLLAR  DosUnwindException to the outer record, then to
 *                END_OF_CHAIN: which handlers see the unwind, with what
 *                flags and code, and fs:[0] after each
 *   UNWIND0      DosUnwindException(0): exit unwind (the thread ends)
 *   LEER0, RESERVADO, SOLOLECTURA                flat accesses
 *   SEL_LIBRE, SEL_RESERVADO, SEL_GDT, SEL_LIMITE, SEL_SOLOLECTURA
 *                ES loaded with a selector, and a read or a write through
 *                it (D-279, 2: no descriptor, a region without a
 *                descriptor, past the GDT limit, past the segment limit,
 *                a read-only segment used as an output)
 *   DIVISION     integer division by zero under a handler
 *   PADRE        runs SINMAN_ACC, SINMAN_USR, SINMAN_NOCONT and SINMAN_DIV
 *                as children with EXEC_SYNC: termination without a handler
 *                (RESULTCODES). The children write nothing. Since H7b R0 it
 *                also runs HIJO_BUSCAR, HIJO_DOSEXIT, HIJO_NOCONT and
 *                HIJO_DESORDEN (since its second run), which
 *                write each handler call into the output of the parent
 *
 * Variants of Spec H7b, R0 (D-300; «Lo que debe fijar R0»). Every handler
 * call is written at once (traza), so that a process that ends inside the
 * chain still leaves it; a counter stops a loop (TOPE_TRAZA, exit code 97):
 *   BUSCAR       a read at 0x10 under a handler that always returns
 *                XCPT_CONTINUE_SEARCH: every call it receives
 *   DOSEXIT      a handler registered and DosExit(EXIT_PROCESS, 42): every
 *                call it receives
 *   DIRECTO      a write at 0x10 without any handler (the errorlevel of
 *                S0.CMD); DIRECTO_USR, DosRaiseException of 0xE0001234
 *                without any handler
 *   HIJO_BUSCAR, HIJO_DOSEXIT, HIJO_NOCONT
 *                children of PADRE: BUSCAR, DOSEXIT and NOCONT (the handler
 *                continues the first call and calls DosExit(EXIT_PROCESS,
 *                98) at the second), traced, for their RESULTCODES
 *   PILA         a read at 0x10 with DF set; the handler (xc_pila_entrada)
 *                writes where the records are with respect to the ESP of
 *                the fault (informative), DF, the segment registers and the
 *                alignment of ESP at its entry, and the first four ULONG of
 *                pDispatcherContext; then it continues as CONTINUAR
 *   ANIDADA      two handlers; DosRaiseException of 0xE0001234; the inner
 *                one reads at 0x10 inside its first call; the outer one
 *                continues the access violation and the inner one the
 *                original exception: flags, nested record and fs:[0] of
 *                each call
 *   QUITAR_MEDIO three handlers; DosUnsetExceptionHandler of the middle one:
 *                APIRET, fs:[0] and the chain, and which handlers a
 *                DosRaiseException reaches afterwards
 *   DESORDEN     two records in the order opposite to the stack (the
 *                outer one at the lower address) and DosRaiseException:
 *                every call, and whether the raise returns; HIJO_DESORDEN,
 *                the same as a child of PADRE, for its RESULTCODES
 *   ILEGAL, PRIVILEGIADA
 *                UD2, and HLT at ring 3, under the handler of the access
 *                faults
 *
 * Variants of Spec H7b, R3 (D-303, 5; the INT 3 of decision 5 of R2):
 *   INT3         the instruction INT 3 under a handler that continues it
 *                without changes: number, flags, parameters, and
 *                ExceptionAddress and the EIP of the context as offsets from
 *                the INT 3 itself. If it comes back at the same EIP, the
 *                handler advances EIP one byte («avanza»). «reanuda_off» is
 *                the offset of the first instruction that ran afterwards.
 *                Without a handler: SINMAN_INT3, the last child of PADRE
 *   DOSEXIT_HILO runs its children with EXEC_SYNC and writes their
 *                RESULTCODES; each child has the handler 1 in thread 1 and
 *                the handler 2 in thread 2, and writes every call with the
 *                TID it runs on (<child>_h<handler>_<n>):
 *                HIJO_HSALE     thread 2 DosExit(EXIT_THREAD, 7); thread 1
 *                               waits for it and DosExit(EXIT_PROCESS, 44)
 *                HIJO_HRETORNA  the same, but thread 2 returns from its
 *                               function with its handler registered
 *                HIJO_HPROCESO  thread 2 DosExit(EXIT_PROCESS, 43) while
 *                               thread 1 sleeps
 *                HIJO_HPROC1    thread 1 DosExit(EXIT_PROCESS, 47) while
 *                               thread 2 sleeps
 *                HIJO_HUNO      the only thread, DosExit(EXIT_THREAD, 45)
 *                HIJO_HUNO_VIVO thread 1 DosExit(EXIT_THREAD, 46) while
 *                               thread 2 sleeps
 *                A sleeping thread ends the process with 96 after about 5 s
 *   LISTA        the same parent with HIJO_LISTA (a handler, a routine of
 *                DosExitList and DosExit(EXIT_PROCESS, 48)) and
 *                HIJO_LISTA_FALLA (the same with a read at 0x10 that nobody
 *                resolves): the order of the lines is the order of the calls
 *                and of the routine. DosExitList (296) is found when it runs,
 *                with DosQueryModuleHandle and DosQueryProcAddr: os2sel4 does
 *                not export it, and an import would stop every variant there
 *   RETORNO      the same parent with HIJO_RETORNO: the entry of the EXE
 *                returns 49 to the system with a handler registered; its
 *                record takes the place of hmod and of the 0 of the entry
 *                frame, above the ESP after the return
 *   DESENR_AUSENTE
 *                DosUnwindException to a record that is not in the chain
 *                (decision 2 of R1)
 */

#include "s0.h"

#define NADA 0xEEEEEEEEu
#define XCPT_USUARIO 0xE0001234u
#define FS0_FIN 0xFFFFFFFFu

ULONG __syscall xc_leer_ecx(ULONG dir);
void __syscall xc_escribir(ULONG dir);
void __syscall xc_cargar_es(ULONG sel);
ULONG __syscall xc_leer_es(ULONG sel, ULONG off);
void __syscall xc_escribir_es(ULONG sel, ULONG off);
ULONG __syscall xc_lsl(ULONG sel, ULONG *lim);
ULONG __syscall xc_desenrollar(EXCEPTIONREGISTRATIONRECORD *reg);
ULONG __syscall xc_fs0(void);
ULONG __syscall xc_leer_df(ULONG dir);
ULONG __syscall xc_pila_entrada(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx, void *d);
void __syscall xc_ud2(void);
void __syscall xc_hlt(void);
extern ULONG xc_delta, xc_retorno;
extern ULONG xc_ent[8];

/* bsexcpt.h (docs/fuentes.md, «Procesos, handles, pipes y excepciones»). */
#define XCPT_PROCESS_TERMINATE 0xC0010001u
#define XCPT_ASYNC_PROCESS_TERMINATE 0xC0010002u
#define XCPT_NONCONTINUABLE_EXCEPTION 0xC0000024u
#define XCPT_INVALID_DISPOSITION 0xC0000025u
#define XCPT_UNWIND 0xC0000026u
#define XCPT_BAD_STACK 0xC0000027u
#define XCPT_ILLEGAL_INSTRUCTION 0xC000001Cu
#define XCPT_PRIVILEGED_INSTRUCTION 0xC000009Du
#define XCPT_INTEGER_DIVIDE_BY_ZERO 0xC000009Bu
#define XCPT_SIGNAL 0xC0010003u
/* CONTEXTRECORD offsets (bsexcpt.h; the computation is in the row cited). */
#define CTX_GS 0x70u
#define CTX_FS 0x74u
#define CTX_ES 0x78u
#define CTX_DS 0x7Cu
#define CTX_CS 0xA0u
#define CTX_EFLAGS 0xA4u
#define CTX_SS 0xACu
#define CTXV(ctx, off) (*(ULONG *)((char *)(ctx) + (off)))
#define EFLAGS_DF 0x400u

/* Spec H7b, R3. Signatures of bsedos.h, declared here and not in lib/s0.h (D-293). */
#define XCPT_BREAKPOINT 0xC000009Fu
#define ERROR_THREAD_NOT_TERMINATED 294u
#define ERROR_INVALID_THREADID 309u
#define ORD_DOSEXITLIST 296u
#define TIB_PTIB2 0x0Cu   /* tib2_ultid is the first field of TIB2 */
typedef APIRET (__syscall *PFN_EXITLIST)(ULONG ordercode, void (__syscall *pfn)(ULONG));
APIRET __syscall DosQueryModuleHandle(const char *pszModname, ULONG *phmod);
APIRET __syscall DosQueryProcAddr(ULONG hmod, ULONG ordinal, const char *pszName, PFN_EXITLIST *ppfn);
ULONG __syscall xc_int3(void);
void __syscall xc_int3_dir(void);
void __syscall xc_hilo_retorna(ULONG preg);
void __syscall xc_retornar(ULONG esp, void *manejador, ULONG codigo);

/* --- What the handlers saw ------------------------------------------------- */

#define MAX_LLAMADAS 6
static struct {
    ULONG quien, num, flags, cparam, info0, reg_propio, ctxflags, dir_es_eip, anidado;
} visto[MAX_LLAMADAS];
static ULONG n_visto;
static EXCEPTIONREGISTRATIONRECORD *regs_esperados[4];
static ULONG respuesta[4];   /* what handler k returns */

static ULONG anotar(ULONG k, EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx)
{
    if (n_visto < MAX_LLAMADAS) {
        visto[n_visto].quien = k;
        visto[n_visto].num = r->ExceptionNum;
        visto[n_visto].flags = r->fHandlerFlags;
        visto[n_visto].cparam = r->cParameters;
        visto[n_visto].info0 = r->cParameters ? r->ExceptionInfo[0] : NADA;
        visto[n_visto].reg_propio = reg == regs_esperados[k];
        visto[n_visto].ctxflags = ctx ? *(ULONG *)((char *)ctx + CTX_FLAGS) : NADA;
        visto[n_visto].dir_es_eip = ctx ? r->ExceptionAddress == *(ULONG *)((char *)ctx + CTX_EIP) : 2;
        visto[n_visto].anidado = r->NestedExceptionReportRecord != 0;
    }
    n_visto++;
    return respuesta[k];
}

static ULONG __syscall manejador1(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx, void *d)
{
    (void)d;
    return anotar(1, r, reg, ctx);
}

static ULONG __syscall manejador2(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx, void *d)
{
    (void)d;
    return anotar(2, r, reg, ctx);
}

static ULONG __syscall manejador3(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx, void *d)
{
    (void)d;
    return anotar(3, r, reg, ctx);
}

static void escribir_vistos(const char *c)
{
    char k[12];
    ULONG i;

    s0_dec(c, "llamadas", n_visto);
    for (i = 0; i < n_visto && i < MAX_LLAMADAS; i++) {
        k[0] = 'l';
        k[1] = (char)('0' + i);
        k[2] = 0;
        s0_texto(k, "caso", c, 16);
        s0_dec(k, "manejador", visto[i].quien);
        s0_hex(k, "num", visto[i].num);
        s0_hex(k, "flags", visto[i].flags);
        s0_dec(k, "cparam", visto[i].cparam);
        if (visto[i].cparam)
            s0_hex(k, "info0", visto[i].info0);
        s0_dec(k, "reg_propio", visto[i].reg_propio);
        s0_hex(k, "ctxflags", visto[i].ctxflags);
        s0_dec(k, "dir_es_eip", visto[i].dir_es_eip);
        s0_dec(k, "anidado", visto[i].anidado);
    }
    n_visto = 0;
}

/* fs:[0] as a class: fin (-1), r1, r2, or otra. */
static void fs0(const char *c, const char *campo, EXCEPTIONREGISTRATIONRECORD *r1, EXCEPTIONREGISTRATIONRECORD *r2)
{
    ULONG v = xc_fs0();

    s0_texto(c, campo, v == FS0_FIN ? "fin" : v == (ULONG)r1 ? "r1" : v == (ULONG)r2 ? "r2" : "otra", 8);
}

static void reportar(ULONG num, ULONG flags, ULONG n, ULONG info0)
{
    EXCEPTIONREPORTRECORD x;

    s0_llenar(&x, 0, sizeof x);
    x.ExceptionNum = num;
    x.fHandlerFlags = flags;
    x.cParameters = n;
    x.ExceptionInfo[0] = info0;
    s0_dec("raise", "apiret", DosRaiseException(&x));
}

/* --- Trace of every call (Spec H7b, R0) ----------------------------------- */

#define MAX_TRAZA 16
#define TOPE_TRAZA 24
#define SALIDA_TOPE 97u
static const char *pref = "traza";
static ULONG n_traza;
static EXCEPTIONREPORTRECORD *reporte_original;

/* The name of an exception number by the constants of bsexcpt.h. */
static const char *nombre_xcpt(ULONG n)
{
    switch (n) {
    case XCPT_ACCESS_VIOLATION: return "ACCESS_VIOLATION";
    case XCPT_PROCESS_TERMINATE: return "PROCESS_TERMINATE";
    case XCPT_ASYNC_PROCESS_TERMINATE: return "ASYNC_PROCESS_TERMINATE";
    case XCPT_NONCONTINUABLE_EXCEPTION: return "NONCONTINUABLE_EXCEPTION";
    case XCPT_INVALID_DISPOSITION: return "INVALID_DISPOSITION";
    case XCPT_UNWIND: return "UNWIND";
    case XCPT_BAD_STACK: return "BAD_STACK";
    case XCPT_ILLEGAL_INSTRUCTION: return "ILLEGAL_INSTRUCTION";
    case XCPT_PRIVILEGED_INSTRUCTION: return "PRIVILEGED_INSTRUCTION";
    case XCPT_INTEGER_DIVIDE_BY_ZERO: return "INTEGER_DIVIDE_BY_ZERO";
    case XCPT_SIGNAL: return "SIGNAL";
    case XCPT_BREAKPOINT: return "BREAKPOINT";
    case XCPT_USUARIO: return "USUARIO";
    }
    return "otro";
}

/* fs:[0] as a class of the records of regs_esperados. */
static const char *clase_fs0(void)
{
    ULONG v = xc_fs0(), k;

    if (v == FS0_FIN)
        return "fin";
    for (k = 1; k < 4; k++) {
        if (regs_esperados[k] && v == (ULONG)regs_esperados[k])
            return k == 1 ? "r1" : k == 2 ? "r2" : "r3";
    }
    return "otra";
}

/* A case name: the prefix followed by the decimal i (i < 100). */
static const char *caso_i(const char *p, ULONG i)
{
    static char c[24];
    ULONG n = 0;

    while (*p && n < sizeof c - 3)
        c[n++] = *p++;
    if (i >= 10)
        c[n++] = (char)('0' + i / 10);
    c[n++] = (char)('0' + i % 10);
    c[n] = 0;
    return c;
}

/* The fields of one call of handler k, as the case c. */
static void traza_campos(const char *c, ULONG k, EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg,
                         void *ctx)
{
    EXCEPTIONREPORTRECORD *a = (EXCEPTIONREPORTRECORD *)r->NestedExceptionReportRecord;

    s0_dec(c, "manejador", k);
    s0_hex(c, "num", r->ExceptionNum);
    s0_texto(c, "nombre", nombre_xcpt(r->ExceptionNum), 28);
    s0_hex(c, "flags", r->fHandlerFlags);
    s0_dec(c, "cparam", r->cParameters);
    if (r->cParameters)
        s0_hex(c, "info0", r->ExceptionInfo[0]);
    s0_dec(c, "reg_propio", k < 4 && reg == regs_esperados[k]);
    s0_hex(c, "ctxflags", ctx ? CTXV(ctx, CTX_FLAGS) : NADA);
    s0_dec(c, "dir_es_eip", ctx ? r->ExceptionAddress == CTXV(ctx, CTX_EIP) : 2);
    s0_texto(c, "anidado", a == 0 ? "nulo" : a == reporte_original ? "original" : "otro", 10);
    if (a)
        s0_hex(c, "anidado_num", a->ExceptionNum);
    s0_texto(c, "fs0", clase_fs0(), 8);
}

/* Writes one call of handler k at once, as <pref><i>. */
static void traza(ULONG k, EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx)
{
    ULONG i = n_traza++;

    if (i >= MAX_TRAZA) {
        if (i + 1 >= TOPE_TRAZA) {
            s0_dec(pref, "tope", i + 1);
            DosExit(EXIT_PROCESS, SALIDA_TOPE);
        }
        return;
    }
    traza_campos(caso_i(pref, i), k, r, reg, ctx);
}

/* BUSCAR and DOSEXIT: every call is traced and passed on. */
static ULONG __syscall trazador(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx, void *d)
{
    (void)d;
    traza(1, r, reg, ctx);
    return XCPT_CONTINUE_SEARCH;
}

/* NOCONT traced: continues the first call; at the second, DosExit(EXIT_PROCESS, 98), as NOCONT. */
static ULONG __syscall nocont_traza(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx, void *d)
{
    static ULONG n;

    (void)d;
    traza(1, r, reg, ctx);
    n++;
    if (n == 1)
        return XCPT_CONTINUE_EXECUTION;
    if (n == 2) {
        s0_dec(pref, "dosexit", 98);
        DosExit(EXIT_PROCESS, 98);
    }
    return XCPT_CONTINUE_SEARCH;
}

/* --- PILA, ANIDADA and QUITAR_MEDIO (Spec H7b, R0) -------------------------- */

static ULONG valor = 0x5A5A1234u;

/* Where p is with respect to the ESP of the fault: bytes below it or above it. */
static void distancia(const char *bajo, const char *sobre, ULONG esp, ULONG p)
{
    if (p <= esp)
        s0_dec("pila", bajo, esp - p);
    else
        s0_dec("pila", sobre, p - esp);
}

/* Reached through xc_pila_entrada, which saved xc_ent and cleared DF. */
ULONG __syscall xc_pila_c(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx, void *d)
{
    static const char *const nombres[6] = { "cs", "ds", "es", "ss", "fs", "gs" };
    static const char *const iguales[6] = { "cs_igual_ctx", "ds_igual_ctx", "es_igual_ctx", "ss_igual_ctx",
                                            "fs_igual_ctx", "gs_igual_ctx" };
    static const ULONG offs[6] = { CTX_CS, CTX_DS, CTX_ES, CTX_SS, CTX_FS, CTX_GS };
    static ULONG hecho;
    ULONG esp, i;

    if (hecho || (r->fHandlerFlags & (EH_UNWINDING | EH_EXIT_UNWIND)))
        return XCPT_CONTINUE_SEARCH;
    hecho = 1;
    esp = CTXV(ctx, CTX_ESP);
    s0_hex("pila", "num", r->ExceptionNum);
    s0_hex("pila", "flags", r->fHandlerFlags);
    distancia("report_bajo", "report_sobre", esp, (ULONG)r);
    distancia("contexto_bajo", "contexto_sobre", esp, (ULONG)ctx);
    distancia("registro_bajo", "registro_sobre", esp, (ULONG)reg);
    distancia("despachador_bajo", "despachador_sobre", esp, (ULONG)d);
    distancia("esp_entrada_bajo", "esp_entrada_sobre", esp, xc_ent[0]);
    s0_dec("pila", "esp_mod4", xc_ent[0] & 3u);
    s0_dec("pila", "esp_mod16", xc_ent[0] & 15u);
    s0_dec("pila", "df_entrada", (xc_ent[1] & EFLAGS_DF) != 0);
    s0_dec("pila", "df_ctx", (CTXV(ctx, CTX_EFLAGS) & EFLAGS_DF) != 0);
    s0_hex("pila", "eflags_entrada", xc_ent[1]);
    for (i = 0; i < 6; i++) {
        s0_hex4("pila", nombres[i], xc_ent[2 + i]);
        s0_dec("pila", iguales[i], xc_ent[2 + i] == (CTXV(ctx, offs[i]) & 0xFFFFu));
    }
    s0_dec("pila", "despachador_nulo", d == 0);
    if (d) {
        s0_hex("pila", "despachador0", ((ULONG *)d)[0]);
        s0_hex("pila", "despachador1", ((ULONG *)d)[1]);
        s0_hex("pila", "despachador2", ((ULONG *)d)[2]);
        s0_hex("pila", "despachador3", ((ULONG *)d)[3]);
    }
    CTXV(ctx, CTX_ECX) = (ULONG)&valor;
    return XCPT_CONTINUE_EXECUTION;
}

/* ANIDADA, inner handler (registered last). */
static ULONG __syscall anidada_int(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx, void *d)
{
    static ULONG fallo;
    ULONG x;

    (void)d;
    traza(2, r, reg, ctx);
    if (r->ExceptionNum == XCPT_USUARIO && !(r->fHandlerFlags & (EH_UNWINDING | EH_EXIT_UNWIND)) && !fallo) {
        fallo = 1;
        reporte_original = r;
        x = xc_leer_ecx(0x10);
        s0_dec("anidada", "int_leido_ok", x == valor);
        s0_texto("anidada", "int_fs0_tras", clase_fs0(), 8);
        return XCPT_CONTINUE_EXECUTION;
    }
    return XCPT_CONTINUE_SEARCH;
}

/* ANIDADA, outer handler: continues the access violation with ECX at valor. */
static ULONG __syscall anidada_ext(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx, void *d)
{
    (void)d;
    traza(1, r, reg, ctx);
    if (r->ExceptionNum == XCPT_ACCESS_VIOLATION && !(r->fHandlerFlags & (EH_UNWINDING | EH_EXIT_UNWIND)) && ctx) {
        CTXV(ctx, CTX_ECX) = (ULONG)&valor;
        return XCPT_CONTINUE_EXECUTION;
    }
    return XCPT_CONTINUE_SEARCH;
}

static void pila(void)
{
    EXCEPTIONREGISTRATIONRECORD r;
    ULONG x;

    r.prev_structure = 0;
    r.ExceptionHandler = xc_pila_entrada;
    s0_dec("pila", "registrar", DosSetExceptionHandler(&r));
    x = xc_leer_df(0x10);
    s0_dec("pila", "leido_ok", x == valor);
    s0_dec("pila", "quitar", DosUnsetExceptionHandler(&r));
}

static void anidada(void)
{
    EXCEPTIONREGISTRATIONRECORD r[2];
    EXCEPTIONREPORTRECORD x;

    pref = "anidada";
    r[1].prev_structure = r[0].prev_structure = 0;
    r[1].ExceptionHandler = anidada_ext;
    r[0].ExceptionHandler = anidada_int;
    regs_esperados[1] = &r[1];
    regs_esperados[2] = &r[0];
    s0_dec("anidada", "registrar1", DosSetExceptionHandler(&r[1]));
    s0_dec("anidada", "registrar2", DosSetExceptionHandler(&r[0]));
    s0_llenar(&x, 0, sizeof x);
    x.ExceptionNum = XCPT_USUARIO;
    x.cParameters = 1;
    x.ExceptionInfo[0] = 0x55;
    s0_dec("anidada", "raise", DosRaiseException(&x));
    s0_dec("anidada", "llamadas", n_traza);
    s0_texto("anidada", "fs0_tras", clase_fs0(), 8);
    s0_dec("anidada", "quitar2", DosUnsetExceptionHandler(&r[0]));
    s0_dec("anidada", "quitar1", DosUnsetExceptionHandler(&r[1]));
    s0_texto("anidada", "fs0_fin", clase_fs0(), 8);
}

/* The class of a prev_structure among the expected records. */
static const char *clase_prev(EXCEPTIONREGISTRATIONRECORD *p)
{
    return p == END_OF_CHAIN ? "fin" : p == regs_esperados[1] ? "r1" : p == regs_esperados[2] ? "r2"
           : p == regs_esperados[3] ? "r3" : "otra";
}

static void quitar_medio(void)
{
    EXCEPTIONREGISTRATIONRECORD r[3];
    ULONG k;

    /* r1 outer (registered first, at the highest address, as in CADENA),
     * r2 middle, r3 head of fs:[0] (lowest address): the order of the
     * stack. The run of 2026-12-01b had them the other way round. */
    for (k = 0; k < 3; k++)
        r[k].prev_structure = 0;
    r[2].ExceptionHandler = manejador1;
    r[1].ExceptionHandler = manejador2;
    r[0].ExceptionHandler = manejador3;
    for (k = 0; k < 3; k++)
        regs_esperados[k + 1] = &r[2 - k];
    s0_dec("quitar_medio", "registrar1", DosSetExceptionHandler(&r[2]));
    s0_dec("quitar_medio", "registrar2", DosSetExceptionHandler(&r[1]));
    s0_dec("quitar_medio", "registrar3", DosSetExceptionHandler(&r[0]));
    s0_texto("quitar_medio", "fs0_antes", clase_fs0(), 8);
    s0_texto("quitar_medio", "prev3_antes", clase_prev(r[0].prev_structure), 8);
    s0_dec("quitar_medio", "quitar2", DosUnsetExceptionHandler(&r[1]));
    s0_texto("quitar_medio", "fs0_tras", clase_fs0(), 8);
    s0_texto("quitar_medio", "prev3_tras", clase_prev(r[0].prev_structure), 8);
    s0_texto("quitar_medio", "prev2_tras", clase_prev(r[1].prev_structure), 8);
    s0_texto("quitar_medio", "prev1_tras", clase_prev(r[2].prev_structure), 8);
    /* Which handlers a raise reaches now: r1 continues, the others search. */
    respuesta[1] = XCPT_CONTINUE_EXECUTION;
    respuesta[2] = respuesta[3] = XCPT_CONTINUE_SEARCH;
    reportar(XCPT_USUARIO, 0, 1, 0x55);
    escribir_vistos("quitar_medio");
    s0_texto("quitar_medio", "fs0_raise", clase_fs0(), 8);
    s0_dec("quitar_medio", "quitar3", DosUnsetExceptionHandler(&r[0]));
    s0_texto("quitar_medio", "fs0_quitar3", clase_fs0(), 8);
    s0_dec("quitar_medio", "quitar2_otra_vez", DosUnsetExceptionHandler(&r[1]));
    s0_texto("quitar_medio", "fs0_quitar2", clase_fs0(), 8);
    s0_dec("quitar_medio", "quitar1", DosUnsetExceptionHandler(&r[2]));
    s0_texto("quitar_medio", "fs0_fin", clase_fs0(), 8);
}

/* DESORDEN: the outer record (r1, registered first) continues, the inner one (r2) searches. */
static ULONG __syscall desorden_h(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx, void *d)
{
    ULONG k = reg == regs_esperados[1] ? 1 : 2;

    (void)d;
    traza(k, r, reg, ctx);
    if (k == 1 && r->ExceptionNum == XCPT_USUARIO && !(r->fHandlerFlags & (EH_UNWINDING | EH_EXIT_UNWIND)))
        return XCPT_CONTINUE_EXECUTION;
    return XCPT_CONTINUE_SEARCH;
}

/* DESORDEN (and HIJO_DESORDEN): two records in the order opposite to the
 * stack, the outer one at the lower address, as in the run of 2026-12-01b
 * of QUITAR_MEDIO; DosRaiseException of 0xE0001234. */
static void desorden(const char *p)
{
    EXCEPTIONREGISTRATIONRECORD r[2];

    pref = p;
    r[0].prev_structure = r[1].prev_structure = 0;
    r[0].ExceptionHandler = r[1].ExceptionHandler = desorden_h;
    regs_esperados[1] = &r[0];
    regs_esperados[2] = &r[1];
    regs_esperados[3] = 0;
    s0_dec(p, "registrar1", DosSetExceptionHandler(&r[0]));
    s0_dec(p, "registrar2", DosSetExceptionHandler(&r[1]));
    s0_texto(p, "fs0_antes", clase_fs0(), 8);
    reportar(XCPT_USUARIO, 0, 1, 0x55);
    s0_dec(p, "volvio", 1);
    s0_dec(p, "llamadas", n_traza);
    s0_dec(p, "quitar2", DosUnsetExceptionHandler(&r[1]));
    s0_dec(p, "quitar1", DosUnsetExceptionHandler(&r[0]));
    s0_texto(p, "fs0_fin", clase_fs0(), 8);
}

/* --- Access faults --------------------------------------------------------- */

static ULONG esperado_sel, esperado_dir;

static ULONG __syscall falla(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx, void *d)
{
    static ULONG atendida;
    ULONG i1;

    (void)reg;
    (void)d;
    if (atendida || (r->fHandlerFlags & (EH_UNWINDING | EH_EXIT_UNWIND)))
        return XCPT_CONTINUE_SEARCH;
    atendida = 1;
    s0_hex("falla", "xcpt", r->ExceptionNum);
    s0_hex("falla", "flags", r->fHandlerFlags);
    s0_dec("falla", "cparam", r->cParameters);
    if (r->cParameters >= 1)
        s0_hex("falla", "info0", r->ExceptionInfo[0]);
    if (r->cParameters >= 2) {
        i1 = r->ExceptionInfo[1];
        s0_texto("falla", "info1_es",
                 i1 == 0xFFFFFFFFu ? "menos1" : i1 == 0 ? "cero"
                 : esperado_sel && (i1 & 0xFFFCu) == (esperado_sel & 0xFFFCu) && i1 <= 0xFFFFu ? "selector"
                 : esperado_dir && i1 == esperado_dir ? "direccion" : "otro", 12);
        s0_hex("falla", "info1", i1);
    }
    s0_dec("falla", "dir_es_eip", r->ExceptionAddress == *(ULONG *)((char *)ctx + CTX_EIP));
    DosExit(EXIT_PROCESS, S0_XCPT_SALIDA);
    return XCPT_CONTINUE_SEARCH;
}

static ULONG tiled(ULONG dir)
{
    return (dir >> 13) | 7u;
}

static void acceso(const char *v)
{
    EXCEPTIONREGISTRATIONRECORD r;
    void *p = 0;
    ULONG lim = 0, sel;
    static volatile ULONG cero;

    r.prev_structure = 0;
    r.ExceptionHandler = falla;
    s0_dec("acceso", "registrar", DosSetExceptionHandler(&r));
    if (s0_es(v, "LEER0")) {
        esperado_dir = 0x10;
        xc_leer_ecx(0x10);
    } else if (s0_es(v, "RESERVADO")) {
        s0_dec("acceso", "alloc", DosAllocMem(&p, 0x10000, PAG_READ | PAG_WRITE));
        esperado_dir = (ULONG)p + 0x100;
        xc_leer_ecx((ULONG)p + 0x100);
    } else if (s0_es(v, "SOLOLECTURA")) {
        s0_dec("acceso", "alloc", DosAllocMem(&p, 0x1000, PAG_READ | PAG_COMMIT));
        esperado_dir = (ULONG)p + 0x10;
        xc_escribir((ULONG)p + 0x10);
    } else if (s0_es(v, "SEL_LIBRE")) {
        s0_dec("acceso", "alloc", DosAllocMem(&p, 0x10000, PAG_READ | PAG_WRITE | PAG_COMMIT));
        s0_dec("acceso", "free", DosFreeMem(p));
        esperado_sel = tiled((ULONG)p);
        xc_cargar_es(esperado_sel);
        s0_dec("acceso", "cargo", 1);
        xc_leer_es(esperado_sel, 0);
    } else if (s0_es(v, "SEL_RESERVADO")) {
        s0_dec("acceso", "alloc", DosAllocMem(&p, 0x10000, PAG_READ | PAG_WRITE));
        esperado_sel = tiled((ULONG)p);
        xc_cargar_es(esperado_sel);
        s0_dec("acceso", "cargo", 1);
        xc_leer_es(esperado_sel, 0);
    } else if (s0_es(v, "SEL_GDT")) {
        esperado_sel = 0xFFF8u;
        xc_cargar_es(esperado_sel);
        s0_dec("acceso", "cargo", 1);
    } else if (s0_es(v, "SEL_LIMITE")) {
        s0_dec("acceso", "alloc", DosAllocMem(&p, 0x1000, PAG_READ | PAG_WRITE | PAG_COMMIT));
        sel = tiled((ULONG)p);
        s0_dec("acceso", "lsl_zf", xc_lsl(sel, &lim));
        s0_hex("acceso", "lsl", lim);
        esperado_sel = sel;
        if (lim < 0xFFFFu) {
            xc_leer_es(sel, lim);
            s0_dec("acceso", "ultimo_ok", 1);
            xc_leer_es(sel, lim + 1);
        }
    } else if (s0_es(v, "SEL_SOLOLECTURA")) {
        s0_dec("acceso", "alloc", DosAllocMem(&p, 0x1000, PAG_READ | PAG_COMMIT));
        esperado_sel = tiled((ULONG)p);
        xc_leer_es(esperado_sel, 0);
        s0_dec("acceso", "leer_ok", 1);
        xc_escribir_es(esperado_sel, 0);
    } else if (s0_es(v, "DIVISION")) {
        s0_dec("acceso", "cociente", 100 / cero);
    } else if (s0_es(v, "ILEGAL")) {
        xc_ud2();
    } else if (s0_es(v, "PRIVILEGIADA")) {
        xc_hlt();
    }
    s0_dec("acceso", "sin_excepcion", 1);
    DosUnsetExceptionHandler(&r);
}

/* --- INT3, DOSEXIT_HILO, LISTA and RETORNO (Spec H7b, R3) -------------------- */

#define SALIDA_ESPERA 96u
#define PASO_MS 10u
#define PASOS 500u
#define PILA_HILO 0x4000u

/* The number of the first call is continued; anything else is written and passed on. */
static ULONG __syscall int3_h(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx, void *d)
{
    static const char *const infos[4] = { "info0", "info1", "info2", "info3" };
    static ULONG n, num, previa;
    ULONG base = (ULONG)xc_int3_dir, off = CTXV(ctx, CTX_EIP) - base, i;
    const char *c;

    (void)d;
    if (n >= 6)
        return XCPT_CONTINUE_SEARCH;
    c = caso_i("int3_", n);
    s0_hex(c, "num", r->ExceptionNum);
    s0_texto(c, "nombre", nombre_xcpt(r->ExceptionNum), 28);
    s0_hex(c, "flags", r->fHandlerFlags);
    s0_dec(c, "cparam", r->cParameters);
    for (i = 0; i < r->cParameters && i < 4; i++)
        s0_hex(c, infos[i], r->ExceptionInfo[i]);
    s0_dec(c, "reg_propio", reg == regs_esperados[1]);
    s0_hex(c, "ctxflags", CTXV(ctx, CTX_FLAGS));
    if (n == 0)
        num = r->ExceptionNum;
    if (r->ExceptionNum != num || (r->fHandlerFlags & (EH_UNWINDING | EH_EXIT_UNWIND))) {
        n++;
        return XCPT_CONTINUE_SEARCH;
    }
    s0_hex(c, "dir_off", r->ExceptionAddress - base);
    s0_hex(c, "eip_off", off);
    if (n > 0 && off == previa) {
        CTXV(ctx, CTX_EIP)++;
        s0_dec(c, "avanza", 1);
    }
    previa = off;
    n++;
    return n >= 4 ? XCPT_CONTINUE_SEARCH : XCPT_CONTINUE_EXECUTION;
}

static void int3(void)
{
    EXCEPTIONREGISTRATIONRECORD r;
    ULONG x;

    r.prev_structure = 0;
    r.ExceptionHandler = int3_h;
    regs_esperados[1] = &r;
    regs_esperados[2] = 0;
    s0_dec("int3", "registrar", DosSetExceptionHandler(&r));
    x = xc_int3();
    /* Two INC EAX of one byte follow the INT 3: EAX = 2 if it resumed at +1. */
    s0_hex("int3", "reanuda_off", 3 - x);
    s0_dec("int3", "quitar", DosUnsetExceptionHandler(&r));
}

/* The output library and the names are static: one thread writes at a time.
 * The wait is bounded, because a thread that held the lock may have ended. */
static volatile ULONG cerrojo, listo2;
static ULONG n_h[3];

extern ULONG cambiar(volatile ULONG *p, ULONG v);
#pragma aux cambiar = "xchg [edx], eax" parm [edx] [eax] value [eax] modify exact [eax];

static void cerrar(void)
{
    ULONG i;

    for (i = 0; i < PASOS && cambiar(&cerrojo, 1); i++)
        DosSleep(1);
}

static void abrir(void)
{
    cambiar(&cerrojo, 0);
}

static void linea_h(const char *campo, ULONG v)
{
    cerrar();
    s0_dec(pref, campo, v);
    abrir();
}

static ULONG tid(void)
{
    return *(ULONG *)s0_fs(TIB_PTIB2);
}

/* <pref>_h<k>_, for caso_i. */
static const char *prefijo_h(ULONG k)
{
    static char p[24];
    const char *q = pref;
    ULONG n = 0;

    while (*q && n < sizeof p - 5)
        p[n++] = *q++;
    p[n++] = '_';
    p[n++] = 'h';
    p[n++] = (char)('0' + k);
    p[n++] = '_';
    p[n] = 0;
    return p;
}

static ULONG traza_h(ULONG k, EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx)
{
    const char *c;
    ULONG i;

    cerrar();
    i = n_h[k]++;
    if (i < MAX_TRAZA) {
        c = caso_i(prefijo_h(k), i);
        s0_dec(c, "tid", tid());
        traza_campos(c, k, r, reg, ctx);
    }
    abrir();
    if (i >= TOPE_TRAZA)
        DosExit(EXIT_PROCESS, SALIDA_TOPE);
    return XCPT_CONTINUE_SEARCH;
}

static ULONG __syscall hilo1_h(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx, void *d)
{
    (void)d;
    return traza_h(1, r, reg, ctx);
}

ULONG __syscall xc_hilo2_h(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx, void *d)
{
    (void)d;
    return traza_h(2, r, reg, ctx);
}

static void dormir(void)
{
    ULONG i;

    for (i = 0; i < PASOS; i++)
        DosSleep(PASO_MS);
    linea_h("no_termino", tid());
    DosExit(EXIT_PROCESS, SALIDA_ESPERA);
}

#define H2_SALE 0u
#define H2_PROCESO 1u
#define H2_DUERME 2u

static void __syscall hilo2(ULONG que)
{
    EXCEPTIONREGISTRATIONRECORD r;

    r.prev_structure = 0;
    r.ExceptionHandler = xc_hilo2_h;
    regs_esperados[2] = &r;
    DosSetExceptionHandler(&r);
    listo2 = 1;
    if (que == H2_SALE)
        DosExit(EXIT_THREAD, 7);
    if (que == H2_PROCESO)
        DosExit(EXIT_PROCESS, 43);
    dormir();
}

static void hilos(const char *v)
{
    EXCEPTIONREGISTRATIONRECORD r;
    ULONG t = 0, rc = 0, i;

    r.prev_structure = 0;
    r.ExceptionHandler = hilo1_h;
    regs_esperados[1] = &r;
    DosSetExceptionHandler(&r);
    if (s0_es(v, "HIJO_HUNO"))
        DosExit(EXIT_THREAD, 45);
    if (s0_es(v, "HIJO_HRETORNA"))
        rc = DosCreateThread(&t, xc_hilo_retorna, (ULONG)&regs_esperados[2], CREATE_READY | STACK_COMMITTED, PILA_HILO);
    else
        rc = DosCreateThread(&t, hilo2, s0_es(v, "HIJO_HSALE") ? H2_SALE : s0_es(v, "HIJO_HPROCESO") ? H2_PROCESO
                             : H2_DUERME, CREATE_READY | STACK_COMMITTED, PILA_HILO);
    if (rc != 0) {
        linea_h("crear", rc);
        DosExit(EXIT_PROCESS, SALIDA_ESPERA);
    }
    if (s0_es(v, "HIJO_HPROCESO"))
        dormir();
    if (s0_es(v, "HIJO_HPROC1") || s0_es(v, "HIJO_HUNO_VIVO")) {
        for (i = 0; i < PASOS && !listo2; i++)
            DosSleep(PASO_MS);
        DosSleep(PASO_MS * 10);   /* thread 2 is already inside DosSleep */
        linea_h("listo2", listo2);
        if (s0_es(v, "HIJO_HPROC1"))
            DosExit(EXIT_PROCESS, 47);
        DosExit(EXIT_THREAD, 46);
    }
    for (i = 0; i < PASOS; i++) {
        rc = DosWaitThread(&t, DCWW_NOWAIT);
        if (rc != ERROR_THREAD_NOT_TERMINATED)
            break;
        DosSleep(PASO_MS);
    }
    /* 0 or 309, depending on whether the thread had ended before the first call. */
    linea_h("espera_ok", rc == 0 || rc == ERROR_INVALID_THREADID);
    linea_h("llamadas1", n_h[1]);
    linea_h("llamadas2", n_h[2]);
    DosExit(EXIT_PROCESS, 44);
}

static PFN_EXITLIST exit_list;

static void __syscall rutina_lista(ULONG tc)
{
    cerrar();
    s0_dec("rutina", "tc", tc);
    s0_dec("rutina", "tid", tid());
    s0_texto("rutina", "fs0", clase_fs0(), 8);
    abrir();
    exit_list(EXLST_EXIT, 0);
}

static void lista(const char *v)
{
    static const char *const modulos[2] = { "DOSCALLS", "DOSCALL1" };
    EXCEPTIONREGISTRATIONRECORD r;
    ULONG h, i, rc = 0;

    for (i = 0; i < 2 && exit_list == 0; i++) {
        h = 0;
        rc = DosQueryModuleHandle(modulos[i], &h);
        s0_dec(modulos[i], "modulo", rc);
        if (rc == 0) {
            rc = DosQueryProcAddr(h, ORD_DOSEXITLIST, 0, &exit_list);
            s0_dec(modulos[i], "entrada", rc);
            if (rc != 0)
                exit_list = 0;
        }
    }
    if (exit_list == 0)
        DosExit(EXIT_PROCESS, SALIDA_ESPERA);
    r.prev_structure = 0;
    r.ExceptionHandler = hilo1_h;
    regs_esperados[1] = &r;
    DosSetExceptionHandler(&r);
    s0_dec(pref, "agregar", exit_list(EXLST_ADD, rutina_lista));
    if (s0_es(v, "HIJO_LISTA_FALLA"))
        xc_leer_ecx(0x10);
    DosExit(EXIT_PROCESS, 48);
}

/* pe: the address of the argument of sonda; lib/inicio.asm pushed it right
 * below the ESP of the entry of the EXE. */
static void retorno(const S0_ENTRADA **pe)
{
    ULONG esp = (ULONG)(pe + 1);
    ULONG marco = *(ULONG *)(esp + 4) == (*pe)->hmod && *(ULONG *)(esp + 16) == (ULONG)(*pe)->linea;

    s0_dec(pref, "marco", marco);
    if (!marco)
        DosExit(EXIT_PROCESS, SALIDA_ESPERA);
    regs_esperados[1] = (EXCEPTIONREGISTRATIONRECORD *)(esp + 4);
    xc_retornar(esp, hilo1_h, 49);
}

/* The children of R3; the prefix of their lines is their name in lower case. */
static void hijo_r3(const char *v, const S0_ENTRADA **pe)
{
    static char p[24];
    ULONG n;

    for (n = 0; v[n] > ' ' && n < sizeof p - 1; n++)
        p[n] = (char)(v[n] >= 'A' && v[n] <= 'Z' ? v[n] + 32 : v[n]);
    p[n] = 0;
    pref = p;
    if (s0_es(v, "HIJO_RETORNO"))
        retorno(pe);
    else if (s0_es(v, "HIJO_LISTA") || s0_es(v, "HIJO_LISTA_FALLA"))
        lista(v);
    else
        hilos(v);
}

/* --- Children without a handler (PADRE) ------------------------------------ */

static ULONG sin_manejador(const char *v)
{
    EXCEPTIONREPORTRECORD x;
    static volatile ULONG cero;

    s0_llenar(&x, 0, sizeof x);
    x.ExceptionNum = XCPT_USUARIO;
    if (s0_es(v, "SINMAN_ACC"))
        xc_escribir(0x10);
    else if (s0_es(v, "SINMAN_USR"))
        DosRaiseException(&x);
    else if (s0_es(v, "SINMAN_NOCONT")) {
        x.fHandlerFlags = EH_NONCONTINUABLE;
        DosRaiseException(&x);
    } else if (s0_es(v, "SINMAN_DIV"))
        return 100 / cero;
    else if (s0_es(v, "SINMAN_INT3"))
        xc_int3();
    return 77;
}

/* Traced children of PADRE (Spec H7b, R0): they write into the output of the parent. */
static ULONG hijo(const char *v, const S0_ENTRADA **pe)
{
    EXCEPTIONREGISTRATIONRECORD r;

    s0_nombre("EXCEPCIONES");
    r.prev_structure = 0;
    r.ExceptionHandler = trazador;
    regs_esperados[1] = &r;
    if (s0_es(v, "HIJO_BUSCAR")) {
        pref = "hijo_buscar";
        DosSetExceptionHandler(&r);
        xc_leer_ecx(0x10);
        s0_dec(pref, "volvio", 1);
    } else if (s0_es(v, "HIJO_DOSEXIT")) {
        pref = "hijo_dosexit";
        DosSetExceptionHandler(&r);
        DosExit(EXIT_PROCESS, 42);
        s0_dec(pref, "volvio", 1);
    } else if (s0_es(v, "HIJO_DESORDEN")) {
        desorden("hijo_desorden");
    } else if (s0_es(v, "HIJO_NOCONT")) {
        pref = "hijo_nocont";
        r.ExceptionHandler = nocont_traza;
        DosSetExceptionHandler(&r);
        reportar(XCPT_USUARIO, EH_NONCONTINUABLE, 0, 0);
        s0_dec(pref, "volvio", 1);
    } else {
        hijo_r3(v, pe);
    }
    return 77;
}

/* Runs the n children and writes their RESULTCODES. */
static void padre(const char *const *hijos, ULONG n)
{
    static char objeto[64];
    char args[48];
    RESULTCODES r;
    const char *p;
    ULONG i, k;

    for (i = 0; i < n; i++) {
        k = 0;
        for (p = "EXCEPCIONES.EXE"; *p; )
            args[k++] = *p++;
        args[k++] = 0;
        for (p = hijos[i]; *p; )
            args[k++] = *p++;
        args[k++] = 0;
        args[k] = 0;
        s0_llenar(objeto, 0, sizeof objeto);
        r.codeTerminate = r.codeResult = NADA;
        s0_dec(hijos[i], "exec", DosExecPgm(objeto, sizeof objeto, EXEC_SYNC, args, 0, &r, "EXCEPCIONES.EXE"));
        s0_dec(hijos[i], "terminate", r.codeTerminate);
        s0_dec(hijos[i], "result", r.codeResult);
    }
}

/* --- Entry ------------------------------------------------------------------ */

static ULONG __syscall continuar(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx, void *d)
{
    ULONG v;

    (void)d;
    v = anotar(1, r, reg, ctx);
    if (n_visto == 1 && ctx)
        *(ULONG *)((char *)ctx + CTX_ECX) = (ULONG)&valor;
    return v;
}

/* NOCONT: continues the first call; at the second, writes what it saw and ends the process. */
static ULONG __syscall nocont(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx, void *d)
{
    static ULONG fin;

    (void)d;
    if (fin)
        return XCPT_CONTINUE_SEARCH;
    anotar(1, r, reg, ctx);
    if (n_visto == 1)
        return XCPT_CONTINUE_EXECUTION;
    fin = 1;
    escribir_vistos("nocont");
    DosExit(EXIT_PROCESS, 98);
    return XCPT_CONTINUE_SEARCH;
}

/* UNWIND0: the thread ends inside DosUnwindException, so the handler writes each call itself. */
static ULONG __syscall unwind0(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx, void *d)
{
    static ULONG n;

    (void)reg;
    (void)ctx;
    (void)d;
    if (n++ < 4) {
        s0_hex("unwind0", "num", r->ExceptionNum);
        s0_hex("unwind0", "flags", r->fHandlerFlags);
    }
    return XCPT_CONTINUE_SEARCH;
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    static const char *const h_padre[] = { "SINMAN_ACC", "SINMAN_USR", "SINMAN_NOCONT", "SINMAN_DIV",
                                           "HIJO_BUSCAR", "HIJO_DOSEXIT", "HIJO_NOCONT", "HIJO_DESORDEN",
                                           "SINMAN_INT3" };
    static const char *const h_hilo[] = { "HIJO_HSALE", "HIJO_HRETORNA", "HIJO_HPROCESO", "HIJO_HPROC1",
                                          "HIJO_HUNO", "HIJO_HUNO_VIVO" };
    static const char *const h_lista[] = { "HIJO_LISTA", "HIJO_LISTA_FALLA" };
    static const char *const h_retorno[] = { "HIJO_RETORNO" };
    const char *v = s0_args(e->linea);
    EXCEPTIONREGISTRATIONRECORD r[2];
    ULONG x;

    if (v[0] == 'S' && v[1] == 'I' && v[2] == 'N')
        return sin_manejador(v);
    if (v[0] == 'H' && v[1] == 'I' && v[2] == 'J' && v[3] == 'O' && v[4] == '_')
        return hijo(v, &e);
    s0_ini("EXCEPCIONES");
    s0_texto("ctx", "variante", v, 16);
    /* r[1] (higher address) is the outer handler, registered first. */
    r[1].prev_structure = r[0].prev_structure = 0;
    r[1].ExceptionHandler = manejador1;
    r[0].ExceptionHandler = manejador2;
    regs_esperados[1] = &r[1];
    regs_esperados[2] = &r[0];

    if (*v == 0 || s0_es(v, "CADENA")) {
        fs0("cadena", "fs0_inicial", &r[1], &r[0]);
        s0_dec("cadena", "registrar1", DosSetExceptionHandler(&r[1]));
        fs0("cadena", "fs0_tras1", &r[1], &r[0]);
        s0_texto("cadena", "prev1", r[1].prev_structure == END_OF_CHAIN ? "fin"
                 : r[1].prev_structure == 0 ? "cero" : "otra", 8);
        s0_dec("cadena", "registrar2", DosSetExceptionHandler(&r[0]));
        fs0("cadena", "fs0_tras2", &r[1], &r[0]);
        s0_dec("cadena", "prev2_es_r1", r[0].prev_structure == &r[1]);
        respuesta[1] = XCPT_CONTINUE_EXECUTION;
        respuesta[2] = XCPT_CONTINUE_SEARCH;
        reportar(XCPT_USUARIO, 0, 1, 0x55);
        escribir_vistos("cadena");
        s0_dec("cadena", "quitar2", DosUnsetExceptionHandler(&r[0]));
        fs0("cadena", "fs0_quitar2", &r[1], &r[0]);
        s0_dec("cadena", "quitar1", DosUnsetExceptionHandler(&r[1]));
        fs0("cadena", "fs0_quitar1", &r[1], &r[0]);
        s0_dec("cadena", "quitar_otra_vez", DosUnsetExceptionHandler(&r[1]));
    } else if (s0_es(v, "CONTINUAR")) {
        r[1].ExceptionHandler = continuar;
        respuesta[1] = XCPT_CONTINUE_EXECUTION;
        DosSetExceptionHandler(&r[1]);
        x = xc_leer_ecx(0x10);
        escribir_vistos("continuar");
        s0_hex("continuar", "leido", x);
        DosUnsetExceptionHandler(&r[1]);
    } else if (s0_es(v, "NOCONT")) {
        r[1].ExceptionHandler = nocont;
        DosSetExceptionHandler(&r[1]);
        reportar(XCPT_USUARIO, EH_NONCONTINUABLE, 0, 0);
        escribir_vistos("nocont");
        s0_dec("nocont", "volvio", 1);
        DosUnsetExceptionHandler(&r[1]);
    } else if (s0_es(v, "DESENROLLAR")) {
        respuesta[1] = respuesta[2] = XCPT_CONTINUE_SEARCH;
        DosSetExceptionHandler(&r[1]);
        DosSetExceptionHandler(&r[0]);
        x = xc_desenrollar(&r[1]);
        s0_hex("desenrollar", "llego", x);
        if (x == 1)
            s0_dec("desenrollar", "delta_esp", xc_delta);
        else
            s0_dec("desenrollar", "retorno", xc_retorno);
        escribir_vistos("desenrollar");
        fs0("desenrollar", "fs0", &r[1], &r[0]);
        DosSetExceptionHandler(&r[0]);
        x = xc_desenrollar(END_OF_CHAIN);
        s0_hex("desenrollar", "fin_llego", x);
        if (x == 1)
            s0_dec("desenrollar", "fin_delta_esp", xc_delta);
        else
            s0_dec("desenrollar", "fin_retorno", xc_retorno);
        escribir_vistos("fin_cadena");
        fs0("desenrollar", "fs0_fin", &r[1], &r[0]);
    } else if (s0_es(v, "UNWIND0")) {
        r[1].ExceptionHandler = unwind0;
        DosSetExceptionHandler(&r[1]);
        s0_dec("unwind0", "antes", 1);
        x = xc_desenrollar(0);
        s0_hex("unwind0", "llego", x);
    } else if (s0_es(v, "PADRE")) {
        padre(h_padre, sizeof h_padre / sizeof h_padre[0]);
    } else if (s0_es(v, "BUSCAR")) {
        pref = "buscar";
        r[1].ExceptionHandler = trazador;
        s0_dec("buscar", "registrar", DosSetExceptionHandler(&r[1]));
        xc_leer_ecx(0x10);
        s0_dec("buscar", "volvio", 1);
    } else if (s0_es(v, "DOSEXIT")) {
        pref = "dosexit";
        r[1].ExceptionHandler = trazador;
        s0_dec("dosexit", "registrar", DosSetExceptionHandler(&r[1]));
        DosExit(EXIT_PROCESS, 42);
        s0_dec("dosexit", "volvio", 1);
    } else if (s0_es(v, "DIRECTO")) {
        s0_dec("directo", "antes", 1);
        xc_escribir(0x10);
        s0_dec("directo", "volvio", 1);
    } else if (s0_es(v, "DIRECTO_USR")) {
        s0_dec("directo_usr", "antes", 1);
        reportar(XCPT_USUARIO, 0, 0, 0);
        s0_dec("directo_usr", "volvio", 1);
    } else if (s0_es(v, "PILA")) {
        pila();
    } else if (s0_es(v, "ANIDADA")) {
        anidada();
    } else if (s0_es(v, "QUITAR_MEDIO")) {
        quitar_medio();
    } else if (s0_es(v, "DESORDEN")) {
        desorden("desorden");
    } else if (s0_es(v, "INT3")) {
        int3();
    } else if (s0_es(v, "DOSEXIT_HILO")) {
        padre(h_hilo, sizeof h_hilo / sizeof h_hilo[0]);
    } else if (s0_es(v, "LISTA")) {
        padre(h_lista, sizeof h_lista / sizeof h_lista[0]);
    } else if (s0_es(v, "RETORNO")) {
        padre(h_retorno, sizeof h_retorno / sizeof h_retorno[0]);
    } else if (s0_es(v, "DESENR_AUSENTE")) {
        respuesta[1] = XCPT_CONTINUE_SEARCH;
        DosSetExceptionHandler(&r[1]);
        x = xc_desenrollar(&r[0]);   /* r[0] was never registered */
        s0_hex("desenr_ausente", "llego", x);
        if (x == 1)
            s0_dec("desenr_ausente", "delta_esp", xc_delta);
        else
            s0_dec("desenr_ausente", "retorno", xc_retorno);
        escribir_vistos("desenr_ausente");
        fs0("desenr_ausente", "fs0", &r[1], &r[0]);
    } else {
        acceso(v);
    }
    return 0;
}
