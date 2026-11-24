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
 *                (RESULTCODES). The children write nothing.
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
extern ULONG xc_delta, xc_retorno;

/* --- What the handlers saw ------------------------------------------------- */

#define MAX_LLAMADAS 6
static struct {
    ULONG quien, num, flags, cparam, info0, reg_propio, ctxflags, dir_es_eip, anidado;
} visto[MAX_LLAMADAS];
static ULONG n_visto;
static EXCEPTIONREGISTRATIONRECORD *regs_esperados[3];
static ULONG respuesta[3];   /* what handler k returns */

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
    }
    s0_dec("acceso", "sin_excepcion", 1);
    DosUnsetExceptionHandler(&r);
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
    return 77;
}

static void padre(void)
{
    static const char *const hijos[4] = { "SINMAN_ACC", "SINMAN_USR", "SINMAN_NOCONT", "SINMAN_DIV" };
    static char objeto[64];
    char args[48];
    RESULTCODES r;
    const char *p;
    ULONG i, k;

    for (i = 0; i < 4; i++) {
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

static ULONG valor = 0x5A5A1234u;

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
    const char *v = s0_args(e->linea);
    EXCEPTIONREGISTRATIONRECORD r[2];
    ULONG x;

    if (v[0] == 'S' && v[1] == 'I' && v[2] == 'N')
        return sin_manejador(v);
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
        padre();
    } else {
        acceso(v);
    }
    return 0;
}
