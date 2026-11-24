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

/* «Firmas de las 11 APIs» (DosSetFilePtr pp. 84-85, DosClose p. 64,
 * DosAllocMem pp. 162-164, DosFreeMem p. 165) and «DosAllocMem y DosFreeMem»
 * (PAG_* flags, pp. 162-166). */
#define FILE_BEGIN 0u
#define FILE_CURRENT 1u
#define FILE_END 2u
#define PAG_READ 0x01u
#define PAG_WRITE 0x02u
#define PAG_EXECUTE 0x04u
#define PAG_COMMIT 0x10u
APIRET __syscall DosSetFilePtr(ULONG hFile, long ib, ULONG method, ULONG *ibActual);
APIRET __syscall DosClose(ULONG hFile);
APIRET __syscall DosAllocMem(void **ppb, ULONG cb, ULONG flag);
APIRET __syscall DosFreeMem(void *pb);

/* Row «APIs de las sondas de S0, segunda entrega»: Control Program API,
 * pp. 38-39, 51-53, 56, 67-68, 73-80 and 276. */
#define DCWW_NOWAIT 1u
#define FILE_NORMAL 0u
#define OPEN_ACTION_OPEN_IF_EXISTS 0x01u
#define OPEN_ACTION_REPLACE_IF_EXISTS 0x02u
#define OPEN_ACTION_CREATE_IF_NEW 0x10u
#define OPEN_SHARE_DENYNONE 0x40u
#define OPEN_ACCESS_READWRITE 0x02u
APIRET __syscall DosOpen(const char *pszFileName, ULONG *phf, ULONG *pulAction, ULONG cbFile,
                         ULONG ulAttribute, ULONG fsOpenFlags, ULONG fsOpenMode, void *peaop2);
APIRET __syscall DosRead(ULONG hFile, void *pBuffer, ULONG cbRead, ULONG *pcbActual);
APIRET __syscall DosDelete(const char *pszFile);

/* Row «DosSleep»: Control Program API, pp. 356-357 (Spec ST, R0). */
APIRET __syscall DosSleep(ULONG msec);

/* Rows «DosCreateThread», «DosResumeThread», «DosQueryMem»,
 * «DosAllocSharedMem» and «DosAllocThreadLocalMemory» (Spec S10, R0):
 * cp1.inf, bsedos.h, bsememf.h and the ordinal table of SG24-4640. TID is a
 * ULONG in the 32-bit API, like the ptid of DosCreateThread above. */
#define EXIT_THREAD 0u
#define EXIT_PROCESS 1u
#define CREATE_SUSPENDED 1u
#define STACK_SPARSE 0u
#define PAG_GUARD 0x08u
#define PAG_SHARED 0x2000u
#define PAG_FREE 0x4000u
#define PAG_BASE 0x10000u
#define OBJ_GETTABLE 0x100u
APIRET __syscall DosResumeThread(ULONG tid);
APIRET __syscall DosQueryMem(void *pb, ULONG *pcb, ULONG *pFlag);
APIRET __syscall DosAllocSharedMem(void **ppb, const char *pszName, ULONG cb, ULONG flag);

/* Row «Semáforo mutex» (Spec SM, R0): cp1.inf, bsedos.h and the ordinal
 * table of SG24-4640. HMTX, PID and TID are ULONG in the 32-bit API. */
#define DC_SEM_SHARED 0x01u
#define SEM_INDEFINITE_WAIT 0xFFFFFFFFu
#define SEM_IMMEDIATE_RETURN 0u
/* Row «DosSetPriority» (Spec SM, R0): bsedos.h lines 565-649 and ordinal 236
 * of SG24-4640. Used only by SEMMTXP. */
APIRET __syscall DosSetPriority(ULONG scope, ULONG ulClass, long delta, ULONG PorTid);

APIRET __syscall DosCreateMutexSem(const char *pszName, ULONG *phmtx, ULONG flAttr, ULONG fState);
APIRET __syscall DosCloseMutexSem(ULONG hmtx);
APIRET __syscall DosRequestMutexSem(ULONG hmtx, ULONG ulTimeout);
APIRET __syscall DosReleaseMutexSem(ULONG hmtx);
APIRET __syscall DosQueryMutexSem(ULONG hmtx, ULONG *ppid, ULONG *ptid, ULONG *pulCount);

/* Row «Terminación de DLL» (Spec S13, R0): bsedos.h of the Toolkit 4.5,
 * cp1.inf and the ordinal table of SG24-4640. Only DLLTERM imports them. */
#define EXEC_ASYNCRESULT 2u
#define DCWA_PROCESS 0u
#define DKP_PROCESS 1u
#define EXLST_ADD 1u
#define EXLST_EXIT 3u
APIRET __syscall DosGetNamedSharedMem(void **ppb, const char *pszName, ULONG flag);
APIRET __syscall DosWaitChild(ULONG action, ULONG option, RESULTCODES *pres, ULONG *ppid, ULONG pid);
APIRET __syscall DosKillProcess(ULONG action, ULONG pid);
APIRET __syscall DosExitList(ULONG ordercode, void (__syscall *pfn)(ULONG));
/* Row «DosGetInfoBlocks» (Spec S13, R0; variant of case 14 of DLLTERM). */
APIRET __syscall DosGetInfoBlocks(void **pptib, void **pppib);

