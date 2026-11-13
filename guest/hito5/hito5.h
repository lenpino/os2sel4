/*
 * Common definitions of HITO5.EXE and HITO5.DLL (Spec H5, H5a; D-227, D-228).
 * Open Watcom C without runtime (-zl): every API is declared here and
 * imported by ordinal in the .lnk files. Signatures, ordinals and constants:
 * docs/fuentes.md, rows of the map of H5a.
 */

#ifndef HITO5_H
#define HITO5_H

typedef unsigned long ULONG;
typedef unsigned char UCHAR;
typedef ULONG APIRET;

#define H5_HILOS 4u
#define H5_REGISTROS 1000u
#define H5_CB_REGISTRO 32u

/* The checksum of the DLL, also computed by the EXE from the file. */
#define H5_SUMA(acum, b) ((acum) * 31u + (b))

/* Exports of HITO5.DLL. */
void __syscall H5Registro(ULONG hilo, const UCHAR *reg, ULONG cb);
void __syscall H5Consulta(ULONG hilo, ULONG *pcuenta, ULONG *psuma);

#define EXIT_PROCESS 1u
#define PAG_READ 0x01u
#define PAG_WRITE 0x02u
#define PAG_COMMIT 0x10u
#define FILE_NORMAL 0u
#define FILE_BEGIN 0u
#define OPEN_ACTION_REPLACE_IF_EXISTS 0x02u
#define OPEN_ACTION_CREATE_IF_NEW 0x10u
#define OPEN_SHARE_DENYNONE 0x40u
#define OPEN_ACCESS_READWRITE 0x02u
#define CREATE_READY 0u
#define STACK_COMMITTED 2u
#define DCWW_WAIT 0u
#define SEM_INDEFINITE_WAIT 0xFFFFFFFFu
/* DosWaitThread on a thread that already ended (D-209, D-259). */
#define ERROR_INVALID_THREADID 309u

APIRET __syscall DosWrite(ULONG hFile, const void *pBuffer, ULONG cbWrite, ULONG *pcbActual);
APIRET __syscall DosRead(ULONG hFile, void *pBuffer, ULONG cbRead, ULONG *pcbActual);
APIRET __syscall DosOpen(const char *pszFileName, ULONG *phf, ULONG *pulAction, ULONG cbFile,
                         ULONG ulAttribute, ULONG fsOpenFlags, ULONG fsOpenMode, void *peaop2);
APIRET __syscall DosSetFilePtr(ULONG hFile, long ib, ULONG method, ULONG *ibActual);
APIRET __syscall DosClose(ULONG hFile);
APIRET __syscall DosAllocMem(void **ppb, ULONG cb, ULONG flag);
APIRET __syscall DosFreeMem(void *pb);
APIRET __syscall DosCreateThread(ULONG *ptid, void (__syscall *pfn)(ULONG), ULONG arg,
                                 ULONG flags, ULONG cbStack);
APIRET __syscall DosWaitThread(ULONG *ptid, ULONG option);
APIRET __syscall DosCreateMutexSem(const char *pszName, ULONG *phmtx, ULONG flAttr, ULONG fState);
APIRET __syscall DosCloseMutexSem(ULONG hmtx);
APIRET __syscall DosRequestMutexSem(ULONG hmtx, ULONG ulTimeout);
APIRET __syscall DosReleaseMutexSem(ULONG hmtx);
APIRET __syscall DosQueryMutexSem(ULONG hmtx, ULONG *ppid, ULONG *ptid, ULONG *pulCount);

#endif
