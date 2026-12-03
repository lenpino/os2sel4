/*
 * XCLANZA.EXE (Spec H7b, R1): the program of startup of the image h7b. It
 * runs, each one as a child with EXEC_SYNC and its handle 1 inherited (COM1):
 *   - the variants of EXCEPCIONES.EXE of R0 that R1 can run (the same binary
 *     that ran in ArcaOS, docs/investigacion/s0/2026-12-01c/binarios/): each
 *     one writes its lines, and XCLANZA its RESULTCODES as
 *     «S0 XCLANZA.<variant> exec= terminate= result=»;
 *   - NOCONT_HIJO: the child HIJO_NOCONT, as PADRE runs it, with the lines
 *     that PADRE writes around it («S0 EXCEPCIONES.cabecera» before and
 *     «S0 EXCEPCIONES.HIJO_NOCONT exec=, terminate=, result=» after), so that
 *     the run compares with the lines of PADRE in ArcaOS
 *     (test/fixtures/s0/EXCEPCIONES-NOCONT_HIJO.txt);
 *   - the variants of Spec H7b, R3, after NOCONT_HIJO;
 *   - the cases of XCPRUEBA.EXE, the own tests of R1 and R2;
 *   - XCTERM.EXE (R3): fs:[0] of thread 1 restarted for the exit routines;
 *   - ESINIT.EXE (review of ES before R4): a DLL that leaves ES not writable;
 *   - SENALESP.EXE and SENALES.EXE (R4), the binaries that ran in ArcaOS;
 *   - VIOKBDP.EXE (R2), the dual case PUNTERO of VIOKBD: a 16:16 pointer of
 *     VioGetCurPos without descriptor under the exception handler.
 * It ends with «S0 XCLANZA.fin ok=1».
 */

#include "s0.h"

#define NADA 0xEEEEEEEEu

static ULONG lanzar(const char *exe, const char *arg, RESULTCODES *r)
{
    static char objeto[64];
    char args[64];
    const char *p;
    ULONG k = 0;

    for (p = exe; *p; )
        args[k++] = *p++;
    args[k++] = 0;
    for (p = arg; *p; )
        args[k++] = *p++;
    args[k++] = 0;
    args[k] = 0;
    s0_llenar(objeto, 0, sizeof objeto);
    r->codeTerminate = r->codeResult = NADA;
    return DosExecPgm(objeto, sizeof objeto, EXEC_SYNC, args, 0, r, exe);
}

static void correr(const char *exe, const char *arg)
{
    RESULTCODES r;
    ULONG rc = lanzar(exe, arg, &r);

    s0_dec(arg, "exec", rc);
    s0_dec(arg, "terminate", r.codeTerminate);
    s0_dec(arg, "result", r.codeResult);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    static const char *const variantes[] = { "CADENA", "QUITAR_MEDIO", "DESENROLLAR", "UNWIND0", "NOCONT",
                                             "DESORDEN", "DIRECTO_USR", "BUSCAR", "CONTINUAR", "PILA", "ANIDADA",
                                             "LEER0", "RESERVADO", "SOLOLECTURA", "SEL_LIBRE", "SEL_RESERVADO",
                                             "SEL_GDT", "SEL_LIMITE", "SEL_SOLOLECTURA", "DIVISION", "ILEGAL",
                                             "PRIVILEGIADA" };
    /* Spec H7b, R3. LISTA is evidence of ArcaOS only: os2sel4 does not export DosExitList (296). */
    static const char *const variantes_r3[] = { "DIRECTO", "PADRE", "INT3", "DOSEXIT", "DOSEXIT_HILO", "RETORNO",
                                                "DESENR_AUSENTE" };
    static const char *const fines[] = { "TERM_EXIT", "TERM_FALLA", "TERM_OTRO" };
    static const char *const pruebas[] = { "REGISTROS", "NORMALIZA", "RECHAZO_CS0", "RECHAZO_SS", "RECHAZO_SEL",
                                           "RECHAZO_ILEGIBLE", "RECHAZO_FIN", "FS0_CORRUPTO", "REG_FUERA",
                                           "REENTRADA2", "REENTRADA_HILO", "SIN_BUCLE", "ANIDADA_SW",
                                           "UNWIND_AUSENTE", "RECHAZO_LDT_CS", "RECHAZO_LDT_SS",
                                           "RECHAZO_LDT_DS", "HILOS_FS", "REENT_AV_DES", "REENT_DESENR",
                                           "UNWIND0_EN_AVISO", "MARCO_MEMORIA", "PILA16_CORTA",
                                           "PILA16_LIMITE", "PILA16_MEMORIA", "PILA16_ENTREGA",
                                           "SALIDA_REENT", "SALIDA_FALLA", "SALIDA_RANURA",
                                           "ES_RAISE", "ES_UNWIND", "ES_SALIDA" };
    RESULTCODES r;
    ULONG i, rc;

    (void)e;
    s0_nombre("XCLANZA");
    for (i = 0; i < sizeof variantes / sizeof variantes[0]; i++)
        correr("EXCEPCIONES.EXE", variantes[i]);
    /* NOCONT_HIJO, as PADRE (test/s0/excepciones/excepciones.c, padre). */
    s0_ini("EXCEPCIONES");
    rc = lanzar("EXCEPCIONES.EXE", "HIJO_NOCONT", &r);
    s0_dec("HIJO_NOCONT", "exec", rc);
    s0_dec("HIJO_NOCONT", "terminate", r.codeTerminate);
    s0_dec("HIJO_NOCONT", "result", r.codeResult);
    s0_nombre("XCLANZA");
    for (i = 0; i < sizeof variantes_r3 / sizeof variantes_r3[0]; i++)
        correr("EXCEPCIONES.EXE", variantes_r3[i]);
    for (i = 0; i < sizeof pruebas / sizeof pruebas[0]; i++)
        correr("XCPRUEBA.EXE", pruebas[i]);
    for (i = 0; i < sizeof fines / sizeof fines[0]; i++)
        correr("XCTERM.EXE", fines[i]);
    correr("ESINIT.EXE", "ES_ARRANQUE");
    /* Spec H7b, R4 (D-304). PNULO0 ends with the count at 1: the next processes must start at 0. */
    correr("SENALESP.EXE", "PNULO0");
    correr("SENALESP.EXE", "PNULO1");
    correr("SENALES.EXE", "SENALES");
    /* Spec H7b, R2: VIOKBDP (argv0 chooses PUNTERO) writes VIOKBDP.TXT; files dumps it on COM2. */
    correr("VIOKBDP.EXE", "VIOKBDP");
    s0_dec("fin", "ok", 1);
    return 0;
}