#define XCPT_ACCESS_VIOLATION 0xC0000005u
#define EH_UNWINDING 0x02u
#define EH_EXIT_UNWIND 0x04u
typedef struct {
    ULONG ExceptionNum;
    ULONG fHandlerFlags;
    void *NestedExceptionReportRecord;
    ULONG ExceptionAddress;
    ULONG cParameters;
    ULONG ExceptionInfo[4];
} EXCEPTIONREPORTRECORD;
typedef struct S0_XREG {
    struct S0_XREG *prev_structure;
    ULONG (__syscall *ExceptionHandler)(EXCEPTIONREPORTRECORD *, struct S0_XREG *, void *, void *);
} EXCEPTIONREGISTRATIONRECORD;
APIRET __syscall DosSetExceptionHandler(EXCEPTIONREGISTRATIONRECORD *pERegRec);
APIRET __syscall DosUnsetExceptionHandler(EXCEPTIONREGISTRATIONRECORD *pERegRec);

/* Row «Procesos, handles, pipes y excepciones» (Spec H7, R0): bsedos.h,
 * bsexcpt.h and bseerr.h of the Toolkit 4.5, cp1.inf, cp2.inf and the
 * IMPDEF records of os2386.lib. Only HIJOS, HERENCIA, PIPES, ABREEXE and
 * EXCEPCIONES import them. */
#define EXEC_ASYNC 1u
#define DCWA_PROCESSTREE 1u
#define OPEN_ACCESS_READONLY 0x00u
#define OPEN_ACCESS_WRITEONLY 0x01u
#define OPEN_SHARE_DENYREADWRITE 0x10u
#define OPEN_SHARE_DENYWRITE 0x20u
#define OPEN_SHARE_DENYREAD 0x30u
#define OPEN_FLAGS_NOINHERIT 0x80u
#define XCPT_CONTINUE_SEARCH 0x00000000u
#define XCPT_CONTINUE_EXECUTION 0xFFFFFFFFu
#define EH_NONCONTINUABLE 0x01u
#define EH_NESTED_CALL 0x10u
#define END_OF_CHAIN ((EXCEPTIONREGISTRATIONRECORD *)0xFFFFFFFFu)
/* CONTEXTRECORD (bsexcpt.h; FPREG is packed to 10 bytes): offsets in bytes. */
#define CTX_FLAGS 0x00u
#define CTX_ECX 0x90u
#define CTX_EIP 0x9Cu
#define CTX_ESP 0xA8u
APIRET __syscall DosCreatePipe(ULONG *phfRead, ULONG *phfWrite, ULONG cb);
APIRET __syscall DosDupHandle(ULONG hFile, ULONG *pHfile);
APIRET __syscall DosQueryFHState(ULONG hFile, ULONG *pMode);
APIRET __syscall DosSetFHState(ULONG hFile, ULONG mode);
APIRET __syscall DosRaiseException(EXCEPTIONREPORTRECORD *pexcept);
APIRET __syscall DosUnwindException(EXCEPTIONREGISTRATIONRECORD *phandler, void *pTargetIP,
                                    EXCEPTIONREPORTRECORD *pERepRec);
APIRET __syscall DosQueryModuleName(ULONG hmod, ULONG cbName, char *pch);
APIRET __syscall DosQueryCurrentDisk(ULONG *pdisknum, ULONG *plogical);
APIRET __syscall DosQueryCurrentDir(ULONG disknum, char *pBuf, ULONG *pcbBuf);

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
/* Sets the probe name only, without the header (a child that writes into
 * the output of its parent). */
void __syscall s0_nombre(const char *sonda);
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

/* --- Exceptions (lib/xcpt.c; D-160) --------------------------------------------- */

/* Exit code of a process that the handler ends (S0.CMD writes it in the
 * «fin» line). */
#define S0_XCPT_SALIDA 99u
/* Case that the handler names in its lines. */
void __syscall s0_xcpt_caso(const char *caso);
/* Handler for an EXCEPTIONREGISTRATIONRECORD on the stack of the probe: it
 * writes «<case> xcpt=», «dir=» (ExceptionAddress) and, when present,
 * «info0=» and «info1=», and ends the process with
 * DosExit(EXIT_PROCESS, S0_XCPT_SALIDA). It never passes the first
 * exception on (S0, implementation decision 9); every later call (unwind,
 * or the exception that its own DosExit raises) returns at once. */
ULONG __syscall s0_xcpt_manejador(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx,
                                  void *disp);

/* --- Helpers ---------------------------------------------------------------- */

/* Value of the environment variable nombre (D-38 block of [ESP+12]), or 0. */
const char * __syscall s0_entorno(const char *entorno, const char *nombre);
/* Local temporary file: <TMP>\<archivo> if TMP is set, else C:\<archivo>
 * (S0, implementation decision 10). Returns a static buffer. */
const char * __syscall s0_temporal(const char *entorno, const char *archivo);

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
/* SGDT: p[0] = limit (16 bits), p[1] = base (lib/cpu.asm). */
void __syscall s0_sgdt(ULONG *p);

#endif
