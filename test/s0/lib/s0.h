/*
 * Output library of the S0 probes (Spec S0, R1; D-158). Open Watcom C,
 * without runtime (-zl): it writes only with DosWrite, one line per datum:
 *   S0 <PROBE>.<case> <field>=<value>
 * Values in hexadecimal with 0x, unsigned decimals, or strings in quotes
 * (printable ASCII; '"', '\' and anything else as \xHH).
 *
 * The first line of every output is the header (s0_ini): observed version
 * (DosQuerySysInfo 11 to 13) and CPU (CPUID leaves 0, 1 and 80000001h). The
 * date is added by scripts/s0-collect.sh, not by the probes (S0,
 * implementation decision 1): a dual probe imports only what it observes.
 *
 * Every function uses system linkage (__syscall), so the assembly entries of
 * ENTRADA and DLLENT call them like the OS/2 APIs.
 */

#ifndef S0_H
#define S0_H

typedef unsigned long ULONG;
typedef unsigned short USHORT;
typedef unsigned char UCHAR;
typedef ULONG APIRET;

/* --- OS/2 APIs imported by the probes (docs/fuentes.md, rows cited) ------- */

/* «Firmas de las 11 APIs»: Control Program API, pp. 90-91, 277-278, 109-110,
 * 205-206, 211-212 and 95-96. */
APIRET __syscall DosWrite(ULONG hFile, const void *pBuffer, ULONG cbWrite, ULONG *pcbActual);
void __syscall DosExit(ULONG action, ULONG result);
APIRET __syscall DosQuerySysInfo(ULONG iStart, ULONG iLast, void *pBuf, ULONG cbBuf);
APIRET __syscall DosQueryCp(ULONG cb, ULONG *arCP, ULONG *pcCP);
APIRET __syscall DosQueryHType(ULONG hFile, ULONG *pType, ULONG *pAttr);

/* «COUNTRYCODE»: Control Program API, pp. 213-214. */
typedef struct {
    ULONG country;
    ULONG codepage;
} COUNTRYCODE;
APIRET __syscall DosQueryDBCSEnv(ULONG cb, COUNTRYCODE *pcc, char *pBuf);

/* Row «APIs de las sondas de S0»: Control Program API, pp. 12-13, 259-262,
 * 271-272, 276, 283-284 and 186-187. Only the probes that run on ArcaOS
 * alone import them (D-160). */
typedef struct {
    ULONG codeTerminate;
    ULONG codeResult;
} RESULTCODES;
#define EXEC_SYNC 0u
#define CREATE_READY 0u
#define STACK_COMMITTED 2u
#define DCWW_WAIT 0u
APIRET __syscall DosLoadModule(char *pszObj, ULONG cbObj, const char *pszName, ULONG *phmod);
APIRET __syscall DosExecPgm(char *pObjname, long cbObjname, ULONG flags, const char *pszArgs,
                            const char *pszEnv, RESULTCODES *pRes, const char *pszName);
APIRET __syscall DosCreateThread(ULONG *ptid, void (__syscall *pfn)(ULONG), ULONG arg,
                                 ULONG flags, ULONG cbStack);
APIRET __syscall DosWaitThread(ULONG *ptid, ULONG option);
APIRET __syscall DosAllocThreadLocalMemory(ULONG cdw, ULONG **pp);
APIRET __syscall DosFreeThreadLocalMemory(ULONG *p);

/* --- Entry of the EXE (lib/inicio.asm) ----------------------------------- */

/* Values of the D-37 frame, saved by inicio.asm before calling sonda(). */
typedef struct {
    ULONG hmod;      /* [ESP+4] */
    const char *entorno;  /* [ESP+12] */
    const char *linea;    /* [ESP+16] */
} S0_ENTRADA;

/* Implemented by each probe built on inicio.asm; its result is the exit
 * code of DosExit(EXIT_PROCESS, ...). */
ULONG __syscall sonda(const S0_ENTRADA *e);

/* --- Output ---------------------------------------------------------------- */

/* Sets the probe name and writes the header line. */
void __syscall s0_ini(const char *sonda);
/* Output handle: 1 by default (2 where the spec says so). */
void __syscall s0_salida(ULONG handle);

void __syscall s0_hex(const char *caso, const char *campo, ULONG v);   /* 0x%08X */
void __syscall s0_hex4(const char *caso, const char *campo, ULONG v);  /* 0x%04X */
void __syscall s0_dec(const char *caso, const char *campo, ULONG v);
/* Text up to the first zero or at most max bytes, in quotes. */
void __syscall s0_texto(const char *caso, const char *campo, const char *s, ULONG max);
/* n bytes as "HH HH ...". */
void __syscall s0_bytes(const char *caso, const char *campo, const void *p, ULONG n);

/* Context lines (case «ctx»): references that scripts/s0-compare.py uses to
 * turn addresses into classes; they are not compared themselves. */
void __syscall s0_ctx_pila(ULONG base, ULONG tope);
void __syscall s0_ctx_modulo(const char *modulo, ULONG ini, ULONG fin);
void __syscall s0_ctx_hmod(const char *modulo, ULONG hmod);

/* --- Helpers ---------------------------------------------------------------- */

/* Arguments of the command line (after the program name), without leading
 * spaces; "" if there are none. */
const char * __syscall s0_args(const char *linea);
/* 1 if a and b are equal ignoring ASCII case, up to the first space or zero
 * of a. */
int __syscall s0_es(const char *a, const char *b);
void __syscall s0_llenar(void *p, UCHAR v, ULONG n);
/* CPUID with EAX = leaf and ECX = 0; r receives EAX, EBX, ECX and EDX
 * (lib/cpu.asm). */
void __syscall s0_cpuid(ULONG hoja, ULONG *r);
/* Doubleword at fs:[off], the thread block (lib/cpu.asm). */
ULONG __syscall s0_fs(ULONG off);

#endif
